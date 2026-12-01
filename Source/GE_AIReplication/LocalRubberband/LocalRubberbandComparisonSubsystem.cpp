#include "LocalRubberbandComparisonSubsystem.h"
#include "LocalRubberbandAutoPlan.h"
#include "LocalRubberbandMoverPawn.h"
#include "GameFramework/PlayerInput.h"
#include "EnhancedActionKeyMapping.h"
#include "LocalRubberbandCharacter.h"
#include "LocalRubberbandMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "Components/ActorComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "InputMappingContext.h"
#include "InputCoreTypes.h"
#include "HAL/PlatformTime.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"
#include "MoverComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "DrawDebugHelpers.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include <type_traits>

bool ULocalRubberbandComparisonSubsystem::IsComparisonMap(const UWorld* W)
{
    return W && W->WorldType == EWorldType::PIE && W->GetMapName().EndsWith(TEXT("Lv_LocalRubberbandCompare"));
}

bool ULocalRubberbandComparisonSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::PIE;
}

TStatId ULocalRubberbandComparisonSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(ULocalRubberbandComparisonSubsystem, STATGROUP_Tickables);
}

#if WITH_EDITOR && DO_ENABLE_NET_TEST
namespace
{
    ULocalRubberbandMovementComponent* CMC(APawn* P)
    {
        auto* C = Cast<ALocalRubberbandCharacter>(P);
        return C ? Cast<ULocalRubberbandMovementComponent>(C->GetCharacterMovement()) : nullptr;
    }
    bool HasComponent(APawn* P, const TCHAR* Path)
    {
        UClass* Class = FindObject<UClass>(nullptr, Path);
        return P && Class && P->FindComponentByClass(Class) != nullptr;
    }
    bool IsMover(APawn* P)
    {
        return HasComponent(P, TEXT("/Script/Mover.MoverComponent"));
    }
    bool HasNP(APawn* P)
    {
        return HasComponent(P, TEXT("/Script/Mover.MoverNetworkPredictionLiaisonComponent"));
    }
    UEnhancedInputLocalPlayerSubsystem* InputSubsystem(APlayerController* PC)
    {
        return PC && PC->GetLocalPlayer() ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
    }
    bool Pressed(APlayerController* PC, const FKey& Key, bool& Previous)
    {
        const bool Down = PC->IsInputKeyDown(Key);
        const bool Rising = Down && !Previous;
        Previous = Down;
        return Rising;
    }
}

void ULocalRubberbandComparisonSubsystem::CaptureCMCContexts(APlayerController* PC)
{
    if (bContextsSaved) return;
    if (auto* Input = InputSubsystem(PC))
    {
        // UE 5.8: the internal applied-context map is protected.
        // Query loaded contexts via the public subsystem API instead.
        CMCContexts.Reset();
        for (TObjectIterator<UInputMappingContext> It; It; ++It)
        {
            const UInputMappingContext* Context = *It;
            int32 Priority = 0;
            if (Input->HasMappingContext(Context, Priority))
                CMCContexts.Add(TWeakObjectPtr<const UInputMappingContext>(Context), Priority);
        }
        bContextsSaved = CMCContexts.Num() > 0;
    }
}

void ULocalRubberbandComparisonSubsystem::RestoreCMCContexts(APlayerController* PC)
{
    if (auto* Input = InputSubsystem(PC))
        for (const auto& Pair : CMCContexts)
            if (Pair.Key.IsValid()) Input->AddMappingContext(Pair.Key.Get(), Pair.Value);
}

void ULocalRubberbandComparisonSubsystem::RestoreNetwork()
{
    if (bBurst && BurstDriver.IsValid()) BurstDriver->SetPacketSimulationSettings(OriginalSettings);
    bBurst = false;
    BurstDriver.Reset();
}

void ULocalRubberbandComparisonSubsystem::StartBurst()
{
    auto* Driver = GetWorld()->GetNetDriver();
    if (!Driver || bBurst) return;
    OriginalSettings = Driver->PacketSimulationSettings;
    FPacketSimulationSettings Fault = OriginalSettings;
    Fault.PktLoss = 100;
    Fault.PktIncomingLoss = 100;
    BurstDriver = Driver;
    Driver->SetPacketSimulationSettings(Fault);
    bBurst = true;
    BurstEnd = FPlatformTime::Seconds() + LocalRubberbandAutoPlan::FaultDuration;
    ++BurstCount;
}

bool ULocalRubberbandComparisonSubsystem::SwitchPawn(APlayerController* PC, bool bWantMover)
{
    // No RPC: the test can only find the authority world in one-process PIE.
    if (!GEngine || !PC || !PC->GetPawn() || !PC->GetPawn()->GetPlayerState()) return false;
    UWorld* Server = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* W = Context.World();
        if (!IsComparisonMap(W) || W->GetNetMode() != NM_DedicatedServer) continue;
        if (Server) { Notice = TEXT("Multiple server worlds: switch cancelled"); return false; }
        Server = W;
    }
    if (!Server) { Notice = TEXT("Use one-process Play As Client"); return false; }
    auto* GM = Server->GetAuthGameMode();
    const int32 PlayerId = PC->GetPawn()->GetPlayerState()->GetPlayerId();
    APlayerController* ServerPC = nullptr;
    for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
    {
        auto* C = It->Get();
        if (C && C->GetPawn() && C->GetPawn()->GetPlayerState() && C->GetPawn()->GetPlayerState()->GetPlayerId() == PlayerId)
        { ServerPC = C; break; }
    }
    if (!GM || !ServerPC || !ServerPC->GetPawn()) { Notice = TEXT("Server pawn not ready"); return false; }
    UClass* Class = bWantMover ? ALocalRubberbandMoverPawn::StaticClass() : GM->GetDefaultPawnClassForController(ServerPC);
    if (!Class) { Notice = TEXT("Comparison pawn class missing"); return false; }
    APawn* Old = ServerPC->GetPawn();
    AActor* Start = bAutoRun && AutoMode>1 ? AutoPlayerStart.Get() : GM->FindPlayerStart(ServerPC);
    if (!Start) { Notice = TEXT("PlayerStart missing"); return false; }
    if (CMC(PC->GetPawn())) CaptureCMCContexts(PC);
    if (bWantMover && !bContextsSaved) { Notice = TEXT("CMC input mappings not ready; try again after spawn"); return false; }
    RestoreNetwork();
    if (bAutoRun) { AutoPlayerStart=Start; AutoStartYaw=Start->GetActorRotation().Yaw; }
    // Spawn on the server at the same PlayerStart, never from a client position.
    const bool bOldCollision = Old->GetActorEnableCollision();
    Old->SetActorEnableCollision(false);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    APawn* New = Server->SpawnActor<APawn>(Class, Start->GetActorTransform(), Params);
    if (!New || !New->GetIsReplicated() || (bWantMover ? (!IsMover(New) || !HasNP(New) || !CastChecked<ALocalRubberbandMoverPawn>(New)->IsComparisonReady()) : CMC(New) == nullptr))
    {
        if (New) New->Destroy();
        Old->SetActorEnableCollision(bOldCollision);
        Notice = TEXT("Spawn failed or wrong pawn/replication; check output log");
        return false;
    }
    ServerPC->Possess(New);
    if (ServerPC->GetPawn() != New)
    {
        New->Destroy();
        Old->SetActorEnableCollision(bOldCollision);
        ServerPC->Possess(Old);
        Notice = TEXT("Possession failed; original pawn restored");
        return false;
    }
    Old->Destroy();
    // Both pawns bind the same CMC input actions. Restore contexts on the new owning pawn.
    if (auto* Input = InputSubsystem(PC)) Input->ClearAllMappings();
    bSwitching = true;
    SwitchDeadline = FPlatformTime::Seconds() + 10.0;
    Notice = TEXT("Switching pawn on server...");
    return true;
}

namespace
{
    bool HasAutoMovementKeys(APlayerController* PC)
    {
        auto* Input = PC ? Cast<UEnhancedPlayerInput>(PC->PlayerInput) : nullptr;
        if (!Input) return false;
        bool bW=false, bS=false;
        for (const auto& Mapping : Input->GetEnhancedActionMappingsView())
        {
            if (!Mapping.Action || Mapping.bShouldBeIgnored) continue;
            bW |= Mapping.Key == EKeys::W;
            bS |= Mapping.Key == EKeys::S;
        }
        return bW && bS;
    }
}

void ULocalRubberbandComparisonSubsystem::DriveAutoInput(APlayerController* PC, int32 Direction)
{
    if (AutoDirection == Direction) return;
    if (PC && PC->PlayerInput)
    {
        // Route through the real PlayerInput/EnhancedInput key processing, not AddMovementInput
        // or direct actor transforms. Keep each key down until its scripted release.
        const FInputDeviceId Device=FInputDeviceId::CreateFromInternalId(0);
        if (AutoDirection != 0)
            PC->PlayerInput->InputKey(FInputKeyParams(AutoDirection>0?EKeys::W:EKeys::S, IE_Released, 0.0, false, Device));
        if (Direction != 0)
            PC->PlayerInput->InputKey(FInputKeyParams(Direction>0?EKeys::W:EKeys::S, IE_Pressed, 1.0, false, Device));
    }
    AutoDirection=Direction;
}

bool ULocalRubberbandComparisonSubsystem::WriteAutoEvent(const TCHAR* Event, const TCHAR* Detail, double Now)
{
    if (AutoRunPath.IsEmpty()) return false;
    const FString TrialTime=bAutoRunningTrial?FString::Printf(TEXT("%.6f"),Now-AutoTrialStart):TEXT("NA");
    const FString Row=FString::Printf(TEXT("%.6f,%d,%s,%s,%s\n"),Now-AutoRunStart,AutoMode,*TrialTime,Event,Detail);
    return FFileHelper::SaveStringToFile(Row,*FPaths::Combine(AutoRunPath,TEXT("auto_events.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
}

bool ULocalRubberbandComparisonSubsystem::StartAutoRun(APlayerController* PC, double Now, bool bCleanOnly)
{
    if (!PC || !PC->GetPawn() || bSwitching || !HasAutoMovementKeys(PC) || !GetWorld()->GetNetDriver())
    { Notice=TEXT("Auto unavailable: wait for pawn and W/S mappings"); return false; }
    if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D))
    { Notice=TEXT("Release movement keys before O"); return false; }
    FlushTelemetry();
    ResetTelemetry();
    TelemetryPath.Reset(); PendingRows.Reset(); PendingEvents.Reset(); bWriteFailed=false; SegmentId=0;
    AutoRunPath=FPaths::Combine(FPaths::ProjectSavedDir(),bCleanOnly?TEXT("Experiments/LocalRubberbandCompareClean"):TEXT("Experiments/LocalRubberbandCompareAuto"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
    if (!IFileManager::Get().MakeDirectory(*AutoRunPath,true) || !FFileHelper::SaveStringToFile(TEXT("auto_time_s,trial_mode,trial_time_s,event,detail\n"),*FPaths::Combine(AutoRunPath,TEXT("auto_events.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    { Notice=TEXT("Auto cancelled: cannot create CSV"); AutoRunPath.Reset(); return false; }
    AutoRunStart=Now; AutoMode=0; bAutoRun=true; bAutoClean=bCleanOnly; bAutoRunningTrial=false;
    bAutoBeforeRun=bAuto; bAuto=false; RestoreNetwork();
    if (bAutoClean)
    {
        auto* Driver=GetWorld()->GetNetDriver();
        CleanDriver=Driver; CleanOriginal=Driver->PacketSimulationSettings;
        Driver->SetPacketSimulationSettings(FPacketSimulationSettings());
        if (GEngine) for (const auto& Context : GEngine->GetWorldContexts())
        {
            UWorld* W=Context.World();
            if (!IsComparisonMap(W) || W->GetNetMode()!=NM_DedicatedServer || !W->GetNetDriver()) continue;
            auto* SD=W->GetNetDriver();
            CleanServerDriver=SD; CleanServerOriginal=SD->PacketSimulationSettings;
            SD->SetPacketSimulationSettings(FPacketSimulationSettings());
            break; // SwitchPawn rejects multiple server worlds.
        }
    }
    AutoController=PC; PC->SetIgnoreLookInput(true); bAutoLookLocked=true;
    UE_LOG(LogTemp,Display,TEXT("[LRB Auto] %s"),*AutoRunPath);
    if (!WriteAutoEvent(TEXT("run_start"),bAutoClean?TEXT("ABC_20s_clean"):TEXT("ABC_20s_3bursts"),Now)) { EndAutoRun(false,TEXT("event_write_failed")); return false; }
    return StartAutoTrial(PC,1,Now);
}

bool ULocalRubberbandComparisonSubsystem::StartAutoTrial(APlayerController* PC, int32 Mode, double Now)
{
    DriveAutoInput(PC,0); RestoreNetwork(); FlushTelemetry(); ResetTelemetry();
    bAutoRunningTrial=false; AutoMode=Mode; AutoPreviousPawn=PC->GetPawn(); AutoTrialPawn.Reset();
    AutoReadySince=0.; AutoWaitDeadline=Now+15.; BurstCount=0; AutoSampleCount=0; AutoLastSample=0.;
    // Respawn even between 1 and 2, so no old velocity, visual offset or CMC move history is reused.
    if (bWriteFailed || !WriteAutoEvent(TEXT("trial_prepare"),TEXT("fresh_server_pawn"),Now))
    { EndAutoRun(false,TEXT("csv_write_failed")); return false; }
    if (!SwitchPawn(PC,Mode==3)) { EndAutoRun(false,TEXT("pawn_switch_failed")); return false; }
    RequestedMode=Mode;
    return true;
}

void ULocalRubberbandComparisonSubsystem::EndAutoRun(bool bComplete, const TCHAR* Reason)
{
    if (!bAutoRun) return;
    const double Now=FPlatformTime::Seconds();
    auto* PC=AutoController.Get();
    DriveAutoInput(PC,0); RestoreNetwork();
    if (CleanDriver.IsValid()) CleanDriver->SetPacketSimulationSettings(CleanOriginal);
    CleanDriver.Reset();
    if (CleanServerDriver.IsValid()) CleanServerDriver->SetPacketSimulationSettings(CleanServerOriginal);
    CleanServerDriver.Reset();
    if (bAutoLookLocked && PC) PC->SetIgnoreLookInput(false);
    bAutoLookLocked=false;
    FlushTelemetry();
    const bool bClean=bComplete && !bWriteFailed;
    const bool bEventOK=WriteAutoEvent(bClean?TEXT("run_complete"):TEXT("run_abort"),bWriteFailed?TEXT("csv_write_failed"):Reason,Now);
    const bool bSaved=bClean && bEventOK;
    Notice=FString::Printf(TEXT("AUTO %s: %s | %s"),bSaved?TEXT("COMPLETE"):TEXT("STOPPED"),bEventOK?Reason:TEXT("event_write_failed"),*AutoRunPath);
    UE_LOG(LogTemp,Display,TEXT("[LRB Auto] %s"),*Notice);
    ResetTelemetry(); TelemetryPath.Reset(); PendingRows.Reset(); PendingEvents.Reset(); SegmentId=0; bWriteFailed=false;
    bAutoRun=false; bAutoRunningTrial=false; AutoRunPath.Reset(); AutoController.Reset(); AutoPreviousPawn.Reset(); AutoTrialPawn.Reset(); AutoPlayerStart.Reset();
    bAuto=bAutoBeforeRun; NextBurst=Now+5.;
}

bool ULocalRubberbandComparisonSubsystem::TickAutoRun(APlayerController* PC, APawn* P, double Now)
{
    using namespace LocalRubberbandAutoPlan;
    if (PC!=AutoController.Get()) { EndAutoRun(false,TEXT("controller_changed")); return false; }
    if (!bAutoRunningTrial)
    {
        if (Now>=AutoWaitDeadline) { EndAutoRun(false,TEXT("pawn_or_input_timeout")); return false; }
        const bool bReady=!bSwitching && P && P!=AutoPreviousPawn.Get() && P->IsLocallyControlled() && P->GetLocalRole()==ROLE_AutonomousProxy && (AutoMode==3?(IsMover(P)&&HasNP(P)&&Cast<ALocalRubberbandMoverPawn>(P)&&Cast<ALocalRubberbandMoverPawn>(P)->IsComparisonReady()):CMC(P)!=nullptr) && HasAutoMovementKeys(PC);
        if (!bReady) { AutoReadySince=0.; return false; }
        PC->SetControlRotation(FRotator(0.,AutoStartYaw,0.));
        if (AutoReadySince==0.) AutoReadySince=Now;
        if (Now-AutoReadySince<2.) return false;
        if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D)) { EndAutoRun(false,TEXT("manual_input")); return false; }
        if (auto* Movement=CMC(P)) Movement->SetComparisonMitigation(AutoMode==2);
        AutoTrialPawn=P; AutoStartPosition=P->GetActorLocation(); AutoTrialStart=Now; AutoLastTick=Now; AutoLastSample=Now; bAutoRunningTrial=true;
        if (!WriteAutoEvent(TEXT("trial_start"),TEXT("clean_reference_first"),Now)) { EndAutoRun(false,TEXT("event_write_failed")); return false; }
    }
    if (P!=AutoTrialPawn.Get() || !HasAutoMovementKeys(PC) || bWriteFailed || Now-AutoLastTick>0.25 || Now-AutoLastSample>0.5)
    { EndAutoRun(false,TEXT("pawn_mapping_csv_or_tick_gap")); return false; }
    if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::SpaceBar))
    { EndAutoRun(false,TEXT("manual_input")); return false; }
    const double Elapsed=Now-AutoTrialStart;
    // Reject a silent/non-moving input path during the clean reference cycle.
    const FVector Forward=FRotator(0.,AutoStartYaw,0.).Vector();
    const double PreviousElapsed=AutoLastTick-AutoTrialStart;
    if (PreviousElapsed<1.5 && Elapsed>=1.5 && FVector::DotProduct(P->GetActorLocation()-AutoStartPosition,Forward)<30.)
    { EndAutoRun(false,TEXT("no_forward_motion_check_W_mapping_or_wall")); return false; }
    if (PreviousElapsed<2. && Elapsed>=2.) AutoReversePosition=P->GetActorLocation();
    if (PreviousElapsed<3.5 && Elapsed>=3.5 && FVector::DotProduct(P->GetActorLocation()-AutoReversePosition,Forward)>-30.)
    { EndAutoRun(false,TEXT("no_reverse_motion_check_S_mapping_or_wall")); return false; }
    AutoLastTick=Now;
    if (Elapsed>=TrialSeconds)
    {
        DriveAutoInput(PC,0); RestoreNetwork(); FlushTelemetry();
        if (BurstCount!=(bAutoClean?0:FaultCount) || AutoSampleCount<2 || bWriteFailed || !WriteAutoEvent(TEXT("trial_complete"),*FString::Printf(TEXT("samples=%d"),AutoSampleCount),Now))
        { EndAutoRun(false,TEXT("trial_incomplete")); return false; }
        if (AutoMode==3) EndAutoRun(true,TEXT("all_three_trials"));
        else StartAutoTrial(PC,AutoMode+1,Now);
        return false;
    }
    const int32 Direction=InputAt(Elapsed);
    if (Direction!=AutoDirection)
    {
        DriveAutoInput(PC,Direction);
        if (!WriteAutoEvent(TEXT("input"),Direction>0?TEXT("W"):Direction<0?TEXT("S"):TEXT("release"),Now)) { EndAutoRun(false,TEXT("event_write_failed")); return false; }
    }
    if (!bAutoClean && BurstCount<FaultCount && Elapsed>=FaultTime(BurstCount))
    {
        if (bBurst || Elapsed-FaultTime(BurstCount)>0.25) { EndAutoRun(false,TEXT("fault_schedule_missed")); return false; }
        StartBurst();
        if (!bBurst || !WriteAutoEvent(TEXT("burst_start"),TEXT("both_100pct_1.2s"),Now)) { EndAutoRun(false,TEXT("burst_or_event_failed")); return false; }
    }
    return true;
}

#endif

void ULocalRubberbandComparisonSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    UWorld* W = GetWorld();
    if (!IsComparisonMap(W) || W->GetNetMode() != NM_Client) return;
    const double Now = FPlatformTime::Seconds();
    if (bBurst && Now >= BurstEnd)
    {
        RestoreNetwork(); NextBurst = Now + 5.0;
        if (bAutoRun && !WriteAutoEvent(TEXT("burst_end"),TEXT("settings_restored"),Now)) EndAutoRun(false,TEXT("event_write_failed"));
    }
    APlayerController* PC = W->GetFirstPlayerController();
    if (!PC || !PC->IsLocalController()) { if (bAutoRun) EndAutoRun(false,TEXT("controller_lost")); return; }
    const bool Key1 = Pressed(PC, EKeys::One, bPrev1);
    const bool Key2 = Pressed(PC, EKeys::Two, bPrev2);
    const bool Key3 = Pressed(PC, EKeys::Three, bPrev3);
    const bool KeyR = Pressed(PC, EKeys::R, bPrevR);
    if (Pressed(PC, EKeys::V, bPrevV)) bShowMarkers = !bShowMarkers;
    APawn* P = PC->GetPawn();
    const bool KeyO=Pressed(PC,EKeys::O,bPrevO);
    const bool KeyN=Pressed(PC,EKeys::N,bPrevN);
    if (KeyO || KeyN)
    {
        if (bAutoRun) EndAutoRun(false,TEXT("user_cancel"));
        else StartAutoRun(PC,Now,KeyN);
        return;
    }
    if (KeyR && !bAutoRun) { bAuto = !bAuto; RestoreNetwork(); NextBurst = Now + 5.0; }
    if (bSwitching && Now >= SwitchDeadline)
    {
        if (bAutoRun) EndAutoRun(false,TEXT("switch_timeout"));
        bSwitching = false;
        if (CMC(P)) { RestoreCMCContexts(PC); RequestedMode = 1; }
        else if (IsMover(P)) RequestedMode = 3;
        Notice = TEXT("Switch timed out: check replication / restart PIE");
    }
    if (!P || !P->IsLocallyControlled() || P->GetLocalRole() != ROLE_AutonomousProxy)
    {
        if (bAutoRun && (bAutoRunningTrial || Now>=AutoWaitDeadline)) EndAutoRun(false,TEXT("pawn_lost_or_timeout"));
        RestoreNetwork();
        ResetTelemetry();
        if (GEngine) GEngine->AddOnScreenDebugMessage(912341, .25f, FColor::Yellow, TEXT("LRB Compare: waiting for autonomous pawn"));
        return;
    }
    auto* Movement = CMC(P);
    const bool bMover = IsMover(P);
    if (ObservedPawn.Get() != P)
    {
        ObservedPawn = P;
        RestoreNetwork();
        NextBurst = Now + 5.0;
        BurstCount = 0;
        if (Movement || bMover) { if (bContextsSaved) RestoreCMCContexts(PC); else if (Movement) CaptureCMCContexts(PC); }
        if ((RequestedMode == 3 && bMover) || (RequestedMode != 3 && Movement)) { bSwitching = false; Notice.Reset(); }
    }
    if (Movement && !bContextsSaved) CaptureCMCContexts(PC);
    if (!bAutoRun && !bSwitching && (Key1 || Key2 || Key3))
    {
        const int32 Target = Key3 ? 3 : (Key2 ? 2 : 1);
        if ((Target == 3 && bMover) || (Target != 3 && Movement))
        {
            RequestedMode = Target;
            RestoreNetwork(); NextBurst = Now + 5.0; BurstCount = 0; Notice.Reset();
        }
        else if (SwitchPawn(PC, Target == 3)) { ResetTelemetry(); RequestedMode = Target; return; }
    }
    if (Movement && !bSwitching) Movement->SetComparisonMitigation(RequestedMode == 2);
    if (bAutoRun && !TickAutoRun(PC,P,Now))
    {
        if (GEngine) GEngine->AddOnScreenDebugMessage(912341,.25f,FColor::Yellow,bAutoRun?FString::Printf(TEXT("AUTO %d/3: waiting for fresh pawn / mappings | O cancel"),AutoMode):Notice);
        return;
    }
    const bool bValid = !bSwitching && (Movement != nullptr || (bMover && HasNP(P) && Cast<ALocalRubberbandMoverPawn>(P) && Cast<ALocalRubberbandMoverPawn>(P)->IsComparisonReady()));
    const bool bMovingInput = PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::D);
    bTelemetryActive = bValid;
    if (!bValid) ResetTelemetry();
    if (!bAutoRun && bAuto && !bBurst && bValid && bMovingInput && Now >= NextBurst) StartBurst();
    if (!GEngine) return;
    const TCHAR* Mode = bSwitching ? TEXT("SWITCHING") : bMover ? (HasNP(P) ? TEXT("3 MOVER / NETWORK PREDICTION") : TEXT("3 MOVER / BACKEND NOT VERIFIED")) : Movement ? (RequestedMode == 2 ? TEXT("2 CMC MITIGATION") : TEXT("1 CMC BASELINE")) : TEXT("UNKNOWN PAWN");
    FString Status = FString::Printf(TEXT("%s | 1 Baseline  2 Mitigation  3 Mover  R Auto %s\n%s | Bursts: %d"), Mode, bAuto ? TEXT("ON") : TEXT("OFF"), bBurst ? TEXT("NETWORK LOSS 100% BOTH") : TEXT("NETWORK RESTORED TO PIE SETTINGS"), BurstCount);
    if (Movement) Status += FString::Printf(TEXT(" | CMC callbacks (pawn total): %d | Last shift: %.0f cm | Offset: %.0f cm"), Movement->GetDemoCorrectionCount(), Movement->GetDemoLastShift(), Movement->GetDemoVisualOffset());
    if (!TelemetryStatus.IsEmpty()) Status += TEXT("\n") + TelemetryStatus;
    Status += TEXT("\nV: markers | O: loss ABC | N: clean ABC | press again to cancel");
    if (bAutoRun) Status += FString::Printf(TEXT("\nAUTO %d/3 | %.1f/20s | input %s | O cancel"),AutoMode,Now-AutoTrialStart,AutoDirection>0?TEXT("W"):AutoDirection<0?TEXT("S"):TEXT("REST"));
    if (bAutoRun && bAutoClean) Status += TEXT("\nCLEAN RUN: no injected packet loss");
    if (bMover && !bValid && !bSwitching) Status += TEXT("\nMover parity setup not ready: inspect [LRB Parity] Output Log");
    if (!Notice.IsEmpty()) Status += TEXT("\n") + Notice;
    if (bMover)
        if (auto* Input = Cast<UEnhancedPlayerInput>(PC->PlayerInput); Input && Input->GetEnhancedActionMappingsView().Num() == 0) Status += TEXT("\nNo active input action mappings: see comparison guide");
    GEngine->AddOnScreenDebugMessage(912341, .25f, bBurst ? FColor::Red : bMover ? FColor::Cyan : RequestedMode == 2 ? FColor::Green : FColor::Yellow, Status);
#endif
}

void ULocalRubberbandComparisonSubsystem::Deinitialize()
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (bAutoRun) EndAutoRun(false,TEXT("pie_ended"));
    RestoreNetwork();
    FWorldDelegates::OnWorldPostActorTick.Remove(PostTickHandle);
    UnbindTelemetry();
    FlushTelemetry();
#endif
    Super::Deinitialize();
}

void ULocalRubberbandComparisonSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (GetWorld() && GetWorld()->WorldType == EWorldType::PIE)
        PostTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &ULocalRubberbandComparisonSubsystem::OnPostActorTick);
#endif
}

void ULocalRubberbandComparisonSubsystem::ObserveMoverRollback(const FMoverTimeStep& NewTimeStep, const FMoverTimeStep& InvalidatedTimeStep)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (!bTelemetryActive || !TelemetryMover.IsValid()) return;
    ++RollbackCount;
    LastRollbackTo = NewTimeStep.ServerFrame;
    LastRollbackFrom = InvalidatedTimeStep.ServerFrame;
    if (!bWriteFailed) PendingEvents += FString::Printf(TEXT("%.6f,%d,%d,%d,%d\n"), FPlatformTime::Seconds()-TelemetryStart, SegmentId, RollbackCount, LastRollbackTo, LastRollbackFrom);
#endif
}

#if WITH_EDITOR && DO_ENABLE_NET_TEST
namespace
{
    // Mover is MinimalAPI. Query the documented public Blueprint functions
    // through reflection, without depending on their native export symbols.
    template<class PropertyType, class ValueType>
    bool ReadMoverReturn(UObject* Object, const TCHAR* Name, ValueType& Out)
    {
        UFunction* Fn = Object ? Object->FindFunction(FName(Name)) : nullptr;
        if (!Fn || Fn->NumParms != 1 || !Fn->HasAnyFunctionFlags(FUNC_BlueprintCallable | FUNC_BlueprintPure)) return false;
        auto* Return = CastField<PropertyType>(Fn->GetReturnProperty());
        if (!Return) return false;
        FStructOnScope Params(Fn);
        Object->ProcessEvent(Fn, Params.GetStructMemory());
        if constexpr (std::is_same_v<PropertyType, FObjectPropertyBase>)
            Out = Cast<USceneComponent>(Return->GetObjectPropertyValue_InContainer(Params.GetStructMemory()));
        else
        {
            if (Return->Struct != TBaseStructure<ValueType>::Get()) return false;
            Out = *Return->template ContainerPtrToValuePtr<ValueType>(Params.GetStructMemory());
        }
        return true;
    }

    APawn* FindComparisonServerPawn(APawn* Client)
    {
        if (!GEngine || !Client || !Client->GetPlayerState()) return nullptr;
        UWorld* Server = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* W = Context.World();
            if (!ULocalRubberbandComparisonSubsystem::IsComparisonMap(W) || W->GetNetMode()!=NM_DedicatedServer) continue;
            if (Server) return nullptr;
            Server = W;
        }
        if (!Server) return nullptr;
        const int32 Id = Client->GetPlayerState()->GetPlayerId();
        for (auto It=Server->GetPlayerControllerIterator(); It; ++It)
        {
            auto* PC=It->Get();
            APawn* P=PC ? PC->GetPawn() : nullptr;
            if (P && P->HasAuthority() && P->GetClass()==Client->GetClass() && P->GetPlayerState() && P->GetPlayerState()->GetPlayerId()==Id) return P;
        }
        return nullptr;
    }
    FString Number(double Value) { return FString::Printf(TEXT("%.3f"),Value); }
    FString VectorCSV(const FVector& P) { return Number(P.X)+TEXT(",")+Number(P.Y)+TEXT(",")+Number(P.Z); }
}

void ULocalRubberbandComparisonSubsystem::UnbindTelemetry()
{
    if (auto* M = TelemetryMover.Get()) M->OnPostSimulationRollback.RemoveDynamic(this, &ULocalRubberbandComparisonSubsystem::ObserveMoverRollback);
    TelemetryMover.Reset();
}

void ULocalRubberbandComparisonSubsystem::ResetTelemetry()
{
    UnbindTelemetry();
    bTelemetryActive=false;
    bHasLastSample=false;
    TelemetryPawn.Reset();
    TelemetryMode=0;
    TelemetryStatus.Reset();
}

void ULocalRubberbandComparisonSubsystem::FlushTelemetry()
{
    if (TelemetryPath.IsEmpty() || bWriteFailed) return;
    const auto Append = [this](FString& Rows, const TCHAR* Filename)
    {
        if (Rows.IsEmpty()) return true;
        const bool Ok = FFileHelper::SaveStringToFile(Rows, *FPaths::Combine(TelemetryPath,Filename), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
        Rows.Reset();
        return Ok;
    };
    const bool SamplesOK=Append(PendingRows,TEXT("samples.csv"));
    const bool EventsOK=Append(PendingEvents,TEXT("mover_rollbacks.csv"));
    bWriteFailed=!(SamplesOK && EventsOK);
    LastFlushTime=FPlatformTime::Seconds();
}

void ULocalRubberbandComparisonSubsystem::OnPostActorTick(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
    if (World!=GetWorld() || !IsComparisonMap(World) || World->GetNetMode()!=NM_Client || !bTelemetryActive || bSwitching || (bAutoRun && !bAutoRunningTrial)) return;
    APlayerController* PC=World->GetFirstPlayerController();
    APawn* P=PC ? PC->GetPawn() : nullptr;
    if (!P || !P->IsLocallyControlled() || P->GetLocalRole()!=ROLE_AutonomousProxy) return;
    const int32 Mode=CMC(P) ? (RequestedMode==2 ? 2 : 1) : (IsMover(P) && HasNP(P) ? 3 : 0);
    if (!Mode) return;
    SampleTelemetry(P,PC,Mode,FPlatformTime::Seconds(),TelemetryStatus);
}

void ULocalRubberbandComparisonSubsystem::SampleTelemetry(APawn* P, APlayerController* PC, int32 Mode, double Now, FString& Status)
{
    auto* C=Cast<ALocalRubberbandCharacter>(P);
    auto* Movement=CMC(P);
    auto* M=Mode==3 ? P->FindComponentByClass<UMoverComponent>() : nullptr;
    if (TelemetryPawn.Get()!=P || TelemetryMode!=Mode || TelemetryMover.Get()!=M)
    {
        UnbindTelemetry();
        TelemetryPawn=P; TelemetryMode=Mode; ++SegmentId;
        RollbackCount=0; LastRollbackTo=LastRollbackFrom=-1;
        CMCCounterBase=Movement ? Movement->GetDemoCorrectionCount() : 0;
        bHasLastSample=false;
        TelemetryMover=M;
        if (M) M->OnPostSimulationRollback.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveMoverRollback);
    }
    if (TelemetryPath.IsEmpty())
    {
        TelemetryStart=bAutoRun?AutoRunStart:Now;
        LastFlushTime=Now;
        TelemetryPath=bAutoRun?AutoRunPath:FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Experiments/LocalRubberbandCompare"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
        bWriteFailed=!IFileManager::Get().MakeDirectory(*TelemetryPath,true);
        const auto WriteHeader=[this](const TCHAR* Name,const TCHAR* Header)
        {
            return FFileHelper::SaveStringToFile(Header,*FPaths::Combine(TelemetryPath,Name),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        };
        if (!bWriteFailed)
        {
            const bool A=WriteHeader(TEXT("samples.csv"),TEXT("time_s,segment,mode,burst_active,burst_count,dt_s,root_x,root_y,root_z,visual_x,visual_y,visual_z,camera_x,camera_y,camera_z,server_x,server_y,server_z,reported_speed_xy,root_sample_speed_xy,visual_sample_speed_xy,camera_sample_speed_xy,visual_offset_cm,server_now_gap_cm,cmc_callbacks,cmc_last_replay_shift_cm,mover_rollbacks,auto_trial_s,auto_input,auto_start_yaw,root_yaw,camera_yaw,camera_pitch\n"));
            const bool B=WriteHeader(TEXT("mover_rollbacks.csv"),TEXT("time_s,segment,rollback_count,to_server_frame,from_server_frame\n"));
            bWriteFailed=!(A&&B);
            UE_LOG(LogTemp, Display, TEXT("[LRB Compare] Telemetry: %s"), *TelemetryPath);
        }
    }
    USceneComponent* Root=P->GetRootComponent();
    USceneComponent* Visual=C ? C->GetMesh() : nullptr;
    FTransform Base=FTransform::Identity;
    bool bBaseKnown=false;
    FVector Velocity=Movement ? Movement->Velocity : FVector::ZeroVector;
    bool bVelocityKnown=Movement!=nullptr;
    if (C) { Base.SetTranslation(C->GetBaseTranslationOffset()); bBaseKnown=true; }
    if (M)
    {
        Root=nullptr;
        ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetUpdatedComponent"),Root);
        ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetPrimaryVisualComponent"),Visual);
        bBaseKnown=ReadMoverReturn<FStructProperty>(M,TEXT("GetBaseVisualComponentTransform"),Base);
        bVelocityKnown=ReadMoverReturn<FStructProperty>(M,TEXT("GetVelocity"),Velocity);
    }
    if (!Root) { bHasLastSample=false; Status=TEXT("Telemetry: movement root unavailable"); if (Now-LastFlushTime>=1.0) FlushTelemetry(); return; }
    if (bAutoRun && bAutoRunningTrial) { ++AutoSampleCount; AutoLastSample=Now; }
    const FVector RootPos=Root->GetComponentLocation();
    const FVector VisualPos=Visual ? Visual->GetComponentLocation() : FVector::ZeroVector;
    const bool bCamera=PC->PlayerCameraManager!=nullptr;
    const FVector CameraPos=bCamera ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const bool bGap=Visual && bBaseKnown;
    const FVector VisualOffset=bGap ? VisualPos-Root->GetComponentTransform().TransformPosition(Base.GetTranslation()) : FVector::ZeroVector;
    APawn* Server=FindComparisonServerPawn(P);
    USceneComponent* ServerRoot=Server ? Server->GetRootComponent() : nullptr;
    if (Mode==3 && Server)
    {
        ServerRoot=nullptr;
        ReadMoverReturn<FObjectPropertyBase>(Server->FindComponentByClass<UMoverComponent>(),TEXT("GetUpdatedComponent"),ServerRoot);
    }
    const FVector ServerPos=ServerRoot ? ServerRoot->GetComponentLocation() : FVector::ZeroVector;
    const double Dt=Now-LastSampleTime;
    const bool bSpeed=bHasLastSample && LastRoot.Get()==Root && LastVisual.Get()==Visual && Dt>0.0001 && Dt<0.25;
    const auto Speed=[Dt](const FVector& A,const FVector& B){ return (A-B).Size2D()/Dt; };
    const FString RootSpeed=bSpeed ? Number(Speed(RootPos,LastRootPosition)) : TEXT("NA");
    const FString VisualSpeed=bSpeed && Visual ? Number(Speed(VisualPos,LastVisualPosition)) : TEXT("NA");
    const FString CameraSpeed=bSpeed && bCamera && bLastCamera ? Number(Speed(CameraPos,LastCameraPosition)) : TEXT("NA");
    const FString Reported=bVelocityKnown ? Number(Velocity.Size2D()) : TEXT("NA");
    const FString Gap=bGap ? Number(VisualOffset.Size()) : TEXT("NA");
    const FString ServerGap=ServerRoot ? Number(FVector::Dist(RootPos,ServerPos)) : TEXT("NA");
    const FString Corrections=Movement ? FString::FromInt(Movement->GetDemoCorrectionCount()-CMCCounterBase) : TEXT("NA");
    const FString Rollbacks=M ? FString::FromInt(RollbackCount) : TEXT("NA");
    Status=FString::Printf(TEXT("XY cm/s: reported %s | root %s | visual %s | camera %s\nVisual offset %s cm | Server-now gap %s cm (NOT prediction error)\nCMC callbacks %s | Mover rollbacks %s"),*Reported,*RootSpeed,*VisualSpeed,*CameraSpeed,*Gap,*ServerGap,*Corrections,*Rollbacks);
    if (M && RollbackCount>0) Status+=FString::Printf(TEXT(" | frame %d -> %d"),LastRollbackFrom,LastRollbackTo);
    if (bShowMarkers)
    {
        UWorld* W=GetWorld();
        DrawDebugSphere(W,RootPos,22.f,12,FColor::Yellow,false,-1.f,0,2.f);
        if (ServerRoot) { DrawDebugSphere(W,ServerPos,28.f,12,FColor::Green,false,-1.f,0,2.f); DrawDebugLine(W,RootPos,ServerPos,FColor::Green,false,-1.f,0,1.f); }
        if (bGap) { DrawDebugSphere(W,RootPos+VisualOffset,16.f,12,FColor::Cyan,false,-1.f,0,2.f); DrawDebugLine(W,RootPos,RootPos+VisualOffset,FColor::Cyan,false,-1.f,0,1.f); }
        Status+=TEXT("\nMarkers: green server-now | yellow root | cyan visual anchor");
    }
    if (!bWriteFailed)
    {
        PendingRows+=FString::Printf(TEXT("%.6f,%d,%d,%d,%d,%s,"),Now-TelemetryStart,SegmentId,Mode,bBurst?1:0,BurstCount,bSpeed?*FString::Printf(TEXT("%.6f"),Dt):TEXT("NA"));
        PendingRows+=VectorCSV(RootPos)+TEXT(",")+(Visual?VectorCSV(VisualPos):TEXT("NA,NA,NA"))+TEXT(",")+(bCamera?VectorCSV(CameraPos):TEXT("NA,NA,NA"))+TEXT(",")+(ServerRoot?VectorCSV(ServerPos):TEXT("NA,NA,NA"))+TEXT(",")+Reported+TEXT(",")+RootSpeed+TEXT(",")+VisualSpeed+TEXT(",")+CameraSpeed+TEXT(",")+Gap+TEXT(",")+ServerGap+TEXT(",")+Corrections+TEXT(",")+(Movement && Movement->GetDemoCorrectionCount()>CMCCounterBase?Number(Movement->GetDemoLastShift()):TEXT("NA"))+TEXT(",")+Rollbacks+TEXT(",")+(bAutoRun?FString::Printf(TEXT("%.6f,%s"),Now-AutoTrialStart,AutoDirection>0?TEXT("W"):AutoDirection<0?TEXT("S"):TEXT("REST")):TEXT("NA,NA"))+TEXT(",")+(bAutoRun?Number(AutoStartYaw):TEXT("NA"))+TEXT(",")+Number(Root->GetComponentRotation().Yaw)+TEXT(",")+(bCamera?Number(PC->PlayerCameraManager->GetCameraRotation().Yaw)+TEXT(",")+Number(PC->PlayerCameraManager->GetCameraRotation().Pitch):TEXT("NA,NA"))+TEXT("\n");
        if (Now-LastFlushTime>=1.0) FlushTelemetry();
    }
    if (bWriteFailed) Status+=TEXT("\nCSV write failed (check Saved directory)");
    LastRoot=Root; LastVisual=Visual; LastRootPosition=RootPos; LastVisualPosition=VisualPos; LastCameraPosition=CameraPos; bLastCamera=bCamera; LastSampleTime=Now; bHasLastSample=true;
}
#endif
