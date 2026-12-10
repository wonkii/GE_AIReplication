#include "LocalRubberbandMoverPawn.h"
#include "Research/OwnerRecovery/Core/TxInputSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "HAL/PlatformTime.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "MoveLibrary/MovementUtilsTypes.h"
#include "MoverDataModelTypes.h"
#include "UObject/UnrealType.h"
#include "UObject/StructOnScope.h"

namespace
{
    TxAmr::Intent ReadAmrIntent(const FCharacterDefaultInputs* Input)
    {
        if (!Input) return {};
        const FVector V=Input->GetMoveInput();
        return {{V.X,V.Y},Input->bIsJumpPressed||Input->bIsJumpJustPressed};
    }
    bool IsAmrWalking(UMoverComponent* Component)
    {
        // Blueprint getter avoids relying on a MinimalAPI native export.
        if (UFunction* Fn=Component->FindFunction(TEXT("GetMovementModeName")))
        {
            FStructOnScope Params(Fn); Component->ProcessEvent(Fn,Params.GetStructMemory());
            if (const auto* P=CastField<FNameProperty>(Fn->GetReturnProperty()))
                return P->GetPropertyValue_InContainer(Params.GetStructMemory())==FName(TEXT("Walking"));
        }
        return false;
    }
    bool ValidIntent(const TxAmr::Intent& I)
    { return FMath::IsFinite(I.move.x)&&FMath::IsFinite(I.move.y)&&I.move.length()<=1.015; }
    FVector XYVector(TxRecovery::XY V) { return FVector(V.x,V.y,0.); }
    bool IsTerminal(ETxAmrStatus Status)
    { return Status!=ETxAmrStatus::Idle && Status!=ETxAmrStatus::AwaitingHistory && Status!=ETxAmrStatus::Queued; }
}

const TCHAR* ALocalRubberbandMoverPawn::AmrStatusLabel(ETxAmrStatus S)
{
    switch(S)
    {
        case ETxAmrStatus::AwaitingHistory: return TEXT("Waiting for history");
        case ETxAmrStatus::NoChange: return TEXT("No material correction / small gap");
        case ETxAmrStatus::Queued: return TEXT("Progressive recovery active");
        case ETxAmrStatus::Applied: return TEXT("Progressive debt settled (observed)");
        case ETxAmrStatus::RejectedWindow: return TEXT("Rejected: time / sequence window");
        case ETxAmrStatus::RejectedInput: return TEXT("Rejected: input / jump");
        case ETxAmrStatus::RejectedSafety: return TEXT("Rejected: collision / ground");
        case ETxAmrStatus::RejectedModel: return TEXT("Rejected: model / budget");
        case ETxAmrStatus::Expired: return TEXT("Expired: history unavailable");
        case ETxAmrStatus::ApplyUnconfirmed: return TEXT("Progressive recovery incomplete");
        default: return TEXT("Ready / no sequence gap");
    }
}

void ALocalRubberbandMoverPawn::SetAmrDemoEnabled(bool bEnable)
{
#if WITH_EDITOR
    if (!HasAuthority() || !GetWorld() || GetWorld()->WorldType!=EWorldType::PIE ||
        !GetWorld()->GetMapName().EndsWith(TEXT("Lv_LocalRubberbandCompare")) ||
        IsLocallyControlled() || bEnable==IsAmrEnabled() || IsAmrBusy()) return;
    if (bEnable) BindAmrMovement();
    ++AmrGeneration; // odd = enabled; reject packets from previous generations
    AmrResult=FTxAmrResult{}; AmrResult.Generation=AmrGeneration;
    AmrReceivedHistory.Reset(); AmrLedger.Reset(); AmrPlan={};
    AmrDebt.Reset(); AmrPendingFrame=INDEX_NONE;
    AmrAnchorSequence=AmrFreshSequence=0; AmrAnchorFrame=AmrFreshFrame=AmrCloseFrame=0;
    AmrLastReceive=-100.;
    ForceNetUpdate();
    UE_LOG(LogTemp,Display,TEXT("[AMR] enabled=%d generation=%u"),int32(bEnable),AmrGeneration);
#endif
}

void ALocalRubberbandMoverPawn::RecordAmrInput(uint32 Sequence,const FVector& Intent,bool bJump)
{
    if (AmrClientGeneration!=AmrGeneration)
    {
        AmrClientGeneration=AmrGeneration; AmrClientHistory.Reset();
        AmrLastSend=-100.; AmrSendUntil=0.; bAmrLongWait=false;
    }
    const TxAmr::Intent I{{Intent.X,Intent.Y},bJump};
    if (!ValidIntent(I) || !Sequence) { AmrClientHistory.Reset(); return; }
    if (!AmrClientHistory.IsEmpty() && Sequence!=AmrClientHistory.Last().Sequence+1u) AmrClientHistory.Reset();
    if (AmrClientHistory.Num()>=TxAmr::HistoryCount) AmrClientHistory.RemoveAt(0,1,EAllowShrinking::No);
    AmrClientHistory.Add({Sequence,I});
}

void ALocalRubberbandMoverPawn::SendAmrHistory()
{
    if (!bReady || !IsAmrEnabled() || !IsLocallyControlled() || GetLocalRole()!=ROLE_AutonomousProxy ||
        AmrClientGeneration!=AmrGeneration || AmrClientHistory.IsEmpty()) return;
    const double Now=FPlatformTime::Seconds();
    if (Recovery.phase!=TxRecovery::Phase::Normal) AmrSendUntil=Now+.75;
    if (Now>AmrSendUntil || Now-AmrLastSend<TxAmr::SendPeriod) return;
    const uint32 First=AmrClientHistory[0].Sequence;
    if (!TxAmr::ValidRange(First,AmrClientHistory.Num())) return;
    TArray<uint8> Packed; Packed.Reserve(AmrClientHistory.Num()*TxAmr::BytesPerInput);
    for (const auto& S:AmrClientHistory)
    {
        Packed.Add(TxAmr::PackAxis(S.Input.move.x)); Packed.Add(TxAmr::PackAxis(S.Input.move.y));
        Packed.Add(S.Input.jump?1:0);
    }
    AmrLastSend=Now;
    ServerSubmitAmrHistory(AmrGeneration,First,Packed);
}

void ALocalRubberbandMoverPawn::ServerSubmitAmrHistory_Implementation(uint32 Generation,uint32 First,const TArray<uint8>& Packed)
{
    // Unreliable compact history: max 540 bytes of intent data, never a client position,
    // velocity, duration or teleport target. No reliable head-of-line backlog.
    if (!HasAuthority() || !IsAmrEnabled() || Generation!=AmrGeneration || !bReady || !AmrFreshSequence ||
        Packed.Num()%TxAmr::BytesPerInput!=0) return;
    const int32 Count=Packed.Num()/TxAmr::BytesPerInput;
    if (!TxAmr::ValidRange(First,Count)) return;
    const double Now=FPlatformTime::Seconds();
    if (Now-AmrLastReceive<.05) return;
    AmrLastReceive=Now;
    const uint32 Last=First+static_cast<uint32>(Count-1);
    if ((Last>AmrFreshSequence && Last-AmrFreshSequence>TxAmr::PacketLead) ||
        (AmrFreshSequence>Last && AmrFreshSequence-Last>TxAmr::MaxTail)) return;
    if (!AmrReceivedHistory.IsEmpty() && Last<AmrReceivedHistory.Last().Sequence) return;
    TArray<FTxAmrSample> Decoded; Decoded.Reserve(Count);
    for (int32 I=0; I<Count; ++I)
    {
        TxAmr::Intent Value;
        if (!TxAmr::Decode(Packed.GetData()+I*TxAmr::BytesPerInput,Value)) return;
        Decoded.Add({First+static_cast<uint32>(I),Value});
    }
    AmrReceivedHistory=MoveTemp(Decoded);
}

const FTxAmrFrame* ALocalRubberbandMoverPawn::FindAmrFrame(int32 Frame) const
{
    if (AmrLedger.IsEmpty()) return nullptr;
    const int64 Index=static_cast<int64>(Frame)-AmrLedger[0].Frame;
    return Index>=0 && Index<AmrLedger.Num() && AmrLedger[static_cast<int32>(Index)].Frame==Frame
        ? &AmrLedger[static_cast<int32>(Index)]:nullptr;
}
const FTxAmrSample* ALocalRubberbandMoverPawn::FindAmrSample(uint32 Sequence) const
{
    if (AmrReceivedHistory.IsEmpty() || Sequence<AmrReceivedHistory[0].Sequence) return nullptr;
    const uint32 Index=Sequence-AmrReceivedHistory[0].Sequence;
    return Index<static_cast<uint32>(AmrReceivedHistory.Num())?&AmrReceivedHistory[static_cast<int32>(Index)]:nullptr;
}

void ALocalRubberbandMoverPawn::FinishAmr(ETxAmrStatus Status)
{
    AmrResult.Status=Status;
    if (IsTerminal(Status)) { AmrDebt.Reset(); AmrPendingFrame=INDEX_NONE; AmrResult.Preview.Reset(); }
    ForceNetUpdate();
    if (IsTerminal(Status) || Status==ETxAmrStatus::Queued)
    {
        UE_LOG(LogTemp,Display,TEXT("[AMR PIR] remaining=%.2fcm segments=%d netQueueProgress=%.2fcm serverLossDelta=%s reason=%s"),AmrResult.RemainingCm,AmrResult.RemainingSegments,AmrResult.DeliveredCm,*AmrResult.ServerLossDelta.ToCompactString(),*AmrResult.SafetyReason);
        UE_LOG(LogTemp,Display,TEXT("[AMR] generation=%u gapEnd=%u status=%s missing=%d replaced=%d windowFrames=%d unsimulatedSlots=%d correction=%.2fcm modelError=%.2fcm before=%s candidate=%s actual=%s"),
            AmrResult.Generation,AmrResult.GapEnd,AmrStatusLabel(Status),AmrResult.Missing,AmrResult.Replaced,
            AmrResult.WindowFrames,AmrResult.UnsimulatedSlots,AmrResult.CorrectionCm,AmrResult.ModelErrorCm,*AmrResult.Before.ToCompactString(),*AmrResult.Candidate.ToCompactString(),*GetActorLocation().ToCompactString());
    }
}

void ALocalRubberbandMoverPawn::ObserveAmrFrame(const FMoverTimeStep& Step,const FMoverInputCmdContext& Cmd)
{
    if (!HasAuthority() || !bReady || !Settings || !Capsule || Step.bIsResimulating) return;
    const auto* Marker=Cmd.InputCollection.FindDataByType<FTxInputSequence>();
    const auto* Input=Cmd.InputCollection.FindDataByType<FCharacterDefaultInputs>();
    const double Dt=Step.StepMs*.001;
    if (Dt<.014 || Dt>.020 || Step.ServerFrame<0) // fixed 60Hz only
    {
        if (IsAmrBusy()) FinishAmr(ETxAmrStatus::RejectedWindow);
        AmrLedger.Reset(); AmrFreshSequence=0; return;
    }
    FTxAmrFrame Current;
    Current.Frame=Step.ServerFrame; Current.Sequence=Marker?Marker->Sequence:0u;
    Current.Input=ReadAmrIntent(Input); Current.Position=Capsule->GetComponentLocation();
    Current.Velocity=GetVelocity(); Current.Dt=Dt; Current.bWalking=IsAmrWalking(Mover.Get());
    if (!AmrLedger.IsEmpty())
    {
        const FTxAmrFrame Prev=AmrLedger.Last();
        const int64 Span=static_cast<int64>(Current.Frame)-Prev.Frame;
        if (Span<=0) return; // duplicate callback is not another time slot
        if (Span>TxAmr::MaxMissing+TxAmr::MaxTail+1)
        {
            if (IsAmrBusy()) FinishAmr(ETxAmrStatus::RejectedWindow);
            AmrLedger.Reset(); AmrFreshSequence=0;
        }
        else for (int32 I=1; I<Span; ++I)
        {
            // Global server frame advanced without a pawn sim callback. Record an
            // unused time slot, not an invented native command or client timestamp.
            FTxAmrFrame Idle=Prev; Idle.Frame=Prev.Frame+I; Idle.Sequence=0;
            Idle.Input={}; Idle.bSimulated=false; Idle.Dt=Dt;
            AmrLedger.Add(Idle);
        }
    }
    AmrLedger.Add(Current);
    if (AmrLedger.Num()>TxAmr::MaxLedger) AmrLedger.RemoveAt(0,AmrLedger.Num()-TxAmr::MaxLedger,EAllowShrinking::No);

    if (AmrResult.Status==ETxAmrStatus::Queued)
    {
        // No second historical replay across frames modified by the first one.
        const bool bNewGap=AmrFreshSequence && Current.Sequence && Current.Sequence>AmrFreshSequence && Current.Sequence-AmrFreshSequence>1;
        if (bNewGap || (Current.Sequence && Current.Sequence<AmrFreshSequence)) { AmrResult.SafetyReason=TEXT("New native gap/regression during recovery"); FinishAmr(ETxAmrStatus::ApplyUnconfirmed); }
        else AdvanceAmrDebt(Current);
        AmrLedger.Reset(); AmrLedger.Add(Current);
        AmrFreshSequence=Current.Sequence; AmrFreshFrame=Current.Frame;
        return;
    }

    if (Current.Sequence && AmrFreshSequence && Current.Sequence<AmrFreshSequence && !TxRecovery::IsNewer(Current.Sequence,AmrFreshSequence))
    {
        if (AmrResult.Status==ETxAmrStatus::AwaitingHistory) FinishAmr(ETxAmrStatus::RejectedWindow);
        UE_LOG(LogTemp,Warning,TEXT("[AMR] native sequence regression: current=%u highWater=%u"),Current.Sequence,AmrFreshSequence);
        // Native NP owns consumed inputs. Do not attempt another recovery across a regression.
        AmrLedger.Reset(); AmrFreshSequence=0; AmrReceivedHistory.Reset();
        return;
    }
    if (Current.Sequence && (!AmrFreshSequence || TxRecovery::IsNewer(Current.Sequence,AmrFreshSequence)))
    {
        if (AmrFreshSequence && Current.Sequence<AmrFreshSequence) // sequence wrap: fail closed
        {
            if (IsAmrBusy()) FinishAmr(ETxAmrStatus::RejectedWindow);
            AmrReceivedHistory.Reset(); AmrLedger.Reset(); AmrLedger.Add(Current);
        }
        else if (AmrFreshSequence && Current.Sequence-AmrFreshSequence>1u)
        {
            if (AmrResult.Status==ETxAmrStatus::AwaitingHistory) FinishAmr(ETxAmrStatus::RejectedWindow);
            // Do not overwrite diagnostics for a active progressive queue or chain corrections.
            if (AmrResult.Status!=ETxAmrStatus::Queued)
            {
                AmrAnchorSequence=AmrFreshSequence; AmrAnchorFrame=AmrFreshFrame; AmrCloseFrame=Current.Frame;
                AmrResult=FTxAmrResult{}; AmrResult.Generation=AmrGeneration; AmrResult.GapEnd=Current.Sequence;
                AmrResult.Missing=static_cast<int32>(FMath::Min(Current.Sequence-AmrFreshSequence-1u,100000u));
                AmrResult.Before=AmrResult.Candidate=Current.Position;
                AmrResult.WindowFrames=AmrCloseFrame-AmrAnchorFrame;
                if (AmrResult.Missing<TxAmr::MinMissing) FinishAmr(ETxAmrStatus::NoChange);
                else if (!TxAmr::MakePlan(AmrAnchorFrame,AmrAnchorSequence,AmrCloseFrame,Current.Sequence,AmrPlan))
                    FinishAmr(ETxAmrStatus::RejectedWindow);
                else FinishAmr(ETxAmrStatus::AwaitingHistory);
            }
        }
        AmrFreshSequence=Current.Sequence; AmrFreshFrame=Current.Frame;
    }
    if (AmrResult.Status==ETxAmrStatus::AwaitingHistory) TryAmrRecovery(Current);
}

bool ALocalRubberbandMoverPawn::IsAmrSegmentSafe(const FVector& From,const FVector& To)
{
    // Diagnostic-only change: preserve every v0.1 acceptance condition.
    const auto Fail=[&](const TCHAR* Reason,const FVector& Point)
    {
        AmrResult.SafetyReason=Reason;
        AmrResult.SafetyPoint=Point.ContainsNaN()?GetActorLocation():Point;
        UE_LOG(LogTemp,Warning,TEXT("[AMR Safety] %s point=%s from=%s to=%s"),Reason,*Point.ToCompactString(),*From.ToCompactString(),*To.ToCompactString());
        return false;
    };
    if (!GetWorld() || !Settings || From.ContainsNaN() || To.ContainsNaN() || FMath::Abs(From.Z-To.Z)>.1)
        return Fail(TEXT("invalid / nonplanar segment"),To);
    const float Radius=Capsule->GetScaledCapsuleRadius();
    const float HalfHeight=Capsule->GetScaledCapsuleHalfHeight();
    const auto Shape=FCollisionShape::MakeCapsule(Radius,FMath::Max(Radius,HalfHeight-.5f));
    const auto FloorShape=FCollisionShape::MakeCapsule(Radius,FMath::Max(Radius,HalfHeight-2.f));
    FCollisionQueryParams Params(SCENE_QUERY_STAT(TxAmrSafety),false,this);
    FHitResult Hit;
    if (!From.Equals(To,.01) && GetWorld()->SweepSingleByProfile(Hit,From,To,Capsule->GetComponentQuat(),Capsule->GetCollisionProfileName(),Shape,Params))
        return Fail(TEXT("horizontal capsule sweep blocked"),Hit.Location);
    if (GetWorld()->OverlapBlockingTestByProfile(To,Capsule->GetComponentQuat(),Capsule->GetCollisionProfileName(),Shape,Params))
        return Fail(TEXT("destination capsule overlap"),To);
    const int32 Count=FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(From,To)/20.));
    if (Count>100) return Fail(TEXT("ground sample budget"),To);
    for (int32 I=0; I<=Count; ++I)
    {
        const FVector P=FMath::Lerp(From,To,static_cast<double>(I)/Count);
        if (!GetWorld()->SweepSingleByProfile(Hit,P,P-FVector(0.,0.,12.),Capsule->GetComponentQuat(),Capsule->GetCollisionProfileName(),FloorShape,Params))
            return Fail(TEXT("no ground within 12cm"),P);
        if (Hit.bStartPenetrating) return Fail(TEXT("ground sweep starts penetrating"),P);
        if (Hit.ImpactNormal.Z<FMath::Max(.98,static_cast<double>(Settings->MaxWalkSlopeCosine)))
            return Fail(TEXT("ground slope rejected"),P);
        if (!Hit.GetComponent()) return Fail(TEXT("ground component missing"),P);
        if (Hit.GetComponent()->Mobility!=EComponentMobility::Static) return Fail(TEXT("ground is not Static"),P);
    }
    return true;
}

void ALocalRubberbandMoverPawn::TryAmrRecovery(const FTxAmrFrame& Current)
{
    if (Current.Frame-AmrCloseFrame>TxAmr::MaxTail) { FinishAmr(ETxAmrStatus::Expired); return; }
    const auto* Anchor=FindAmrFrame(AmrAnchorFrame); const auto* Close=FindAmrFrame(AmrCloseFrame);
    if (!Anchor || !Close || !Anchor->bSimulated || !Close->bSimulated) { FinishAmr(ETxAmrStatus::RejectedWindow); return; }
    const auto* First=FindAmrSample(AmrAnchorSequence); const auto* Last=FindAmrSample(AmrResult.GapEnd);
    if (!First || !Last) return; // retry within bounded server-frame deadline
    if (!TxAmr::Matches(First->Input,Anchor->Input) || !TxAmr::Matches(Last->Input,Close->Input))
    { FinishAmr(ETxAmrStatus::RejectedInput); return; }
    const double Speed=Settings->MaxSpeed, Accel=Settings->Acceleration, Brake=Settings->Deceleration;
    if (!FMath::IsFinite(Speed) || !FMath::IsFinite(Accel) || !FMath::IsFinite(Brake) || Speed<=0. || Accel<0. || Brake<0. ||
        Speed>1500. || Anchor->Velocity.ContainsNaN() || Current.Velocity.ContainsNaN() || Current.Position.ContainsNaN() || Anchor->Velocity.Size2D()>Speed*1.10 ||
        FMath::Abs(Anchor->Velocity.Z)>20. || FMath::Abs(Current.Velocity.Z)>20. || !ValidIntent(Current.Input) || Current.Input.jump || !Current.bWalking)
    { FinishAmr(ETxAmrStatus::RejectedInput); return; }

    FVector Baseline=Anchor->Position, Replay=Anchor->Position;
    TArray<FVector> OrderedDebt;
    TxRecovery::XY BaseV{Anchor->Velocity.X,Anchor->Velocity.Y}, ReplayV=BaseV;
    double ReplacedTime=0., TotalTime=0.;
    int32 UnsimulatedSlots=0;
    uint32 NativeHighWater=AmrAnchorSequence;
    if (!IsAmrSegmentSafe(Anchor->Position,Anchor->Position)) { FinishAmr(ETxAmrStatus::RejectedSafety); return; }
    // Replay the original native commands and the counterfactual on the SAME server
    // frame interval. Replace only repeated/empty slots; do not append missing time.
    for (int32 F=AmrAnchorFrame; F<Current.Frame; ++F)
    {
        const auto* Slot=FindAmrFrame(F);
        if (!Slot || !Slot->bWalking || !ValidIntent(Slot->Input) || Slot->Input.jump || Slot->Position.ContainsNaN() || Slot->Velocity.ContainsNaN() ||
            FMath::Abs(Slot->Velocity.Z)>20. || FMath::Abs(Slot->Position.Z-Anchor->Position.Z)>4.)
        { FinishAmr(ETxAmrStatus::RejectedInput); return; }
        TotalTime+=Slot->Dt;
        const FVector OldDifference=Replay-Baseline;
        if (Slot->bSimulated)
        {
            const FVector Next=Baseline+XYVector(TxAmr::Step(BaseV,Slot->Input,Speed,Accel,Brake,Slot->Dt));
            // Baseline is a model of what actually happened, not a candidate path.
            // Large native/approximation divergence is rejected below.
            Baseline=Next;
        }
        TxAmr::Intent Desired=Slot->Input;
        const bool bReplace=F>=AmrPlan.firstFrame && F<AmrCloseFrame;
        if (bReplace)
        {
            if (!TxAmr::IsReplaceable(Slot->Sequence,AmrAnchorSequence)) { FinishAmr(ETxAmrStatus::RejectedWindow); return; }
            const auto* Sample=FindAmrSample(AmrPlan.firstSequence+static_cast<uint32>(F-AmrPlan.firstFrame));
            if (!Sample || Sample->Input.jump) { FinishAmr(ETxAmrStatus::RejectedInput); return; }
            Desired=Sample->Input; ReplacedTime+=Slot->Dt;
            if (!Slot->bSimulated) ++UnsimulatedSlots;
        }
        else if (Slot->bSimulated && Slot->Sequence)
        {
            if (Slot->Sequence<NativeHighWater) { FinishAmr(ETxAmrStatus::RejectedWindow); return; }
            // Compare only fresh native commands. Fault-fill may intentionally change
            // intent while retaining the previous sequence marker.
            if (Slot->Sequence>NativeHighWater)
            {
                if (const auto* Sample=FindAmrSample(Slot->Sequence); Sample && !TxAmr::Matches(Sample->Input,Slot->Input))
                { FinishAmr(ETxAmrStatus::RejectedInput); return; }
                NativeHighWater=Slot->Sequence;
            }
        }
        if (Slot->bSimulated || bReplace)
        {
            const FVector Next=Replay+XYVector(TxAmr::Step(ReplayV,Desired,Speed,Accel,Brake,Slot->Dt));
            if (!IsAmrSegmentSafe(Replay,Next)) { FinishAmr(ETxAmrStatus::RejectedSafety); return; }
            Replay=Next;
        }
        const FVector Piece=(Replay-Baseline)-OldDifference;
        if (!Piece.IsNearlyZero(.00001))
        {
            // Merge adjacent almost-collinear differential samples, not separated turns.
            if (!OrderedDebt.IsEmpty() && FVector::DotProduct(OrderedDebt.Last().GetSafeNormal(),Piece.GetSafeNormal())>.985)
                OrderedDebt.Last()+=Piece;
            else OrderedDebt.Add(Piece);
        }
    }
    const double ModelError=FVector::Dist2D(Baseline,Current.Position);
    AmrResult.ModelErrorCm=static_cast<float>(ModelError);
    // Reject large disagreements instead of treating approximation error as lost travel.
    // A differential correction cancels common model bias; the actual root remains the base.
    if (ModelError>FMath::Clamp(20.+Speed*TotalTime*.10,35.,100.) || ReplacedTime>1.70 ||
        FMath::Abs(Current.Position.Z-Anchor->Position.Z)>4.)
    { FinishAmr(ETxAmrStatus::RejectedModel); return; }
    AmrResult.ServerLossDelta=Close->Position-Anchor->Position;
    const FVector Correction=Replay-Baseline;
    const FVector Target=Current.Position+Correction;
    AmrResult.Before=Current.Position; AmrResult.Candidate=Target;
    AmrResult.CorrectionCm=static_cast<float>(Correction.Size2D());
    // A reverse input can change displacement by up to 2*speed per replaced second.
    // Additionally cap one correction at 1000cm for this bounded demo.
    if (Target.ContainsNaN() || Correction.Size2D()>FMath::Min(1000.,2.*Speed*ReplacedTime+Speed*.20))
    { FinishAmr(ETxAmrStatus::RejectedModel); return; }
    // No instant chord test: the actual progressive movement is swept every step.
    // Historical replay itself was checked above. The new route may be blocked.
    AmrResult.Replaced=AmrPlan.count;
    AmrResult.UnsimulatedSlots=UnsimulatedSlots;
    if (Correction.Size2D()<20.) { FinishAmr(ETxAmrStatus::NoChange); return; }
    if (!bAmrHookBound) { AmrResult.SafetyReason=TEXT("Mover generated-movement hook unavailable"); FinishAmr(ETxAmrStatus::ApplyUnconfirmed); return; }
    double PathBudget=0.; for (const FVector& D:OrderedDebt) PathBudget+=D.Size2D();
    if (PathBudget>FMath::Min(1800.,2.*Speed*ReplacedTime+Speed*.4)) { FinishAmr(ETxAmrStatus::RejectedModel); return; }
    AmrDebt=MoveTemp(OrderedDebt);
    AmrResult.RemainingCm=static_cast<float>(PathBudget); AmrResult.RemainingSegments=AmrDebt.Num();
    AmrProgressStart=Current.Frame; AmrPendingFrame=INDEX_NONE;
    AmrResult.ServerObservedVelocity=Current.Velocity;
    UpdateAmrPreview(Current);
    FinishAmr(ETxAmrStatus::Queued);
}

void ALocalRubberbandMoverPawn::BindAmrMovement()
{
    // Blueprint-exposed API, avoid linking a possibly MinimalAPI native export.
    // Check reflected signature before binding so a different engine version
    // fails closed instead of silently applying an incompatible callback.
    bAmrHookBound=false;
    if (!Mover || !HasAuthority()) return;
    UFunction* Bind=Mover->FindFunction(TEXT("BindProcessGeneratedMovement"));
    UFunction* Callback=FindFunction(GET_FUNCTION_NAME_CHECKED(ALocalRubberbandMoverPawn,ProcessAmrMovement));
    if (Bind && Callback)
    {
        FStructOnScope Params(Bind);
        for (TFieldIterator<FDelegateProperty> It(Bind);It;++It)
        {
            if (!It->HasAnyPropertyFlags(CPF_Parm) || !It->SignatureFunction || !It->SignatureFunction->IsSignatureCompatibleWith(Callback)) continue;
            auto* Delegate=It->ContainerPtrToValuePtr<FScriptDelegate>(Params.GetStructMemory());
            Delegate->BindUFunction(this,Callback->GetFName());
            Mover->ProcessEvent(Bind,Params.GetStructMemory()); bAmrHookBound=true; break;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("[AMR PIR] generated movement hook bound=%d"),int32(bAmrHookBound));
}

void ALocalRubberbandMoverPawn::AdvanceAmrDebt(const FTxAmrFrame& Current)
{
    if (Current.Frame-AmrProgressStart>540 || !Current.bWalking || Current.Input.jump || !ValidIntent(Current.Input) || Current.Position.ContainsNaN() || Current.Velocity.ContainsNaN())
    { AmrResult.SafetyReason=TEXT("Recovery deadline or unsupported movement state"); FinishAmr(ETxAmrStatus::ApplyUnconfirmed); return; }
    if (AmrPendingFrame!=INDEX_NONE)
    {
        if (Current.Frame!=AmrPendingFrame+1 || AmrDebt.IsEmpty()) { AmrResult.SafetyReason=TEXT("Nonconsecutive recovery observation"); FinishAmr(ETxAmrStatus::ApplyUnconfirmed); return; }
        FVector Actual=Current.Position-AmrPendingStart; Actual.Z=0.;
        if (FMath::Abs(Current.Position.Z-AmrPendingStart.Z)>4. || (Actual-AmrPendingVelocity*AmrPendingDt).Size2D()>3.)
        { AmrResult.SafetyReason=TEXT("Actual step differed from approved movement (blocked or changed mode)"); FinishAmr(ETxAmrStatus::ApplyUnconfirmed); return; }
        const double OldLength=AmrDebt[0].Size2D();
        const auto Left=TxAmr::Settle({AmrDebt[0].X,AmrDebt[0].Y},{Actual.X,Actual.Y},{AmrPendingLive.X,AmrPendingLive.Y},AmrPendingDt);
        AmrDebt[0]=XYVector(Left);
        AmrResult.DeliveredCm+=static_cast<float>(OldLength-Left.length());
        if (Left.length()<=TxAmr::DebtEpsilon) AmrDebt.RemoveAt(0,1,EAllowShrinking::No);
        AmrPendingFrame=INDEX_NONE;
    }
    else if (Current.Frame>AmrProgressStart)
    { AmrResult.SafetyReason=TEXT("No generated movement callback observed"); FinishAmr(ETxAmrStatus::ApplyUnconfirmed); return; }
    AmrResult.ServerObservedVelocity=Current.Velocity;
    double Remaining=0.; for (const FVector& D:AmrDebt) Remaining+=D.Size2D();
    AmrResult.RemainingCm=static_cast<float>(Remaining); AmrResult.RemainingSegments=AmrDebt.Num();
    if (AmrDebt.IsEmpty()) { AmrResult.RemainingCm=0.; FinishAmr(ETxAmrStatus::Applied); return; }
    if (Remaining>1800.) { FinishAmr(ETxAmrStatus::RejectedModel); return; }
    UpdateAmrPreview(Current);
    if ((Current.Frame-AmrProgressStart)%6==0) ForceNetUpdate();
}

void ALocalRubberbandMoverPawn::ProcessAmrMovement(const FMoverTickStartData& StartState,const FMoverTimeStep& Step,FProposedMove& Proposed)
{
    if (!IsInGameThread() || !HasAuthority() || !IsAmrEnabled() || AmrResult.Status!=ETxAmrStatus::Queued || Step.bIsResimulating || AmrDebt.IsEmpty()) return;
    if (AmrPendingFrame==Step.ServerFrame) return; // one full fixed tick; no extra substep credit
    if (AmrLedger.IsEmpty() || AmrLedger.Last().Frame!=Step.ServerFrame || !AmrLedger.Last().bWalking || StartState.SyncState.MovementMode!=FName(TEXT("Walking"))) return;
    const auto& Current=AmrLedger.Last();
    const double Dt=Step.StepMs*.001;
    if (FMath::Abs(Dt-Current.Dt)>.0001 || Current.Input.jump || Proposed.LinearVelocity.ContainsNaN()) return;
    const auto Plan=TxAmr::PlanStep({Current.Velocity.X,Current.Velocity.Y},Current.Input.move,{AmrDebt[0].X,AmrDebt[0].Y},Settings->MaxSpeed,Settings->Acceleration,Settings->Deceleration,Dt);
    const FVector Desired=XYVector(Plan.velocity);
    if (!IsAmrSegmentSafe(Current.Position,Current.Position+Desired*Dt)) { FinishAmr(ETxAmrStatus::RejectedSafety); return; }
    Proposed.LinearVelocity=Desired;
    AmrPendingStart=Current.Position; AmrPendingLive=XYVector(Plan.live); AmrPendingVelocity=Desired; AmrPendingDt=Dt; AmrPendingFrame=Step.ServerFrame;
}

void ALocalRubberbandMoverPawn::UpdateAmrPreview(const FTxAmrFrame& Current)
{
    // Pure look-ahead of the same scheduler, with constant current intent.
    // No future collision guarantee: actual step revalidated before execution.
    AmrResult.Preview.Reset(); AmrResult.Preview.Add(Current.Position);
    TArray<FVector> Debt=AmrDebt; FVector Pos=Current.Position; TxRecovery::XY V{Current.Velocity.X,Current.Velocity.Y};
    for (int32 I=0;I<90 && !Debt.IsEmpty();++I)
    {
        const auto Plan=TxAmr::PlanStep(V,Current.Input.move,{Debt[0].X,Debt[0].Y},Settings->MaxSpeed,Settings->Acceleration,Settings->Deceleration,Current.Dt);
        V=Plan.velocity; Pos+=XYVector(V)*Current.Dt;
        Debt[0]=XYVector(TxAmr::Settle({Debt[0].X,Debt[0].Y},V*Current.Dt,Plan.live,Current.Dt));
        if (Debt[0].Size2D()<=TxAmr::DebtEpsilon) Debt.RemoveAt(0,1,EAllowShrinking::No);
        if ((I+1)%6==0 || Debt.IsEmpty()) AmrResult.Preview.Add(Pos);
    }
}
