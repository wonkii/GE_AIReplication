#include "LocalRubberbandMoverPawn.h"
#include "Research/OwnerRecovery/CMC/LocalRubberbandCharacter.h"
#include "Research/OwnerRecovery/Core/TxInputSequence.h"
#include "Research/Integration/Mover/ABCWalkInput.h"
#include "Net/UnrealNetwork.h"
#include "HAL/PlatformTime.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "DefaultMovementSet/Modes/WalkingMode.h"
#include "DefaultMovementSet/Modes/FallingMode.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "Backends/MoverNetworkPredictionLiaison.h"
#include "MoverDataModelTypes.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "UObject/UnrealType.h"
#include "UObject/StructOnScope.h"

namespace
{
    // Avoid linking non-exported native Mover methods (MinimalAPI).
    bool CallComponentSetter(UObject* Obj, const TCHAR* Name, USceneComponent* Component)
    {
        UFunction* Fn=Obj->FindFunction(FName(Name));
        if (!Fn) return false;
        FStructOnScope Params(Fn);
        for (TFieldIterator<FObjectPropertyBase> It(Fn); It; ++It)
            if (It->HasAnyPropertyFlags(CPF_Parm) && !It->HasAnyPropertyFlags(CPF_ReturnParm) && Component->IsA(It->PropertyClass))
            {
                It->SetObjectPropertyValue_InContainer(Params.GetStructMemory(),Component);
                Obj->ProcessEvent(Fn,Params.GetStructMemory());
                return true;
            }
        return false;
    }
    UInputAction* ReadAction(const UObject* Ref, const TCHAR* Name)
    {
        auto* P=FindFProperty<FObjectPropertyBase>(Ref->GetClass(),FName(Name));
        return P ? Cast<UInputAction>(P->GetObjectPropertyValue_InContainer(Ref)) : nullptr;
    }
    UCommonLegacyMovementSettings* FindLegacySettings(UMoverComponent* M)
    {
        auto* Array=FindFProperty<FArrayProperty>(M->GetClass(),TEXT("SharedSettings"));
        auto* Inner=Array ? CastField<FObjectPropertyBase>(Array->Inner) : nullptr;
        if (!Inner) return nullptr;
        FScriptArrayHelper Helper(Array,Array->ContainerPtrToValuePtr<void>(M));
        for (int32 I=0; I<Helper.Num(); ++I)
            if (auto* S=Cast<UCommonLegacyMovementSettings>(Inner->GetObjectPropertyValue(Helper.GetRawPtr(I))))
                return S;
        return nullptr;
    }
}

ALocalRubberbandMoverPawn::ALocalRubberbandMoverPawn()
{
    bReplicates=true;
    SetReplicateMovement(false); // Network Prediction owns transform replication.
    SetNetUpdateFrequency(60.f);
    SetMinNetUpdateFrequency(30.f);
    PrimaryActorTick.bCanEverTick=true;
    bUseControllerRotationPitch=bUseControllerRotationYaw=bUseControllerRotationRoll=false;
    Capsule=CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
    Capsule->InitCapsuleSize(42.f,96.f);
    Capsule->SetCollisionProfileName(TEXT("Pawn"));
    RootComponent=Capsule;
    NativeVisualAnchor=CreateDefaultSubobject<USceneComponent>(TEXT("NativeVisualAnchor"));
    NativeVisualAnchor->SetupAttachment(Capsule);
    MitigationVisualAnchor=CreateDefaultSubobject<USceneComponent>(TEXT("MitigationVisualAnchor"));
    MitigationVisualAnchor->SetupAttachment(NativeVisualAnchor);
    Mesh=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(MitigationVisualAnchor);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // Follow the final presentation, not the fixed-step collision root. Keep the
    // camera's orientation independent of speculative mesh yaw and mesh scale.
    CameraFollowAnchor=CreateDefaultSubobject<USceneComponent>(TEXT("CameraFollowAnchor"));
    CameraFollowAnchor->SetupAttachment(MitigationVisualAnchor);
    CameraFollowAnchor->SetAbsolute(false,true,true);
    CameraBoom=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(CameraFollowAnchor);
    CameraBoom->PrimaryComponentTick.TickGroup=TG_PostPhysics;
    CameraBoom->PrimaryComponentTick.EndTickGroup=TG_PostPhysics;
    FollowCamera=CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    FollowCamera->SetupAttachment(CameraBoom,USpringArmComponent::SocketName);
    Mover=CreateDefaultSubobject<UCharacterMoverComponent>(TEXT("Mover"));
    Mover->BackendClass=UMoverNetworkPredictionLiaisonComponent::StaticClass();
    Mover->InputProducer=this;
    Mover->bGatherInputFromAllInputProducerComponents=false;
    Mover->SmoothingMode=EMoverSmoothingMode::VisualComponentOffset;
    if (Mover->MovementModes.IsEmpty())
    {
        Mover->MovementModes.Add(TEXT("Walking"),CreateDefaultSubobject<UWalkingMode>(TEXT("Walking")));
        Mover->MovementModes.Add(TEXT("Falling"),CreateDefaultSubobject<UFallingMode>(TEXT("Falling")));
        Mover->StartingMovementMode=TEXT("Walking");
    }
}

void ALocalRubberbandMoverPawn::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
    // Same class used by BP_LocalRubberbandGameMode in the comparison map.
    auto* RefClass=LoadClass<ALocalRubberbandCharacter>(nullptr,TEXT("/Game/Research/OwnerRecovery/Blueprints/BP_LocalRubberbandCharacter_Clean.BP_LocalRubberbandCharacter_Clean_C"));
    const auto* Ref=RefClass ? RefClass->GetDefaultObject<ALocalRubberbandCharacter>() : nullptr;
    if (!Ref) { UE_LOG(LogTemp,Error,TEXT("[LRB Parity] CMC reference unavailable")); return; }
    const auto* C=Ref->GetCharacterMovement();
    const auto* RC=Ref->GetCapsuleComponent();
    const auto* RM=Ref->GetMesh();
    const auto* RB=Ref->GetCameraBoom();
    const auto* RF=Ref->GetFollowCamera();
    Capsule->SetCapsuleSize(RC->GetUnscaledCapsuleRadius(),RC->GetUnscaledCapsuleHalfHeight());
    Capsule->SetCollisionProfileName(RC->GetCollisionProfileName());
    Mesh->SetSkeletalMesh(RM->GetSkeletalMeshAsset());
    NativeVisualAnchor->SetRelativeTransform(RM->GetRelativeTransform());
    Mesh->SetRelativeTransform(FTransform::Identity);
    // NativeVisualAnchor includes the reference mesh's feet/rotation offset.
    // Undo that base offset for the camera pivot, so the original boom transform
    // still starts at the displayed capsule center instead of the mesh origin.
    CameraFollowAnchor->SetRelativeLocation(NativeVisualAnchor->GetRelativeTransform().InverseTransformPosition(FVector::ZeroVector));
#if WITH_EDITOR
    DemoCameraDisplayOffset=CameraFollowAnchor->GetRelativeLocation();
#endif
    CameraFollowAnchor->SetWorldRotation(Capsule->GetComponentQuat());
    CameraFollowAnchor->SetWorldScale3D(Capsule->GetComponentScale());
    // The spring arm samples the final presentation after the pawn update.
    CameraBoom->AddTickPrerequisiteActor(this);
    for (int32 I=0;I<RM->GetNumMaterials();++I) Mesh->SetMaterial(I,RM->GetMaterial(I));
    CameraBoom->SetRelativeTransform(RB->GetRelativeTransform());
    CameraBoom->TargetArmLength=RB->TargetArmLength;
    CameraBoom->SocketOffset=RB->SocketOffset; CameraBoom->TargetOffset=RB->TargetOffset;
    CameraBoom->bUsePawnControlRotation=RB->bUsePawnControlRotation;
    CameraBoom->bInheritPitch=RB->bInheritPitch; CameraBoom->bInheritYaw=RB->bInheritYaw; CameraBoom->bInheritRoll=RB->bInheritRoll;
    CameraBoom->bDoCollisionTest=RB->bDoCollisionTest; CameraBoom->ProbeSize=RB->ProbeSize; CameraBoom->ProbeChannel=RB->ProbeChannel;
    CameraBoom->bEnableCameraLag=RB->bEnableCameraLag; CameraBoom->CameraLagSpeed=RB->CameraLagSpeed;
    CameraBoom->bEnableCameraRotationLag=RB->bEnableCameraRotationLag; CameraBoom->CameraRotationLagSpeed=RB->CameraRotationLagSpeed;
    CameraBoom->CameraLagMaxDistance=RB->CameraLagMaxDistance; CameraBoom->bUseCameraLagSubstepping=RB->bUseCameraLagSubstepping; CameraBoom->CameraLagMaxTimeStep=RB->CameraLagMaxTimeStep;
    FollowCamera->SetRelativeTransform(RF->GetRelativeTransform()); FollowCamera->SetFieldOfView(RF->FieldOfView); FollowCamera->bUsePawnControlRotation=RF->bUsePawnControlRotation;
    MoveAction=ReadAction(Ref,TEXT("MoveAction")); LookAction=ReadAction(Ref,TEXT("LookAction")); MouseLookAction=ReadAction(Ref,TEXT("MouseLookAction")); JumpAction=ReadAction(Ref,TEXT("JumpAction"));
    // ABP_PlayerCombat casts to ACharacter/CMC. Use the same locomotion blendspace instead of that incompatible graph.
    auto* Blend=LoadObject<UBlendSpace>(nullptr,TEXT("/Game/Shared/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
    if (Blend) { bSpeedAxisX=Blend->GetBlendParameter(0).DisplayName.Equals(TEXT("Speed"),ESearchCase::IgnoreCase); Mesh->PlayAnimation(Blend,true); }
    const bool bRoot=CallComponentSetter(Mover,TEXT("SetUpdatedComponent"),Capsule);
    const bool bVisual=CallComponentSetter(Mover,TEXT("SetPrimaryVisualComponent"),NativeVisualAnchor);
    // SetPrimaryVisualComponent may cache the base transform; explicitly set it after copying the mesh offset.
    if (UFunction* Fn=Mover->FindFunction(TEXT("SetBaseVisualComponentTransform")))
    {
        FStructOnScope Params(Fn);
        for (TFieldIterator<FStructProperty> It(Fn);It;++It)
            if (It->HasAnyPropertyFlags(CPF_Parm) && It->Struct==TBaseStructure<FTransform>::Get())
            { *It->ContainerPtrToValuePtr<FTransform>(Params.GetStructMemory())=NativeVisualAnchor->GetRelativeTransform(); Mover->ProcessEvent(Fn,Params.GetStructMemory()); break; }
    }
    VisualBaseLocation=NativeVisualAnchor->GetRelativeLocation();
    VisualBaseRotation=NativeVisualAnchor->GetRelativeRotation().Quaternion();
    Mover->OnPreSimulationTick.AddUniqueDynamic(this,&ALocalRubberbandMoverPawn::ObserveServerInput);
    Settings=FindLegacySettings(Mover);
    if (!Settings || Settings->HasAnyFlags(RF_ClassDefaultObject|RF_ArchetypeObject) || !Settings->IsIn(Mover))
    { UE_LOG(LogTemp,Error,TEXT("[LRB Parity] Instance movement settings unavailable")); return; }
    Settings->MaxSpeed=C->MaxWalkSpeed; Settings->Acceleration=C->MaxAcceleration;
    Settings->Deceleration=C->BrakingDecelerationWalking; Settings->GroundFriction=C->GroundFriction;
    Settings->BrakingFriction=C->BrakingFriction; Settings->BrakingFrictionFactor=C->BrakingFrictionFactor;
    Settings->bUseSeparateBrakingFriction=C->bUseSeparateBrakingFriction;
    Settings->TurningRate=C->RotationRate.Yaw; Settings->JumpUpwardsSpeed=C->JumpZVelocity;
    Settings->MaxStepHeight=C->MaxStepHeight; Settings->MaxWalkSlopeCosine=C->GetWalkableFloorZ();
    bReady=bRoot&&bVisual&&MoveAction&&Mesh->GetSkeletalMeshAsset()!=nullptr&&Blend!=nullptr;
    UE_LOG(LogTemp,Display,TEXT("[LRB Parity] %s ready=%d speed=%.1f accel=%.1f brake=%.1f friction=%.1f turn=%.1f camera=%.1f fov=%.1f"),*GetName(),bReady,Settings->MaxSpeed,Settings->Acceleration,Settings->Deceleration,Settings->GroundFriction,Settings->TurningRate,CameraBoom->TargetArmLength,FollowCamera->FieldOfView);
}

void ALocalRubberbandMoverPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    if (auto* E=Cast<UEnhancedInputComponent>(Input))
    {
        if (MoveAction) { E->BindAction(MoveAction,ETriggerEvent::Triggered,this,&ALocalRubberbandMoverPawn::Move); E->BindAction(MoveAction,ETriggerEvent::Completed,this,&ALocalRubberbandMoverPawn::StopMove); E->BindAction(MoveAction,ETriggerEvent::Canceled,this,&ALocalRubberbandMoverPawn::StopMove); }
        if (LookAction) E->BindAction(LookAction,ETriggerEvent::Triggered,this,&ALocalRubberbandMoverPawn::Look);
        if (MouseLookAction && MouseLookAction!=LookAction) E->BindAction(MouseLookAction,ETriggerEvent::Triggered,this,&ALocalRubberbandMoverPawn::Look);
        if (JumpAction) { E->BindAction(JumpAction,ETriggerEvent::Started,this,&ALocalRubberbandMoverPawn::JumpPressed); E->BindAction(JumpAction,ETriggerEvent::Completed,this,&ALocalRubberbandMoverPawn::JumpReleased); E->BindAction(JumpAction,ETriggerEvent::Canceled,this,&ALocalRubberbandMoverPawn::JumpReleased); }
    }
}
void ALocalRubberbandMoverPawn::Move(const FInputActionValue& V) { MoveAxes=V.Get<FVector2D>(); }
void ALocalRubberbandMoverPawn::StopMove(const FInputActionValue&) { MoveAxes=FVector2D::ZeroVector; }
void ALocalRubberbandMoverPawn::Look(const FInputActionValue& V) { const auto A=V.Get<FVector2D>(); AddControllerYawInput(A.X); AddControllerPitchInput(A.Y); }
void ALocalRubberbandMoverPawn::JumpPressed(const FInputActionValue&)
{
#if WITH_EDITOR
    if (bTestInput) return;
#endif
    bJumpHeld=bJumpEdge=true;
}
void ALocalRubberbandMoverPawn::JumpReleased(const FInputActionValue&) { bJumpHeld=false; }
FVector ALocalRubberbandMoverPawn::GetMoveIntent() const
{
    if (!IsLocallyControlled() || !GetController()) return FVector::ZeroVector;
#if WITH_EDITOR
    if (bTestInput) return TestIntent.GetClampedToMaxSize(1.f);
#endif
    const FRotationMatrix Yaw(FRotator(0.f,GetController()->GetControlRotation().Yaw,0.f));
    const FVector Raw=(Yaw.GetUnitAxis(EAxis::X)*MoveAxes.Y+Yaw.GetUnitAxis(EAxis::Y)*MoveAxes.X).GetClampedToMaxSize(1.f);
    if (bABCIntegration)
    {
        const auto Intent=ABCIntegration::MoveIntent({Raw.X,Raw.Y},IsABCWalkRequested());
        return FVector(Intent.x,Intent.y,0.);
    }
    return Raw;
}
void ALocalRubberbandMoverPawn::ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& Cmd)
{
    auto& Input=Cmd.InputCollection.FindOrAddMutableDataByType<FCharacterDefaultInputs>();
    const bool bLocal=IsLocallyControlled() && GetController();
    const FRotator Control=bLocal?GetController()->GetControlRotation():FRotator::ZeroRotator;
    const FVector Intent=GetMoveIntent();
    if (bLocal && GetLocalRole()==ROLE_AutonomousProxy)
    {
        if (++ProducedInputSequence==0) ++ProducedInputSequence;
        Cmd.InputCollection.FindOrAddMutableDataByType<FTxInputSequence>().Sequence=ProducedInputSequence;
        if (bABCIntegration) Cmd.InputCollection.FindOrAddMutableDataByType<FABCWalkInput>().bWalk=IsABCWalkRequested();
    }
    Input.ControlRotation=Control;
    Input.SetMoveInput(EMoveInputType::DirectionalIntent,Intent);
    Input.OrientationIntent=Intent.GetSafeNormal();
    Input.bIsJumpPressed=bLocal&&bJumpHeld; Input.bIsJumpJustPressed=bLocal&&bJumpEdge; bJumpEdge=false;
#if WITH_EDITOR
    if (bTestInput) { Input.bIsJumpPressed=false; Input.bIsJumpJustPressed=false; bJumpHeld=false; }
    if (bTestInput && bLocal && GetLocalRole()==ROLE_AutonomousProxy)
        TxTickRows+=FString::Printf(TEXT("%.6f,%d,%u,%.6f,%.6f\n"),FPlatformTime::Seconds(),SimTimeMs,ProducedInputSequence,Intent.X,Intent.Y);
#endif
    if (bLocal && GetLocalRole()==ROLE_AutonomousProxy && IsAmrEnabled())
        RecordAmrInput(ProducedInputSequence,Intent,Input.bIsJumpPressed||Input.bIsJumpJustPressed);
}
FVector ALocalRubberbandMoverPawn::GetVelocity() const
{
    // Public Blueprint getter, no dependency on a MinimalAPI native export.
    if (Mover)
        if (UFunction* Fn=Mover->FindFunction(TEXT("GetVelocity")))
        {
            FStructOnScope Params(Fn); Mover->ProcessEvent(Fn,Params.GetStructMemory());
            if (auto* P=CastField<FStructProperty>(Fn->GetReturnProperty()); P && P->Struct==TBaseStructure<FVector>::Get()) return *P->ContainerPtrToValuePtr<FVector>(Params.GetStructMemory());
        }
    return FVector::ZeroVector;
}
void ALocalRubberbandMoverPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateRecoveryPresentation(DeltaSeconds);
    SendAmrHistory();
    if (bABCIntegration && HasAuthority()) PublishABCSample();
    // Only the position follows Display; retain the original root/control
    // orientation policy. Do not inherit the display's speculative yaw.
    CameraFollowAnchor->SetWorldRotation(Capsule->GetComponentQuat());
    if (auto* Anim=Mesh->GetSingleNodeInstance())
    {
        const FVector V=bIsolated?DisplayVelocity:GetVelocity();
        const FVector Local=(bIsolated?FRotator(0.f,DisplayYaw,0.f):GetActorRotation()).UnrotateVector(V);
        const float Direction=V.Size2D()>1.f?FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Y,Local.X)),-45.0,45.0):0.f;
        Anim->SetBlendSpacePosition(bSpeedAxisX?FVector(V.Size2D(),Direction,0.f):FVector(Direction,V.Size2D(),0.f));
    }
}

bool ALocalRubberbandMoverPawn::SetDemoCameraPreset(int32 Preset)
{
    if (!CameraBoom || !FollowCamera || Preset<1 || Preset>3) return false;
    if (!IsLocallyControlled() || GetLocalRole()!=ROLE_AutonomousProxy) return false;
    if (Preset==DemoCameraPreset) return true;
    constexpr float ArmLengths[]={700.f,1100.f,1700.f};
    // UE pitch is measured from horizontal: -72.5 = 17.5 degrees from down.
    // Keep control yaw for camera-relative WASD, but do not inherit controller pitch/roll.
    CameraBoom->bUsePawnControlRotation=true;
    CameraBoom->bInheritPitch=false; CameraBoom->bInheritYaw=true; CameraBoom->bInheritRoll=false;
    CameraBoom->SetRelativeRotation(FRotator(-72.5f,0.f,0.f));
    CameraBoom->TargetArmLength=ArmLengths[Preset-1];
    CameraBoom->SocketOffset=FVector::ZeroVector; CameraBoom->TargetOffset=FVector::ZeroVector;
    FollowCamera->bUsePawnControlRotation=false;
    FollowCamera->SetRelativeTransform(FTransform::Identity);
    FollowCamera->SetFieldOfView(65.f);
    DemoCameraPreset=Preset;
    return true;
}

USceneComponent* ALocalRubberbandMoverPawn::GetNativeVisualAnchor() const { return NativeVisualAnchor.Get(); }
USceneComponent* ALocalRubberbandMoverPawn::GetDisplayAnchor() const { return MitigationVisualAnchor.Get(); }

void ALocalRubberbandMoverPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ALocalRubberbandMoverPawn,ConsumedInputSequence,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ALocalRubberbandMoverPawn,AmrGeneration,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(ALocalRubberbandMoverPawn,AmrResult,COND_OwnerOnly);
    DOREPLIFETIME(ALocalRubberbandMoverPawn,bABCIntegration);
    DOREPLIFETIME(ALocalRubberbandMoverPawn,ABCSample);
}

void ALocalRubberbandMoverPawn::ObserveServerInput(const FMoverTimeStep& Step,const FMoverInputCmdContext& Cmd)
{
    if (!HasAuthority() || Step.bIsResimulating) return;
#if WITH_EDITOR
    if (bTestInput)
    {
        const auto* Marker=Cmd.InputCollection.FindDataByType<FTxInputSequence>();
        const auto* Input=Cmd.InputCollection.FindDataByType<FCharacterDefaultInputs>();
        const FVector V=Input?Input->GetMoveInput():FVector::ZeroVector;
        TxTickRows+=FString::Printf(TEXT("%.6f,%d,%u,%.6f,%.6f\n"),FPlatformTime::Seconds(),Step.ServerFrame,Marker?Marker->Sequence:0u,V.X,V.Y);
    }
#endif
    if (bABCIntegration) ObserveABCInput(Cmd);
    if (IsAmrEnabled()) ObserveAmrFrame(Step,Cmd);
    // Native ACK remains independent of AMR: receipt is not approval.
    // A held/repeated command must not look like a fresh acknowledgement.
    if (const auto* Marker=Cmd.InputCollection.FindDataByType<FTxInputSequence>())
        if (Marker->Sequence!=0 && TxRecovery::IsNewer(Marker->Sequence,ConsumedInputSequence)) ConsumedInputSequence=Marker->Sequence;
}

void ALocalRubberbandMoverPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Mover)
    {
        Mover->OnPreSimulationTick.RemoveDynamic(this,&ALocalRubberbandMoverPawn::ObserveServerInput);
    }
    Super::EndPlay(Reason);
}

const TCHAR* ALocalRubberbandMoverPawn::GetRecoveryLabel() const
{
    if (bSafetyFallback && Recovery.phase!=TxRecovery::Phase::Normal) return TEXT("Safety fallback");
    switch(Recovery.phase)
    {
        case TxRecovery::Phase::Waiting: return TEXT("Local prediction");
        case TxRecovery::Phase::Recovering: return TEXT("Recovering");
        default: return TEXT("Normal");
    }
}

void ALocalRubberbandMoverPawn::FollowNativePresentation(const FVector& Native,const FVector& Velocity)
{
    if (bIsolated)
    {
        MitigationVisualAnchor->SetAbsolute(false,false,false);
        MitigationVisualAnchor->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
    }
    bIsolated=false;
    AmrClientPlanVelocity=FVector::ZeroVector;
    DisplayPosition=Native;
    DisplayVelocity=FVector(Velocity.X,Velocity.Y,0.);
    DisplayYaw=(NativeVisualAnchor->GetComponentQuat()*VisualBaseRotation.Inverse()).Rotator().Yaw;
    bPresentationInitialized=true;
}

bool ALocalRubberbandMoverPawn::IsDisplayPositionSafe(const FVector& Candidate,const FVector& NativeBase) const
{
    // The speculative mesh must not cross a blocker or leave the supported flat-ground space.
    // This is a conservative presentation guard, never a change to authoritative collision.
    FVector Gap=Candidate-NativeBase; Gap.Z=0.;
    if (Candidate.ContainsNaN() || Gap.SizeSquared()>1000.*1000. || !GetWorld()) return false;
    const FVector Root=Capsule->GetComponentLocation();
    const FVector Target=Root+Gap;
    FVector OldGap=DisplayPosition-NativeBase; OldGap.Z=0.;
    const FVector From=Root+OldGap;
    const float Radius=Capsule->GetScaledCapsuleRadius();
    const auto Shape=FCollisionShape::MakeCapsule(Radius,FMath::Max(Radius,Capsule->GetScaledCapsuleHalfHeight()-2.f));
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(TxDisplaySafety),false,this);
    const auto Blocked=[&](const FVector& A,const FVector& B)
    {
        return !A.Equals(B,.01) && GetWorld()->SweepSingleByProfile(Hit,A,B,Capsule->GetComponentQuat(),Capsule->GetCollisionProfileName(),Shape,Params);
    };
    if (Blocked(From,Target) || Blocked(Root,Target)) return false;
    // Ground support: do not extrapolate a jump, a fall, or movement off an edge.
    return GetWorld()->SweepSingleByProfile(Hit,Target,Target-FVector(0.,0.,12.),Capsule->GetComponentQuat(),Capsule->GetCollisionProfileName(),Shape,Params)
        && !Hit.bStartPenetrating && Hit.ImpactNormal.Z>=Settings->MaxWalkSlopeCosine;
}

void ALocalRubberbandMoverPawn::UpdateRecoveryPresentation(float Dt)
{
    AmrClientPlanVelocity=FVector::ZeroVector;
    if (!bReady) return;
    if (!IsLocallyControlled() || GetLocalRole()!=ROLE_AutonomousProxy)
    {
        if (bPresentationInitialized)
        {
            FollowNativePresentation(NativeVisualAnchor->GetComponentLocation(),FVector::ZeroVector);
            Recovery=TxRecovery::State{};
            bPresentationInitialized=false;
            bSafetyFallback=false;
        }
        return;
    }
    const double Now=FPlatformTime::Seconds();
    const FVector Native=NativeVisualAnchor->GetComponentLocation();
    const FVector Velocity=GetVelocity();
#if WITH_EDITOR
    // Checkpoint/PlayDemo OFF: bypass the custom visual state machine entirely.
    // The legacy TX and AMR suites deliberately retain their historical baseline.
    const bool bNativeOnly=bNativeWhenAmrOff && !IsAmrEnabled();
    USceneComponent* CameraParent=bNativeOnly?static_cast<USceneComponent*>(Capsule.Get()):MitigationVisualAnchor.Get();
    if (CameraFollowAnchor->GetAttachParent()!=CameraParent)
    {
        CameraFollowAnchor->AttachToComponent(CameraParent,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        CameraFollowAnchor->SetRelativeLocation(bNativeOnly?FVector::ZeroVector:DemoCameraDisplayOffset);
    }
    if (bNativeOnly)
    {
        FollowNativePresentation(Native,Velocity);
        Recovery=TxRecovery::State{};
        bSafetyFallback=false;
        return;
    }
#endif
    const auto PreviousPhase=Recovery.phase;
    // Detect a gross Native displacement using the last displayed position BEFORE
    // copying Native into Display. Never use the editor packet injection flag.
    const FVector NativeDelta=Native-DisplayPosition;
    const bool bNativeJump=bPresentationInitialized && PreviousPhase==TxRecovery::Phase::Normal
        && TxRecovery::IsNativeJump({NativeDelta.X,NativeDelta.Y},Settings->MaxSpeed,Dt);
    Recovery.update(Now,ProducedInputSequence,ConsumedInputSequence,bNativeJump);
    if (Recovery.phase!=PreviousPhase)
    {
        if (Recovery.phase==TxRecovery::Phase::Waiting)
        { AmrEpisodeAck=ConsumedInputSequence; bAmrLongWait=false; }
        if (Recovery.phase==TxRecovery::Phase::Recovering) bAmrLongWait=Now-PhaseStartTime>=.30;
        PhaseStartTime=Now;
    }
    const bool bProgressive=IsAmrEnabled() && AmrResult.Generation==AmrGeneration && AmrResult.Status==ETxAmrStatus::Queued;
    if (Recovery.phase==TxRecovery::Phase::Normal && bProgressive && bPresentationInitialized)
    { Recovery.phase=TxRecovery::Phase::Recovering; PhaseStartTime=Now; }
    if (Recovery.phase==TxRecovery::Phase::Normal)
    {
        bSafetyFallback=false;
        FollowNativePresentation(Native,Velocity);
        return;
    }
    // Give the authority a short opportunity to commit before chasing the old Native.
    // Safety checks still run; the delay never exceeds 250ms and is not a fault flag.
    const bool bAmrSettled=AmrResult.Generation==AmrGeneration && TxRecovery::IsNewer(AmrResult.GapEnd,AmrEpisodeAck) && !IsAmrBusy();
    const bool bWaiting=Recovery.phase==TxRecovery::Phase::Waiting ||
        (IsAmrEnabled() && bAmrLongWait && !bAmrSettled && Now-PhaseStartTime<.25);
    // Once a guard fails, do not repeatedly detach and snap within the same outage.
    if (bSafetyFallback || !bPresentationInitialized || Dt<=0.f || Dt>.1f || bJumpHeld || FMath::Abs(Velocity.Z)>50. || Now-PhaseStartTime>(bWaiting?2.0:(IsAmrEnabled()?12.0:3.0)))
    {
        bSafetyFallback=true;
        FollowNativePresentation(Native,Velocity);
        if (!bWaiting) Recovery.finishRecovery();
        return;
    }
    const FVector Intent=GetMoveIntent();
    auto V=TxRecovery::AdvanceVelocity({DisplayVelocity.X,DisplayVelocity.Y},{Intent.X,Intent.Y},
        FMath::Max(0.,static_cast<double>(Settings->MaxSpeed)),FMath::Max(0.,static_cast<double>(Settings->Acceleration)),FMath::Max(0.,static_cast<double>(Settings->Deceleration)),Dt);
    if (!bWaiting && IsAmrEnabled())
    {
        const FVector RootNative=Native-DisplayPosition;
        // Native has already incorporated server authority and replayed pending
        // inputs. Only the residual is applied; raw server travel is never added twice.
        FVector Residual=RootNative;
        if (bProgressive)
        {
            // Compare the next throttled live step against the moving native
            // anchor. Do not chase an obsolete historical teleport target.
            Residual-=Intent*Settings->MaxSpeed*TxAmr::LiveFraction*Dt;
        }
        const FVector PaceV=bProgressive?AmrResult.ServerObservedVelocity:Velocity;
        V=TxAmr::ClientVelocity({DisplayVelocity.X,DisplayVelocity.Y},{Intent.X,Intent.Y},
            {Residual.X,Residual.Y},{PaceV.X,PaceV.Y},Settings->MaxSpeed,Settings->Acceleration,Settings->Deceleration,Dt,bProgressive);
        AmrClientPlanVelocity=FVector(V.x,V.y,0.);
    }
    DisplayVelocity=FVector(V.x,V.y,0.);
    TxRecovery::XY Next{DisplayPosition.X+V.x*Dt,DisplayPosition.Y+V.y*Dt};
    if (!bWaiting && !IsAmrEnabled()) Next=TxRecovery::RecoveryStep({DisplayPosition.X,DisplayPosition.Y},V,
        {Native.X,Native.Y},Settings->MaxSpeed,Dt);
    const FVector Candidate(Next.x,Next.y,Native.Z);
    const FVector NativeBase=Capsule->GetComponentTransform().TransformPosition(VisualBaseLocation);
    if (!IsDisplayPositionSafe(Candidate,NativeBase))
    {
        bSafetyFallback=true;
        FollowNativePresentation(Native,Velocity);
        if (!bWaiting) Recovery.finishRecovery();
        return;
    }
    const float NativeYaw=(NativeVisualAnchor->GetComponentQuat()*VisualBaseRotation.Inverse()).Rotator().Yaw;
    const float DesiredYaw=bWaiting?(Intent.IsNearlyZero()?DisplayYaw:static_cast<float>(Intent.Rotation().Yaw)):NativeYaw;
    DisplayYaw=FMath::FixedTurn(DisplayYaw,DesiredYaw,FMath::Max(0.f,static_cast<float>(Settings->TurningRate))*Dt);
    if (!bWaiting && IsAmrEnabled() && !bProgressive && FVector::Dist2D(Candidate,Native)<=2. && FVector::Dist2D(DisplayPosition,Native)<=Settings->MaxSpeed*1.15*Dt+2.)
    {
        Recovery.finishRecovery(); FollowNativePresentation(Native,Velocity); return;
    }
    if (!bWaiting && !IsAmrEnabled() && FVector::Dist2D(Candidate,Native)<=1.
        && FVector::Dist2D(DisplayPosition,Native)<=(Settings->MaxSpeed+400.)*Dt
        && FMath::Abs(FMath::FindDeltaAngleDegrees(DisplayYaw,NativeYaw))<=2.)
    {
        Recovery.finishRecovery();
        FollowNativePresentation(Native,Velocity);
        return;
    }
    // Absolute location/rotation keep later parent Root/Native changes from dragging the mesh.
    if (!bIsolated) MitigationVisualAnchor->SetAbsolute(true,true,false);
    bIsolated=true;
    DisplayPosition=Candidate;
    MitigationVisualAnchor->SetWorldLocationAndRotation(DisplayPosition,FRotator(0.f,DisplayYaw,0.f).Quaternion()*VisualBaseRotation);
}

#if WITH_EDITOR
float ALocalRubberbandMoverPawn::GetTxMaxSpeed() const { return Settings?Settings->MaxSpeed:0.f; }
#endif
