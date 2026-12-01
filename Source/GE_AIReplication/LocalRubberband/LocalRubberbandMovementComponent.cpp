#include "LocalRubberbandMovementComponent.h"
#include "LocalRubberbandRecordingSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "LocalRubberbandCharacter.h"
#include "LocalRubberbandManual.h"
#include "LocalRubberbandComparisonSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerState.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
void ULocalRubberbandMovementComponent::OnClientCorrectionReceived(
    FNetworkPredictionData_Client_Character& ClientData, float TimeStamp,
    FVector NewLocation, FVector NewVelocity, FMovementBaseInterfaceData* NewMovementBaseInterfaceData,
    FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection)
{
    // Preserve the pre-correction root before CMC changes it. Group callbacks
    // until the saved-move replay finishes; the recorder is not required.
    if (IsDemoPawn())
    {
        RemoveDemoVisualOffset();
        if (!bDemoPending)
        {
            DemoBeforeCorrection = CharacterOwner->GetActorLocation();
            bDemoPending = true;
        }
        ++DemoCorrectionCount;
    }
    if (CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_AutonomousProxy && GetWorld())
    {
        if (auto* Recorder = GetWorld()->GetSubsystem<ULocalRubberbandRecordingSubsystem>())
        {
            const int32 Id = Recorder->RecordCorrection(*CharacterOwner, TimeStamp, NewLocation, NewVelocity,
                bBaseRelativePosition, ServerMovementMode, ClientData.SavedMoves.Num());
            if (Id > 0)
            {
                if (FirstEvent == 0) { FirstEvent = Id; BeforeFirst = CharacterOwner->GetActorLocation(); }
                LastEvent = Id;
            }
        }
    }
    Super::OnClientCorrectionReceived(ClientData, TimeStamp, NewLocation, NewVelocity, NewMovementBaseInterfaceData,
        NewBaseBoneName, bHasBase, bBaseRelativePosition, ServerMovementMode, ServerGravityDirection);
}
bool ULocalRubberbandMovementComponent::ClientUpdatePositionAfterServerUpdate()
{
    const bool bObserve = FirstEvent > 0 && CharacterOwner && GetWorld();
    const FVector BeforeReplay = bObserve ? CharacterOwner->GetActorLocation() : FVector::ZeroVector;
    const bool bResult = Super::ClientUpdatePositionAfterServerUpdate();
    if (bObserve && CharacterOwner)
    {
        if (auto* Recorder = GetWorld()->GetSubsystem<ULocalRubberbandRecordingSubsystem>())
        {
            Recorder->RecordReplay(*CharacterOwner, FirstEvent, LastEvent, BeforeFirst, BeforeReplay, bResult);
        }
        ResetObservation();
    }
    if (bDemoPending && IsDemoPawn()) CompleteDemoCorrection();
    return bResult;
}

bool ULocalRubberbandMovementComponent::IsDemoPawn() const
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    return CharacterOwner && CharacterOwner->IsLocallyControlled() &&
        CharacterOwner->GetLocalRole()==ROLE_AutonomousProxy &&
        (LocalRubberbandManual::IsManualMap(GetWorld()) || ULocalRubberbandComparisonSubsystem::IsComparisonMap(GetWorld())) && GetWorld()->GetNetMode()==NM_Client;
#else
    return false;
#endif
}

void ULocalRubberbandMovementComponent::ToggleDemoMitigation()
{
    if (!IsDemoPawn()) return;
    if (const auto* R=GetWorld()->GetSubsystem<ULocalRubberbandRecordingSubsystem>(); R && R->IsRecording()) return;
    RemoveDemoVisualOffset();
    bDemoMitigation = !bDemoMitigation;
    // Mode changes affect future corrections; clear old residual immediately.
    DemoVisualOffset = FVector::ZeroVector;
    bDemoPending = false;
}

void ULocalRubberbandMovementComponent::SetComparisonMitigation(bool bEnabled)
{
    if (!IsDemoPawn() || !ULocalRubberbandComparisonSubsystem::IsComparisonMap(GetWorld())) return;
    bDemoFaults = false;
    if (bDemoMitigation != bEnabled) ToggleDemoMitigation();
}

void ULocalRubberbandMovementComponent::ToggleDemoFaults()
{
    if (!IsDemoPawn()) return;
    if (const auto* R=GetWorld()->GetSubsystem<ULocalRubberbandRecordingSubsystem>(); R && R->IsRecording()) return;
    bDemoFaults = !bDemoFaults;
    DemoFaultClock = 0.f;
}

void ULocalRubberbandMovementComponent::DisableDemoForRecording()
{
    RemoveDemoVisualOffset();
    bDemoMitigation = bDemoFaults = bDemoPending = false;
    DemoVisualOffset = FVector::ZeroVector;
    DemoFaultClock = 0.f;
}

void ULocalRubberbandMovementComponent::RemoveDemoVisualOffset()
{
    if (auto* C = Cast<ALocalRubberbandCharacter>(CharacterOwner))
    {
        if (auto* Mesh=C->GetMesh(); Mesh && !DemoAppliedMeshOffset.IsNearlyZero())
            Mesh->SetRelativeLocation(Mesh->GetRelativeLocation()-DemoAppliedMeshOffset);
        if (auto* Boom=C->GetCameraBoom(); Boom && !DemoAppliedCameraOffset.IsNearlyZero())
            Boom->TargetOffset -= DemoAppliedCameraOffset;
    }
    DemoAppliedMeshOffset = DemoAppliedCameraOffset = FVector::ZeroVector;
}

void ULocalRubberbandMovementComponent::ApplyDemoVisualOffset()
{
    auto* C=Cast<ALocalRubberbandCharacter>(CharacterOwner);
    if (!C || !bDemoMitigation || DemoVisualOffset.IsNearlyZero()) return;
    // Visual-only offset. Test clearance with a slightly shortened capsule
    // to avoid treating the supporting floor as an obstacle.
    auto* Capsule=C->GetCapsuleComponent();
    if (!Capsule || !IsMovingOnGround()) { DemoVisualOffset=FVector::ZeroVector; return; }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LRBDemoVisual),false,C);
    FHitResult Hit;
    const FVector Start=C->GetActorLocation();
    const float Radius=Capsule->GetScaledCapsuleRadius();
    const float HalfHeight=FMath::Max(Radius,Capsule->GetScaledCapsuleHalfHeight()-3.f);
    if (GetWorld()->SweepSingleByProfile(Hit,Start,Start+DemoVisualOffset,Capsule->GetComponentQuat(),
        Capsule->GetCollisionProfileName(),FCollisionShape::MakeCapsule(Radius,HalfHeight),Params))
    {
        DemoVisualOffset=FVector::ZeroVector;
        return;
    }
    if (auto* Mesh=C->GetMesh(); Mesh && Mesh->GetAttachParent() && !Mesh->IsUsingAbsoluteLocation())
    {
        DemoAppliedMeshOffset=Mesh->GetAttachParent()->GetComponentTransform().InverseTransformVector(DemoVisualOffset);
        Mesh->SetRelativeLocation(Mesh->GetRelativeLocation()+DemoAppliedMeshOffset);
    }
    if (auto* Boom=C->GetCameraBoom())
    {
        DemoAppliedCameraOffset=DemoVisualOffset;
        Boom->TargetOffset += DemoAppliedCameraOffset;
    }
}

void ULocalRubberbandMovementComponent::CompleteDemoCorrection()
{
    bDemoPending=false;
    const FVector Shift=DemoBeforeCorrection-CharacterOwner->GetActorLocation();
    DemoLastShift=Shift.Size();
    if (!bDemoMitigation || !IsMovingOnGround() || FMath::Abs(Shift.Z)>30.f)
    {
        DemoVisualOffset=FVector::ZeroVector;
        return;
    }
    // Accumulate a new correction while another is still decaying. Never
    // hide more than 200 cm; do not change root, velocity or saved moves.
    DemoVisualOffset=(DemoVisualOffset+FVector(Shift.X,Shift.Y,0.f)).GetClampedToMaxSize(200.f);
    DemoDecaySpeed=DemoVisualOffset.Size()/0.45f;
}

bool ULocalRubberbandMovementComponent::TryDemoFault()
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (!IsDemoPawn() || !GEngine || !CharacterOwner->GetPlayerState() || !IsMovingOnGround() || Velocity.Size2D()<150.f) return false;
    if (const auto* R=GetWorld()->GetSubsystem<ULocalRubberbandRecordingSubsystem>(); R && R->IsRecording()) return false;
    // Same-process, manual-map-only test fault. Never trust a client location
    // or use an RPC to modify the server in a real game.
    UWorld* Server=nullptr;
    for (const FWorldContext& Context:GEngine->GetWorldContexts())
    {
        UWorld* Candidate=Context.World();
        if (!LocalRubberbandManual::IsManualMap(Candidate) || Candidate->GetNetMode()!=NM_DedicatedServer) continue;
        if (Server) return false;
        Server=Candidate;
    }
    if (!Server) return false;
    const int32 Id=CharacterOwner->GetPlayerState()->GetPlayerId();
    for (TActorIterator<ALocalRubberbandCharacter> It(Server); It; ++It)
    {
        auto* C=*It;
        if (!C->HasAuthority() || !C->GetPlayerState() || C->GetPlayerState()->GetPlayerId()!=Id) continue;
        if (!C->GetCharacterMovement()->IsMovingOnGround() || C->GetVelocity().Size2D()<150.f) return false;
        const FVector Before=C->GetActorLocation();
        const FVector Dir=C->GetVelocity().GetSafeNormal2D();
        // Backward shift on the server only; the client must receive a real
        // CMC correction. Sweep so the test cannot force passage through walls.
        C->SetActorLocation(Before-Dir*150.f,true,nullptr,ETeleportType::None);
        if (FVector::Dist(Before,C->GetActorLocation())>1.f)
        {
            ++DemoFaultCount;
            return true;
        }
        return false;
    }
#endif
    return false;
}

void ULocalRubberbandMovementComponent::TickDemo(float DeltaTime)
{
    if (!bDemoTickOrderSet)
    {
        if (auto* C=Cast<ALocalRubberbandCharacter>(CharacterOwner))
            if (auto* Boom=C->GetCameraBoom()) Boom->AddTickPrerequisiteComponent(this);
        bDemoTickOrderSet=true;
    }
    // The comparison map uses the same packet fault for both backends.
    if (ULocalRubberbandComparisonSubsystem::IsComparisonMap(GetWorld())) return;
    // Retry shortly if standing or no matching server pawn; inject only
    // every four seconds after a successful disturbance.
    if (bDemoFaults)
    {
        DemoFaultClock+=DeltaTime;
        if (DemoFaultClock>=4.f) DemoFaultClock=TryDemoFault()?0.f:3.5f;
    }
    if (GEngine)
    {
        const FString Status=FString::Printf(TEXT("%s | M: Toggle mitigation | R: Auto test %s\nTest shifts: %d | CMC corrections: %d | Last replay shift: %.0f cm | Visual offset: %.0f cm"),
            bDemoMitigation?TEXT("MITIGATION ON"):TEXT("BASELINE OFF"), bDemoFaults?TEXT("ON"):TEXT("OFF"),
            DemoFaultCount,DemoCorrectionCount,DemoLastShift,DemoVisualOffset.Size());
        GEngine->AddOnScreenDebugMessage(912340,0.25f,bDemoMitigation?FColor::Green:FColor::Yellow,Status);
    }
}

void ULocalRubberbandMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    const bool bDemo=IsDemoPawn();
    if (bDemo) RemoveDemoVisualOffset();
    // Decay an existing offset before replay so a newly received correction
    // is displayed at its full initial offset on this frame.
    if (bDemo && bDemoMitigation)
        DemoVisualOffset=FMath::VInterpConstantTo(DemoVisualOffset,FVector::ZeroVector,DeltaTime,DemoDecaySpeed);
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    if (!bDemo || !IsDemoPawn()) return;
    // Fallback for a correction with no saved moves to replay.
    if (bDemoPending) CompleteDemoCorrection();
    ApplyDemoVisualOffset();
    TickDemo(DeltaTime);
}
