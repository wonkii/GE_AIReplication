#include "LocalRubberbandMoverPawn.h"
#include "LocalRubberbandCharacter.h"
#include "Mitigation/RollbackAdaptiveSmoothingComponent.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "EngineGlobals.h"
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
    RavsComponent=CreateDefaultSubobject<URollbackAdaptiveSmoothingComponent>(TEXT("Ravs"));
    Mesh=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(MitigationVisualAnchor);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CameraBoom=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    CameraBoom->SetupAttachment(Capsule);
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
    auto* RefClass=LoadClass<ALocalRubberbandCharacter>(nullptr,TEXT("/Game/SCB/LocalRubberband/BP_LocalRubberbandCharacter_Clean.BP_LocalRubberbandCharacter_Clean_C"));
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
    auto* Blend=LoadObject<UBlendSpace>(nullptr,TEXT("/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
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
    CameraBoom->AddTickPrerequisiteComponent(RavsComponent);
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
void ALocalRubberbandMoverPawn::JumpPressed(const FInputActionValue&) { bJumpHeld=bJumpEdge=true; }
void ALocalRubberbandMoverPawn::JumpReleased(const FInputActionValue&) { bJumpHeld=false; }
void ALocalRubberbandMoverPawn::ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& Cmd)
{
    auto& Input=Cmd.InputCollection.FindOrAddMutableDataByType<FCharacterDefaultInputs>();
    const bool bLocal=IsLocallyControlled() && GetController();
    const FRotator Control=bLocal?GetController()->GetControlRotation():FRotator::ZeroRotator;
    const FRotationMatrix Yaw(FRotator(0.f,Control.Yaw,0.f));
    const FVector Intent=bLocal&&bResearchIntent&&GetLocalRole()==ROLE_AutonomousProxy?ResearchIntent:bLocal?(Yaw.GetUnitAxis(EAxis::X)*MoveAxes.Y+Yaw.GetUnitAxis(EAxis::Y)*MoveAxes.X).GetClampedToMaxSize(1.f):FVector::ZeroVector;
    if(bLocal) RavsComponent->SetIntent(Intent);
    Input.ControlRotation=Control;
    Input.SetMoveInput(EMoveInputType::DirectionalIntent,Intent);
    Input.OrientationIntent=Intent.GetSafeNormal();
    Input.bIsJumpPressed=bLocal&&bJumpHeld; Input.bIsJumpJustPressed=bLocal&&bJumpEdge; bJumpEdge=false;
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
    if (auto* Anim=Mesh->GetSingleNodeInstance())
    {
        const FVector V=GetVelocity();
        const FVector Local=GetActorRotation().UnrotateVector(V);
        const float Direction=V.Size2D()>1.f?FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Local.Y,Local.X)),-45.0,45.0):0.f;
        Anim->SetBlendSpacePosition(bSpeedAxisX?FVector(V.Size2D(),Direction,0.f):FVector(Direction,V.Size2D(),0.f));
    }
}

// Only called for the fresh autonomous diagnostic pawn. No movement or collision changes.
bool ALocalRubberbandMoverPawn::SetDiagnosticCameraFollow(bool bFollow)
{
    if (!IsLocallyControlled() || GetLocalRole()!=ROLE_AutonomousProxy || !CameraBoom || !Mesh || !Capsule) return false;
    USceneComponent* Parent=bFollow?static_cast<USceneComponent*>(Mesh.Get()):static_cast<USceneComponent*>(Capsule.Get());
    if (CameraBoom->GetAttachParent()==Parent) return true;
    return CameraBoom->AttachToComponent(Parent,FAttachmentTransformRules::KeepWorldTransform);
}

bool ALocalRubberbandMoverPawn::SetDemoCameraPreset(int32 Preset)
{
    if (!CameraBoom || !FollowCamera || Preset<0 || Preset>3) return false;
    if (Preset!=0 && (!IsLocallyControlled() || GetLocalRole()!=ROLE_AutonomousProxy)) return false;
    if (Preset==DemoCameraPreset) return true;
    auto& B=DemoCameraBackup;
    if (DemoCameraPreset==0)
    {
        B.ArmTransform=CameraBoom->GetRelativeTransform();
        B.CameraTransform=FollowCamera->GetRelativeTransform();
        B.SocketOffset=CameraBoom->SocketOffset; B.TargetOffset=CameraBoom->TargetOffset;
        B.ArmLength=CameraBoom->TargetArmLength; B.FOV=FollowCamera->FieldOfView;
        B.bArmControl=CameraBoom->bUsePawnControlRotation; B.bCameraControl=FollowCamera->bUsePawnControlRotation;
        B.bPitch=CameraBoom->bInheritPitch; B.bYaw=CameraBoom->bInheritYaw; B.bRoll=CameraBoom->bInheritRoll;
    }
    if (Preset==0)
    {
        CameraBoom->SetRelativeTransform(B.ArmTransform);
        FollowCamera->SetRelativeTransform(B.CameraTransform);
        CameraBoom->SocketOffset=B.SocketOffset; CameraBoom->TargetOffset=B.TargetOffset;
        CameraBoom->TargetArmLength=B.ArmLength; FollowCamera->SetFieldOfView(B.FOV);
        CameraBoom->bUsePawnControlRotation=B.bArmControl; FollowCamera->bUsePawnControlRotation=B.bCameraControl;
        CameraBoom->bInheritPitch=B.bPitch; CameraBoom->bInheritYaw=B.bYaw; CameraBoom->bInheritRoll=B.bRoll;
    }
    else
    {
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
    }
    DemoCameraPreset=Preset;
    // A deliberate lens/arm change is not a rollback. Do not carry camera recovery across it.
    CameraRavs.reset(); CameraRavsFrame=~uint64(0);
    bRavsCameraSample=bRavsCameraBlocked=bRavsCameraEligible=false;
    return true;
}

void ALocalRubberbandMoverPawn::ConfigureRavs(int32 Mode)
{
    if(IsLocallyControlled() && GetLocalRole()==ROLE_AutonomousProxy) { CameraRavs.s=RavsCamera::forMode(Mode); CameraRavs.reset(); CameraRavsFrame=~uint64(0); bRavsCameraBlocked=bRavsCameraSample=bRavsCameraEligible=false; RavsComponent->Configure(Mover,NativeVisualAnchor,MitigationVisualAnchor,Capsule,Mode); }
}

URollbackAdaptiveSmoothingComponent* ALocalRubberbandMoverPawn::GetRavs() const { return RavsComponent.Get(); }
USceneComponent* ALocalRubberbandMoverPawn::GetNativeVisualAnchor() const { return NativeVisualAnchor.Get(); }

// View-only stabilization after normal spring-arm evaluation. Never edits component or pawn transforms.
void ALocalRubberbandMoverPawn::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime,OutResult);
    if(!IsLocallyControlled() || GetLocalRole()!=ROLE_AutonomousProxy || !RavsComponent || !CameraBoom || !MitigationVisualAnchor) return;
    RavsBaseCamera=OutResult.Location; RavsBaseCameraFrame=GFrameCounter;
    bRavsCameraSample=true;
    if(RavsComponent->GetMode()!=12 && RavsComponent->GetMode()!=13 && RavsComponent->GetMode()!=14) return;
    const auto ToXY=[](const FVector& V){return Ravs::V{V.X,V.Y};};
    if(CameraRavsFrame!=GFrameCounter)
    {
        CameraRavsFrame=GFrameCounter;
        bRavsCameraBlocked=false;
        bRavsCameraEligible=RavsComponent->IsCameraCorrectionEligible();
        CameraRavs.step({ToXY(MitigationVisualAnchor->GetComponentLocation()),ToXY(OutResult.Location),ToXY(GetVelocity()),DeltaTime,bRavsCameraEligible});
    }
    const auto& E=CameraRavs.out.offset;
    if(E.len()<1e-6) return;
    const FVector Desired=OutResult.Location+FVector(E.x,E.y,0.);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RavsCameraSafety),false,this);
    FHitResult Hit;
    const auto Shape=FCollisionShape::MakeSphere(FMath::Max(5.f,CameraBoom->ProbeSize));
    // Reject on either camera-path or arm-path obstruction. Native spring-arm collision remains authoritative.
    const FVector ArmOrigin=CameraBoom->GetComponentLocation()+CameraBoom->TargetOffset;
    if(!GetWorld() || CameraBoom->IsCollisionFixApplied() ||
       GetWorld()->SweepSingleByChannel(Hit,OutResult.Location,Desired,FQuat::Identity,CameraBoom->ProbeChannel,Shape,Params) ||
       GetWorld()->SweepSingleByChannel(Hit,ArmOrigin,Desired,FQuat::Identity,CameraBoom->ProbeChannel,Shape,Params))
    {
        CameraRavs.rejectOffset(); bRavsCameraBlocked=true; return;
    }
    OutResult.Location=Desired;
}
