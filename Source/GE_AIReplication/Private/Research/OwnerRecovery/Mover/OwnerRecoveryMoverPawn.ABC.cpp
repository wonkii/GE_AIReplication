#include "OwnerRecoveryMoverPawn.h"
#include "Research/Integration/Mover/ABCWalkInput.h"
#include "Research/OwnerRecovery/Core/TxInputSequence.h"
#include "Research/ObserverSmoothing/Core/ObserverJitter.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "MoverDataModelTypes.h"

#if WITH_EDITOR
void AOwnerRecoveryMoverPawn::EnableABCIntegration()
{
    if (HasAuthority() && GetWorld() && GetWorld()->WorldType==EWorldType::PIE &&
        GetWorld()->GetMapName().EndsWith(TEXT("Lv_OwnerRecoveryCompare")) && !GetController())
    {
        bABCIntegration=true;
        ForceNetUpdate();
    }
}
#endif

bool AOwnerRecoveryMoverPawn::IsABCWalkRequested() const
{
    const auto* PC=Cast<APlayerController>(GetController());
    return bABCIntegration && IsLocallyControlled() && PC &&
        (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift));
}

void AOwnerRecoveryMoverPawn::ObserveABCInput(const FMoverInputCmdContext& Cmd)
{
    // Only fresh native commands are diagnostic state advances; no side RPC.
    const auto* Seq=Cmd.InputCollection.FindDataByType<FTxInputSequence>();
    const auto* Walk=Cmd.InputCollection.FindDataByType<FABCWalkInput>();
    const auto* Move=Cmd.InputCollection.FindDataByType<FCharacterDefaultInputs>();
    if (!Seq || !Seq->Sequence || !Walk || !Move ||
        !TxRecovery::IsNewer(Seq->Sequence,ABCLatestInput.Sequence)) return;
    const FVector V=Move->GetMoveInput();
    if (V.ContainsNaN() || V.Size2D()>1.015) return;
    ABCLatestInput.Sequence=Seq->Sequence;
    ABCLatestInput.bWalk=Walk->bWalk;
    ABCLatestInput.bHasWalkState=true;
    ABCLatestInput.IntentMagnitude=V.Size2D();
}

void AOwnerRecoveryMoverPawn::OnRep_ABCSample()
{
    if (GetLocalRole()!=ROLE_SimulatedProxy || !GetWorld()) return;
    // Arrival timing of a 20 Hz replicated diagnostic property, NOT raw NP packets.
    if (ObserverJitter::Update(GetWorld()->GetRealTimeSeconds(),ABCSample.ServerStamp,
        ABCIntegration::MaxSampleAge,ABCLastArrival,ABCLastStamp,ABCJitter,ABCGap)) ABCFilter.Reset();
}

bool AOwnerRecoveryMoverPawn::IsABCSampleFresh() const
{
    return GetWorld() && ABCLastArrival>=0. &&
        GetWorld()->GetRealTimeSeconds()-ABCLastArrival<=ABCIntegration::MaxSampleAge;
}

float AOwnerRecoveryMoverPawn::GetABCSmoothTime() const
{
    return ABCObserverMode==0?0.f:static_cast<float>(ABCIntegration::SmoothTime(ABCJitter,ABCObserverMode==2));
}

void AOwnerRecoveryMoverPawn::SetABCObserverMode(int32 Mode)
{
    if (!bABCIntegration || GetLocalRole()!=ROLE_SimulatedProxy) return;
    Mode=FMath::Clamp(Mode,0,2);
    if (Mode!=ABCObserverMode) { ABCObserverMode=Mode; ABCFilter.Reset(); }
}

void AOwnerRecoveryMoverPawn::PublishABCSample()
{
    if (!bReady || !HasAuthority() || !bABCIntegration || !GetWorld()) return;
    const double Now=GetWorld()->GetRealTimeSeconds();
    if (Now>=ABCNextSample)
    {
        ABCNextSample=Now+.05;
        ABCSample=ABCLatestInput;
        ABCSample.ServerStamp=static_cast<float>(Now);
    }
}

void AOwnerRecoveryMoverPawn::UpdateABCObserverPresentation(float Dt)
{
    if (!bReady || !bABCIntegration || GetLocalRole()!=ROLE_SimulatedProxy || !GetWorld() || !NativeVisualAnchor || !MitigationVisualAnchor) return;
    const FVector Native=NativeVisualAnchor->GetComponentLocation();
    const bool bActive=ABCObserverMode!=0 && IsABCSampleFresh() && !Native.ContainsNaN();
    const auto RestoreNative=[&]() {
        ABCFilter.Reset();
        if (bABCVisualOverride)
        {
            MitigationVisualAnchor->SetAbsolute(false,false,false);
            MitigationVisualAnchor->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
            bABCVisualOverride=false;
        }
    };
    if (!bActive) { RestoreNative(); return; }
    const auto XY=ABCFilter.Update({Native.X,Native.Y},Dt,GetABCSmoothTime(),true);
    const FVector Candidate(XY.x,XY.y,Native.Z);
    // Same conservative display guard used by B: never change collision/root.
    // Start the sweep from the native position, not a stale owner display value.
    DisplayPosition=Native;
    if (!IsDisplayPositionSafe(Candidate,Native)) { RestoreNative(); return; }
    MitigationVisualAnchor->SetWorldLocation(Candidate);
    bABCVisualOverride=true;
}
