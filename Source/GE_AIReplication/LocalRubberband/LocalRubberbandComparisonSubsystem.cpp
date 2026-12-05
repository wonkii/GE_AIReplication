#include "LocalRubberbandComparisonSubsystem.h"
#include "LocalRubberbandAutoPlan.h"
#include "LocalRubberbandResearchPlan.h"
#include "LocalRubberbandMatrixPlan.h"
#include "MoverDataModelTypes.h"
#include "NetworkPredictionWorldManager.h"
#include "Backends/MoverNetworkPredictionLiaison.h"
#include "Misc/CoreDelegates.h"
#include "HAL/IConsoleManager.h"
#include "EngineGlobals.h"
#include "LocalRubberbandMoverPawn.h"
#include "Mitigation/RollbackAdaptiveSmoothingComponent.h"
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
#if WITH_EDITOR && DO_ENABLE_NET_TEST
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "FileHelpers.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "NetworkPredictionSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "Containers/Ticker.h"
#endif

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
    // Explicit editor-only opt-in; ordinary PIE and manual G/L remain unchanged.
    APawn* FindComparisonServerPawn(APawn* ClientPawn);
    bool bSuiteArmed=false, bSuiteClaimed=false;
    double SuiteArmedAt=0.;
    FDelegateHandle SuiteEndPIE;
    FTSTicker::FDelegateHandle SuiteWatchdog;
    TStrongObjectPtr<ULevelEditorPlaySettings> SuitePlaySettings;
    TOptional<FNetworkPredictionSettings> SuiteOldNP;
    struct FSuiteCVar { const TCHAR* Name; float Desired; float Old=0; EConsoleVariableFlags Priority=ECVF_SetByConstructor; bool Present=false; };
    FSuiteCVar SuiteCVars[]={{TEXT("t.MaxFPS"),120.f},{TEXT("np.DisableSmoothing"),0.f},
        {TEXT("ravs.Threshold"),12.f},{TEXT("ravs.MaxOffset"),180.f},{TEXT("ravs.MaxGap"),220.f},
        {TEXT("ravs.TimeScale"),1.f},{TEXT("ravs.Deadline"),.65f},{TEXT("ravs.Accel"),12000.f}};
    bool bSuiteCVarsApplied=false;
    void RestoreSuiteGlobals()
    {
        if (bSuiteCVarsApplied) for (const auto& Entry:SuiteCVars)
            if (Entry.Present) if (auto* Var=IConsoleManager::Get().FindConsoleVariable(Entry.Name)) Var->Set(Entry.Old,Entry.Priority);
        bSuiteCVarsApplied=false;
        if (SuiteOldNP.IsSet()) { GetMutableDefault<UNetworkPredictionSettingsObject>()->Settings=SuiteOldNP.GetValue(); SuiteOldNP.Reset(); }
        bSuiteArmed=bSuiteClaimed=false;
        SuitePlaySettings.Reset();
    }
    bool ApplySuiteCVars()
    {
        for (auto& Entry:SuiteCVars)
        {
            auto* Var=IConsoleManager::Get().FindConsoleVariable(Entry.Name);
            Entry.Present=Var!=nullptr;
            if (!Var)
            {
                // Original UE5.8 baseline logs report disable_cvar=-1 (not registered).
                if (FCString::Strcmp(Entry.Name,TEXT("np.DisableSmoothing"))==0)
                { UE_LOG(LogTemp,Display,TEXT("[RAVS Suite] optional np.DisableSmoothing absent; checking actual NP settings and visual mode instead.")); continue; }
                UE_LOG(LogTemp,Error,TEXT("[RAVS Suite] missing CVar %s"),Entry.Name); return false;
            }
            Entry.Old=Var->GetFloat(); Entry.Priority=static_cast<EConsoleVariableFlags>(Var->GetFlags() & ECVF_SetByMask);
        }
        bSuiteCVarsApplied=true;
        for (const auto& Entry:SuiteCVars) if (Entry.Present) IConsoleManager::Get().FindConsoleVariable(Entry.Name)->Set(Entry.Desired,Entry.Priority);
        for (const auto& Entry:SuiteCVars) if (Entry.Present && !FMath::IsNearlyEqual(IConsoleManager::Get().FindConsoleVariable(Entry.Name)->GetFloat(),Entry.Desired,.001f)) return false;
        return true;
    }
    void StartRavsSuite()
    {
        if (!GEditor || bSuiteArmed || GEditor->PlayWorld || GEditor->GetPlaySessionRequest().IsSet())
        { UE_LOG(LogTemp,Warning,TEXT("[RAVS Suite] Stop existing PIE/request first.")); return; }
        const FString Map=TEXT("/Game/SCB/LocalRubberband/Lv_LocalRubberbandCompare");
        UWorld* Current=GEditor->GetEditorWorldContext().World();
        if (!Current || Current->GetOutermost()->GetName()!=Map)
        {
            if (!UEditorLoadingAndSavingUtils::SaveDirtyPackagesWithDialog(true,false)) return;
            if (!UEditorLoadingAndSavingUtils::LoadMap(Map)) { UE_LOG(LogTemp,Error,TEXT("[RAVS Suite] Map load failed.")); return; }
        }
        Current=GEditor->GetEditorWorldContext().World();
        if (!Current || Current->GetOutermost()->GetName()!=Map || Current->GetOutermost()->IsDirty())
        { UE_LOG(LogTemp,Warning,TEXT("[RAVS Suite] Save the comparison map before running.")); return; }
        auto* NP=GetMutableDefault<UNetworkPredictionSettingsObject>();
        SuiteOldNP=NP->Settings;
        NP->Settings.PreferredTickingPolicy=ENetworkPredictionTickingPolicy::Fixed;
        NP->Settings.FixedTickFrameRate=60; NP->Settings.bEnableFixedTickSmoothing=true;
        NP->Settings.FixedTickInputSendCount=6; NP->Settings.MaximumRemoteInputFaultLimit=6;
        if (!ApplySuiteCVars()) { RestoreSuiteGlobals(); return; }
        SuitePlaySettings.Reset(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(),GetTransientPackage()));
        auto* Settings=SuitePlaySettings.Get();
        Settings->SetPlayNetMode(PIE_Client); Settings->SetPlayNumberOfClients(1); Settings->SetRunUnderOneProcess(true);
        // PIE_Client itself creates a dedicated server. No additional standalone server.
        Settings->bLaunchSeparateServer=false; Settings->NetworkEmulationSettings.bIsNetworkEmulationEnabled=false;
        Settings->ClientFixedFPS.Reset(); Settings->ServerFixedFPS=0; Settings->GameGetsMouseControl=false;
        bSuiteArmed=true; bSuiteClaimed=false; SuiteArmedAt=FPlatformTime::Seconds();
        if (SuiteEndPIE.IsValid()) FEditorDelegates::EndPIE.Remove(SuiteEndPIE);
        SuiteEndPIE=FEditorDelegates::EndPIE.AddLambda([](bool){ RestoreSuiteGlobals(); });
        if (SuiteWatchdog.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(SuiteWatchdog);
        SuiteWatchdog=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float){
            if (!bSuiteArmed || bSuiteClaimed) return false;
            if (FPlatformTime::Seconds()-SuiteArmedAt<90.) return true;
            UE_LOG(LogTemp,Error,TEXT("[RAVS Suite] Client PIE startup timeout."));
            if (GEditor && GEditor->PlayWorld) GEditor->RequestEndPlayMap();
            else RestoreSuiteGlobals();
            return false;
        }),1.f);
        FRequestPlaySessionParams Params;
        Params.WorldType=EPlaySessionWorldType::PlayInEditor; Params.SessionDestination=EPlaySessionDestinationType::InProcess;
        Params.EditorPlaySettings=Settings;
        GEditor->RequestPlaySession(Params);
        UE_LOG(LogTemp,Display,TEXT("[RAVS Suite] Requested PIE: baseline 18 then matrix 560."));
    }
    FAutoConsoleCommand SuiteStartCommand(TEXT("Ravs.RunSuite"),TEXT("Open comparison map and run guarded baseline + RAVS matrix in PIE."),FConsoleCommandDelegate::CreateStatic(&StartRavsSuite));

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
    AActor* Start = bAutoRun && AutoPlayerStart.IsValid() ? AutoPlayerStart.Get() : GM->FindPlayerStart(ServerPC);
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
    const FString Row=FString::Printf(TEXT("%.6f,%d,%s,%s,%s,%d,%s\n"),Now-AutoRunStart,AutoMode,*TrialTime,Event,Detail,bResearch?ResearchTrial+1:0,bResearch?*ResearchCondition():TEXT("NA"));
    return FFileHelper::SaveStringToFile(Row,*FPaths::Combine(AutoRunPath,TEXT("auto_events.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
}

bool ULocalRubberbandComparisonSubsystem::SuiteSettingsValid() const
{
    for (const auto& Entry:SuiteCVars)
    {
        auto* Var=IConsoleManager::Get().FindConsoleVariable(Entry.Name);
        if (!Var && !Entry.Present && FCString::Strcmp(Entry.Name,TEXT("np.DisableSmoothing"))==0) continue;
        if (!Var || !FMath::IsNearlyEqual(Var->GetFloat(),Entry.Desired,.001f)) return false;
    }
    if (!GEngine) return false;
    int32 Clients=0, Servers=0;
    for (const auto& Context:GEngine->GetWorldContexts())
    {
        UWorld* W=Context.World(); if (!IsComparisonMap(W)) continue;
        if (W->GetNetMode()==NM_Client) ++Clients;
        else if (W->GetNetMode()==NM_DedicatedServer) ++Servers;
        else return false;
        auto* Manager=W->GetSubsystem<UNetworkPredictionWorldManager>();
        if (!Manager || !W->GetNetDriver()) return false;
        const auto& N=Manager->GetSettings();
        if (N.PreferredTickingPolicy!=ENetworkPredictionTickingPolicy::Fixed || N.FixedTickFrameRate!=60 || !N.bEnableFixedTickSmoothing || N.FixedTickInputSendCount!=6 || N.MaximumRemoteInputFaultLimit!=6) return false;
    }
    return Clients==1 && Servers==1;
}

void ULocalRubberbandComparisonSubsystem::FinishSuite(bool bSuccess,const TCHAR* Reason)
{
    if (SuiteStage==0 || SuiteStage==5) return;
    SuiteStage=5; bAuto=false; bTelemetryActive=false;
    Notice=FString::Printf(TEXT("RAVS SUITE %s: %s | %s"),bSuccess?TEXT("COMPLETE"):TEXT("STOPPED"),Reason,*SuitePath);
    UE_LOG(LogTemp,Display,TEXT("[RAVS Suite] %s"),*Notice);
    if (!SuitePath.IsEmpty())
    {
        const FString Text=FString::Printf(TEXT("status=%s\nreason=%s\n"),bSuccess?TEXT("complete"):TEXT("stopped"),Reason);
        if (!FFileHelper::SaveStringToFile(Text,*FPaths::Combine(SuitePath,TEXT("status.txt")))) UE_LOG(LogTemp,Error,TEXT("[RAVS Suite] status write failed"));
    }
    // Deferred end request; do not request a second end during world teardown.
    if (GEditor && FCString::Strcmp(Reason,TEXT("pie_ended"))!=0) GEditor->RequestEndPlayMap();
}

bool ULocalRubberbandComparisonSubsystem::TickSuite(APlayerController* PC,APawn* Pawn,double Now)
{
    if (SuiteStage==0 && bSuiteArmed && !bSuiteClaimed)
    {
        bSuiteClaimed=true; SuiteStage=1; SuiteWaitStart=Now; bAuto=false; RestoreNetwork();
        SuitePath=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Experiments/LocalRubberbandRavsSuite"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
        if (!IFileManager::Get().MakeDirectory(*SuitePath,true) || !FFileHelper::SaveStringToFile(TEXT("status=running\n"),*FPaths::Combine(SuitePath,TEXT("status.txt"))) || !FFileHelper::SaveStringToFile(TEXT("stage,trial,condition,camera_peak_cm,mean_dt_ms,valid_samples,window_samples,rollbacks\n"),*FPaths::Combine(SuitePath,TEXT("trial_metrics.csv"))))
        { FinishSuite(false,TEXT("suite_csv_create_failed")); return true; }
        FString SettingsText=TEXT("PIE=client_1_dedicated_same_process\nNP=Fixed_60Hz_smoothing_on_send6_fault6\nCamera=Visual\n");
        for (const auto& Entry:SuiteCVars) SettingsText+=Entry.Present?FString::Printf(TEXT("%s=%.6f\n"),Entry.Name,Entry.Desired):FString::Printf(TEXT("%s=not_registered\n"),Entry.Name);
        if (!FFileHelper::SaveStringToFile(SettingsText,*FPaths::Combine(SuitePath,TEXT("settings.txt")))) { FinishSuite(false,TEXT("settings_write_failed")); return true; }
    }
    if (SuiteStage==0) return false;
    if (SuiteStage==5) { if (GEngine) GEngine->AddOnScreenDebugMessage(912342,.25f,FColor::Cyan,Notice); return true; }
    if (SuiteStage==2 || SuiteStage==4) return false; // existing runner owns the frame
    if (GEngine) GEngine->AddOnScreenDebugMessage(912342,.25f,FColor::Yellow,SuiteStage==3?TEXT("RAVS Suite: baseline passed; preparing matrix"):TEXT("RAVS Suite: waiting for client / settings / pawn"));
    if (Now-SuiteWaitStart>45.) { FinishSuite(false,TEXT("suite_preflight_timeout_check_settings_and_pawn")); return true; }
    if (!PC || !PC->IsLocalController() || !Pawn || !Pawn->IsLocallyControlled() || Pawn->GetLocalRole()!=ROLE_AutonomousProxy || !HasAutoMovementKeys(PC) || bSwitching || !SuiteSettingsValid() || !Pawn->GetPlayerState() || !FindComparisonServerPawn(Pawn))
    { SuiteReadySince=0.; return true; }
    if (CMC(Pawn) && !bContextsSaved) CaptureCMCContexts(PC);
    if (!bContextsSaved) { SuiteReadySince=0.; return true; }
    if (SuiteReadySince==0.) SuiteReadySince=Now;
    if (Now-SuiteReadySince<2.) return true;
    bRavsRun=SuiteStage==3;
    SuiteStage=bRavsRun?4:2;
    if (!StartAutoRun(PC,Now,false,false,false,true,true)) { FinishSuite(false,TEXT("suite_start_failed")); return true; }
    return true;
}

bool ULocalRubberbandComparisonSubsystem::RecordSuiteTrial()
{
    if (SuiteStage!=2 && SuiteStage!=4) return true;
    if (SuiteTrialSamples<30 || SuiteTrialValid<30 || SuiteTrialValid<.9*SuiteTrialSamples || !FMath::IsFinite(SuiteTrialPeak)) return false;
    const double MeanDt=1000.*SuiteTrialDtSum/SuiteTrialValid;
    if (MeanDt<5. || MeanDt>16.7) return false;
    const FString Row=FString::Printf(TEXT("%s,%d,%s,%.6f,%.6f,%d,%d,%d\n"),SuiteStage==2?TEXT("baseline"):TEXT("matrix"),ResearchTrial+1,*ResearchCondition(),SuiteTrialPeak,MeanDt,SuiteTrialValid,SuiteTrialSamples,RollbackCount);
    if (!FFileHelper::SaveStringToFile(Row,*FPaths::Combine(SuitePath,TEXT("trial_metrics.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append)) return false;
    if (SuiteStage==2)
    {
        const char* Names[]={"N0_A000","N0_A180","TX0500_A000","TX0500_A180","BOTH0500_A180","TX1200_A180"};
        for (int32 J=0;J<6;++J) if (ResearchCondition()==ANSI_TO_TCHAR(Names[J])) { SuitePeaks[J].Add(SuiteTrialPeak); SuiteDts[J].Add(MeanDt); SuiteRollbacks[J].Add(RollbackCount); return true; }
        return false;
    }
    SuiteMatrixPeaks.FindOrAdd(ResearchCondition()).Add(SuiteTrialPeak);
    return true;
}

bool ULocalRubberbandComparisonSubsystem::WriteSuiteSummary()
{
    using namespace LocalRubberbandMatrixPlan;
    if (SuiteMatrixPeaks.Num()!=7*Count) return false;
    FString Report=TEXT("mode,condition,n,median_camera_peak_cm,baseline_R0_cm,reduction_pct\n");
    for (int32 C=0;C<Count;++C)
    {
        double Base=0.;
        for (int32 Mode=0;Mode<7;++Mode)
        {
            auto* Values=SuiteMatrixPeaks.Find(FString::Printf(TEXT("R%d_%s"),Mode,ANSI_TO_TCHAR(Trials[C].Name)));
            if (!Values || Values->Num()!=Repeats) return false;
            Values->Sort(); const double Median=(*Values)[Repeats/2];
            if (Mode==0) { Base=Median; if (Base<=0.) return false; }
            Report+=FString::Printf(TEXT("R%d,%s,%d,%.6f,%.6f,%.4f\n"),Mode,ANSI_TO_TCHAR(Trials[C].Name),Values->Num(),Median,Base,100.*(1.-Median/Base));
        }
    }
    return FFileHelper::SaveStringToFile(Report,*FPaths::Combine(SuitePath,TEXT("matrix_summary.csv")));
}

bool ULocalRubberbandComparisonSubsystem::PassSuiteBaseline()
{
    // Conservative screening, not statistical equivalence. Previous ON+Visual session medians.
    const double Ref[]={4.176,4.179,12.5,12.501,79.165,187.504};
    const TCHAR* Names[]={TEXT("N0_A000"),TEXT("N0_A180"),TEXT("TX0500_A000"),TEXT("TX0500_A180"),TEXT("BOTH0500_A180"),TEXT("TX1200_A180")};
    FString Report=TEXT("condition,reference_cm,median_cm,median_dt_ms,median_rollbacks,pass\n"); bool bOK=true;
    for (int32 I=0;I<6;++I)
    {
        if (SuitePeaks[I].Num()!=3 || SuiteDts[I].Num()!=3 || SuiteRollbacks[I].Num()!=3) { bOK=false; continue; }
        SuitePeaks[I].Sort(); SuiteDts[I].Sort(); SuiteRollbacks[I].Sort();
        const double Peak=SuitePeaks[I][1], Dt=SuiteDts[I][1]; const int32 RB=SuiteRollbacks[I][1];
        const bool bPass=Dt>=5. && Dt<=16.7 && Peak>=Ref[I]*.25 && Peak<=Ref[I]*4. && (I<2?(RB==0 && SuiteRollbacks[I][2]==0):RB>0);
        bOK &= bPass;
        Report+=FString::Printf(TEXT("%s,%.4f,%.4f,%.4f,%d,%d\n"),Names[I],Ref[I],Peak,Dt,RB,int32(bPass));
    }
    return FFileHelper::SaveStringToFile(Report,*FPaths::Combine(SuitePath,TEXT("baseline_gate.csv"))) && bOK;
}

bool ULocalRubberbandComparisonSubsystem::StartAutoRun(APlayerController* PC, double Now, bool bCleanOnly, bool bResearchOnly, bool bMatrixOnly, bool bDiagOnly, bool bFollowVisual)
{
    if (!PC || !PC->GetPawn() || bSwitching || !HasAutoMovementKeys(PC) || !GetWorld()->GetNetDriver())
    { Notice=TEXT("Auto unavailable: wait for pawn and W/S mappings"); return false; }
    if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D))
    { Notice=TEXT("Release movement keys before O"); return false; }
    FlushTelemetry();
    ResetTelemetry();
    TelemetryPath.Reset(); PendingRows.Reset(); PendingEvents.Reset(); bWriteFailed=false; SegmentId=0;
    bDiagnostic=bDiagOnly; bDiagCamera=bFollowVisual; DiagSequence=0; PendingDiagRows.Reset();
    bMatrix=bMatrixOnly||bDiagnostic; bResearch=bResearchOnly||bMatrix; ResearchTrial=0; bResearchProfileApplied=false;
    AutoRunPath=FPaths::Combine(FPaths::ProjectSavedDir(),bRavsRun?TEXT("Experiments/LocalRubberbandRavs"):bDiagnostic?TEXT("Experiments/LocalRubberbandMoverDiagnostic"):bMatrix?TEXT("Experiments/LocalRubberbandMoverMatrix"):bResearch?TEXT("Experiments/LocalRubberbandMoverResearch"):bCleanOnly?TEXT("Experiments/LocalRubberbandCompareClean"):TEXT("Experiments/LocalRubberbandCompareAuto"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
    if (SuiteStage==2 || SuiteStage==4) AutoRunPath=FPaths::Combine(SuitePath,SuiteStage==2?TEXT("Baseline"):TEXT("RAVS"));
    if (!IFileManager::Get().MakeDirectory(*AutoRunPath,true) || !FFileHelper::SaveStringToFile(TEXT("auto_time_s,trial_mode,trial_time_s,event,detail,research_trial,condition\n"),*FPaths::Combine(AutoRunPath,TEXT("auto_events.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    { Notice=TEXT("Auto cancelled: cannot create CSV"); bResearch=false; bMatrix=false; bDiagnostic=false; AutoRunPath.Reset(); return false; }
    if (bMatrix && !FFileHelper::SaveStringToFile(TEXT("time_s,trial,condition,role,frame,base_ms,step_ms,resim,first_resim,cache_frame,cache_base_ms,input_x,input_y,input_z,root_x,root_y,root_z,vx,vy,vz\n"),*FPaths::Combine(AutoRunPath,TEXT("simulation_ticks.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    { Notice=TEXT("Matrix: simulation CSV create failed"); bDiagnostic=bMatrix=bResearch=false; AutoRunPath.Reset(); return false; }
    if (bDiagnostic && !FFileHelper::SaveStringToFile(TEXT("time_s,trial,condition,seq,engine_frame,phase,role,step_frame,base_ms,step_ms,resim,first_resim,invalidated_frame,rollback_serial,np_pending,np_offset,np_step_ms,np_smoothing,np_disable_smoothing,cache_frame,cache_base_ms,input_x,input_y,input_z,root_x,root_y,root_z,visual_x,visual_y,visual_z,camera_x,camera_y,camera_z,sync_x,sync_y,sync_z,sync_vx,sync_vy,sync_vz,pending_sync_x,pending_sync_y,pending_sync_z,presentation_x,presentation_y,presentation_z,prev_presentation_x,prev_presentation_y,prev_presentation_z\n"),*FPaths::Combine(AutoRunPath,TEXT("diagnostic_phases.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    { Notice=TEXT("Diagnostic CSV create failed"); bDiagnostic=bDiagnostic=bMatrix=bResearch=false; AutoRunPath.Reset(); return false; }
    PendingSimRows.Reset();
    AutoRunStart=Now; AutoMode=0; bAutoRun=true; bAutoClean=bCleanOnly; bAutoRunningTrial=false;
    bAutoBeforeRun=bAuto; bAuto=false; RestoreNetwork();
    if (bAutoClean || bResearch)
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
    if (!WriteAutoEvent(TEXT("run_start"),bRavsRun?TEXT("RAVS_560x7.5s"):bDiagnostic?TEXT("MoverDiagnostic_18x7.5s"):bMatrix?TEXT("MoverMatrix_80x7.5s"):bResearch?TEXT("MoverResearch_27x20s"):bAutoClean?TEXT("ABC_20s_clean"):TEXT("ABC_20s_3bursts"),Now)) { EndAutoRun(false,TEXT("event_write_failed")); return false; }
    return StartAutoTrial(PC,bResearch?3:1,Now);
}

bool ULocalRubberbandComparisonSubsystem::StartAutoTrial(APlayerController* PC, int32 Mode, double Now)
{
    DriveAutoInput(PC,0); RestoreNetwork(); FlushTelemetry(); ResetTelemetry();
    if (bResearch && CleanDriver.IsValid()) CleanDriver->SetPacketSimulationSettings(FPacketSimulationSettings());
    bResearchProfileApplied=false;
    bMatrixTurned=bMatrixReleased=bMatrixFaultStarted=false;
    MatrixClientTicks=MatrixServerTicks=0; DiagRollbackSerial=0;
    SuiteTrialSamples=SuiteTrialValid=0; SuiteTrialPeak=SuiteTrialDtSum=0.;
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
    if (auto* MP=Cast<ALocalRubberbandMoverPawn>(AutoTrialPawn.Get())) MP->SetResearchIntent(false,FVector::ZeroVector);
    if (auto* MP=Cast<ALocalRubberbandMoverPawn>(AutoTrialPawn.Get())) MP->ConfigureRavs(0);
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
    bRavsRun=false; bAutoRun=false; bAutoRunningTrial=false; bResearch=false; bMatrix=false; bDiagnostic=false; bDiagCamera=false; bResearchProfileApplied=false; AutoRunPath.Reset(); AutoController.Reset(); AutoPreviousPawn.Reset(); AutoTrialPawn.Reset(); AutoPlayerStart.Reset();
    bAuto=bAutoBeforeRun; NextBurst=Now+5.;
    if (SuiteStage==2 || SuiteStage==4)
    {
        if (!bSaved) FinishSuite(false,Reason);
        else if (SuiteStage==2)
        {
            if (!PassSuiteBaseline()) FinishSuite(false,TEXT("baseline_gate_failed_review_CSV"));
            else { SuiteStage=3; SuiteWaitStart=Now; SuiteReadySince=0.; bAuto=false; }
        }
        else if (WriteSuiteSummary()) FinishSuite(true,TEXT("all_578_trials_complete"));
        else FinishSuite(false,TEXT("matrix_summary_failed_raw_logs_preserved"));
    }
}

void ULocalRubberbandComparisonSubsystem::ApplyResearchProfile()
{
    if (!CleanDriver.IsValid()) return;
    const auto& P=LocalRubberbandResearchPlan::At(ResearchTrial);
    FPacketSimulationSettings S;
    if (P.OutMin==P.OutMax) S.PktLag=P.OutMin;
    else { S.PktLagMin=P.OutMin; S.PktLagMax=P.OutMax; }
    S.PktIncomingLagMin=P.InMin; S.PktIncomingLagMax=P.InMax;
    S.PktLoss=P.OutLoss; S.PktIncomingLoss=P.InLoss;
    CleanDriver->SetPacketSimulationSettings(S);
    const auto& Actual=CleanDriver->PacketSimulationSettings;
    bResearchProfileApplied=Actual.PktLag==S.PktLag && Actual.PktLagMin==S.PktLagMin && Actual.PktLagMax==S.PktLagMax && Actual.PktIncomingLagMin==S.PktIncomingLagMin && Actual.PktIncomingLagMax==S.PktIncomingLagMax && Actual.PktLoss==S.PktLoss && Actual.PktIncomingLoss==S.PktIncomingLoss;
    UE_LOG(LogTemp,Display,TEXT("[LRB Research] %s applied=%d lag=%d out=%d-%d in=%d-%d loss=%d/%d"),ANSI_TO_TCHAR(P.Name),bResearchProfileApplied,Actual.PktLag,Actual.PktLagMin,Actual.PktLagMax,Actual.PktIncomingLagMin,Actual.PktIncomingLagMax,Actual.PktLoss,Actual.PktIncomingLoss);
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
        if (bMatrix)
        {
            if (bDiagnostic && !CheckDiagSettings(P,Now)) { EndAutoRun(false,TEXT("diagnostic_settings_invalid")); return false; }
            if (!BindMatrixTelemetry(P)) { EndAutoRun(false,TEXT("matrix_bind_failed")); return false; }
            CastChecked<ALocalRubberbandMoverPawn>(P)->SetResearchIntent(true,FRotator(0.,AutoStartYaw,0.).Vector());
        }
        if (!WriteAutoEvent(TEXT("trial_start"),bMatrix?TEXT("matrix_forward"):TEXT("clean_reference_first"),Now)) { EndAutoRun(false,TEXT("event_write_failed")); return false; }
    }
    if (P!=AutoTrialPawn.Get() || !HasAutoMovementKeys(PC) || bWriteFailed || Now-AutoLastTick>0.25 || Now-AutoLastSample>0.5)
    { EndAutoRun(false,TEXT("pawn_mapping_csv_or_tick_gap")); return false; }
    if (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::SpaceBar) || (bMatrix && (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::S))))
    { EndAutoRun(false,TEXT("manual_input")); return false; }
    const double Elapsed=Now-AutoTrialStart;
    if (bMatrix) return TickMatrixTrial(PC,P,Now);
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
        const int32 ExpectedBursts=bResearch?(LocalRubberbandResearchPlan::At(ResearchTrial).Burst?FaultCount:0):(bAutoClean?0:FaultCount);
        if (BurstCount!=ExpectedBursts || AutoSampleCount<2 || bWriteFailed || !WriteAutoEvent(TEXT("trial_complete"),*FString::Printf(TEXT("samples=%d"),AutoSampleCount),Now))
        { EndAutoRun(false,TEXT("trial_incomplete")); return false; }
        if (bResearch)
        {
            if (ResearchTrial+1>=LocalRubberbandResearchPlan::Total) EndAutoRun(true,TEXT("all_research_trials"));
            else { ++ResearchTrial; StartAutoTrial(PC,3,Now); }
        }
        else if (AutoMode==3) EndAutoRun(true,TEXT("all_three_trials"));
        else StartAutoTrial(PC,AutoMode+1,Now);
        return false;
    }
    if (bResearch && !bResearchProfileApplied && Elapsed>=5.)
    {
        ApplyResearchProfile();
        if (!bResearchProfileApplied || !WriteAutoEvent(TEXT("profile_start"),ANSI_TO_TCHAR(LocalRubberbandResearchPlan::At(ResearchTrial).Name),Now))
        { EndAutoRun(false,TEXT("profile_or_event_failed")); return false; }
    }
    const int32 Direction=InputAt(Elapsed);
    if (Direction!=AutoDirection)
    {
        DriveAutoInput(PC,Direction);
        if (!WriteAutoEvent(TEXT("input"),Direction>0?TEXT("W"):Direction<0?TEXT("S"):TEXT("release"),Now)) { EndAutoRun(false,TEXT("event_write_failed")); return false; }
    }
    if ((bResearch?LocalRubberbandResearchPlan::At(ResearchTrial).Burst:!bAutoClean) && BurstCount<FaultCount && Elapsed>=FaultTime(BurstCount))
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
    if (TickSuite(PC,PC?PC->GetPawn():nullptr,Now)) return;
    if (!PC || !PC->IsLocalController()) { if (bAutoRun) EndAutoRun(false,TEXT("controller_lost")); return; }
    const bool Key1 = Pressed(PC, EKeys::One, bPrev1);
    const bool Key2 = Pressed(PC, EKeys::Two, bPrev2);
    const bool Key3 = Pressed(PC, EKeys::Three, bPrev3);
    const bool KeyR = Pressed(PC, EKeys::R, bPrevR);
    if (Pressed(PC, EKeys::V, bPrevV)) bShowMarkers = !bShowMarkers;
    APawn* P = PC->GetPawn();
    const bool KeyO=Pressed(PC,EKeys::O,bPrevO);
    const bool KeyN=Pressed(PC,EKeys::N,bPrevN);
    const bool KeyK=Pressed(PC,EKeys::K,bPrevK);
    const bool KeyJ=Pressed(PC,EKeys::J,bPrevJ);
    const bool KeyH=Pressed(PC,EKeys::H,bPrevH);
    const bool KeyG=Pressed(PC,EKeys::G,bPrevG);
    const bool KeyL=Pressed(PC,EKeys::L,bPrevL);
    if (KeyO || KeyN || KeyK || KeyJ || KeyH || KeyG || KeyL)
    {
        if (bAutoRun) EndAutoRun(false,TEXT("user_cancel"));
        else { bRavsRun=KeyL; if (!StartAutoRun(PC,Now,KeyN,KeyK,KeyJ,KeyH||KeyG||KeyL,KeyG||KeyL)) bRavsRun=false; }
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
    Status += TEXT("\nV: markers | O: loss ABC | N: clean ABC | K: Mover research | J: matrix | H: diagnostic root camera | G: diagnostic visual camera | L: RAVS matrix | press again to cancel");
    if (bAutoRun && !bResearch) Status += FString::Printf(TEXT("\nAUTO %d/3 | %.1f/20s | input %s | O cancel"),AutoMode,Now-AutoTrialStart,AutoDirection>0?TEXT("W"):AutoDirection<0?TEXT("S"):TEXT("REST"));
    if (SuiteStage==2 || SuiteStage==4) Status += FString::Printf(TEXT("\nRAVS SUITE %s %d/%d | stop PIE to cancel"),SuiteStage==2?TEXT("Baseline"):TEXT("Matrix"),ResearchTrial+1,ResearchTotal());
    if (bAutoRun && bDiagnostic) Status += FString::Printf(TEXT("\nDIAG %d/%d | %s | camera %s"),ResearchTrial+1,ResearchTotal(),*ResearchCondition(),bDiagCamera?TEXT("visual"):TEXT("root"));
    if (bAutoRun && bMatrix && !bDiagnostic) Status += FString::Printf(TEXT("\nMATRIX %d/%d | %s | %.1f/7.5s | J cancel"),ResearchTrial+1,ResearchTotal(),*ResearchCondition(),Now-AutoTrialStart);
    if (bAutoRun && bResearch && !bMatrix) Status += FString::Printf(TEXT("\nRESEARCH %d/%d | %s | %s | %.1f/20s | K cancel"),ResearchTrial+1,LocalRubberbandResearchPlan::Total,ANSI_TO_TCHAR(LocalRubberbandResearchPlan::At(ResearchTrial).Name),bResearchProfileApplied?TEXT("profile applied"):TEXT("clean reference"),Now-AutoTrialStart);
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
    if (SuiteStage>0 && SuiteStage<5) FinishSuite(false,TEXT("pie_ended"));
    RestoreNetwork();
    FWorldDelegates::OnWorldPostActorTick.Remove(PostTickHandle);
    FCoreDelegates::OnEndFrame.Remove(EndFrameHandle);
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
    {
        PostTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &ULocalRubberbandComparisonSubsystem::OnPostActorTick);
        EndFrameHandle=FCoreDelegates::OnEndFrame.AddUObject(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagEndFrame);
    }
#endif
}

void ULocalRubberbandComparisonSubsystem::ObserveMoverRollback(const FMoverTimeStep& NewTimeStep, const FMoverTimeStep& InvalidatedTimeStep)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (!bTelemetryActive || !TelemetryMover.IsValid()) return;
    ++RollbackCount;
    LastRollbackTo = NewTimeStep.ServerFrame;
    LastRollbackFrom = InvalidatedTimeStep.ServerFrame;
    if (!bWriteFailed)
    {
        const AActor* Owner=TelemetryMover->GetOwner();
        const FVector Pos=Owner?Owner->GetActorLocation():FVector::ZeroVector;
        PendingEvents += FString::Printf(TEXT("%.6f,%d,%d,%d,%d,%d,%s\n"), FPlatformTime::Seconds()-TelemetryStart, SegmentId, RollbackCount, LastRollbackTo, LastRollbackFrom,bResearch?ResearchTrial+1:0,Owner?*FString::Printf(TEXT("%.3f,%.3f,%.3f"),Pos.X,Pos.Y,Pos.Z):TEXT("NA,NA,NA"));
    }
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

    FString LastSimFrame(UMoverComponent* M)
    {
        UFunction* Fn=M?M->FindFunction(TEXT("GetLastTimeStep")):nullptr;
        auto* Ret=Fn?CastField<FStructProperty>(Fn->GetReturnProperty()):nullptr;
        if (!Fn || Fn->NumParms!=1 || !Ret || Ret->Struct!=FMoverTimeStep::StaticStruct()) return TEXT("NA");
        FStructOnScope Params(Fn); M->ProcessEvent(Fn,Params.GetStructMemory());
        const auto* Step=Ret->ContainerPtrToValuePtr<FMoverTimeStep>(Params.GetStructMemory());
        return FString::FromInt(Step->ServerFrame);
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
    UnbindMatrixTelemetry();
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
    const bool SimOK=Append(PendingSimRows,TEXT("simulation_ticks.csv"));
    const bool DiagOK=Append(PendingDiagRows,TEXT("diagnostic_phases.csv"));
    bWriteFailed=!(SamplesOK && EventsOK && SimOK && DiagOK);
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
    if (bDiagnostic) RecordDiag(MatrixClientMover.Get(),TEXT("post_actor"));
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
            const bool A=WriteHeader(TEXT("samples.csv"),TEXT("time_s,segment,mode,burst_active,burst_count,dt_s,root_x,root_y,root_z,visual_x,visual_y,visual_z,camera_x,camera_y,camera_z,server_x,server_y,server_z,reported_speed_xy,root_sample_speed_xy,visual_sample_speed_xy,camera_sample_speed_xy,visual_offset_cm,server_now_gap_cm,cmc_callbacks,cmc_last_replay_shift_cm,mover_rollbacks,auto_trial_s,auto_input,auto_start_yaw,root_yaw,camera_yaw,camera_pitch,research_trial,condition,profile_applied,client_last_sim_frame,server_last_sim_frame,reported_vx,reported_vy,reported_vz,sim_intent_x,sim_intent_y,sim_intent_z,script_intent_x,script_intent_y,script_intent_z,ravs_mode,native_x,native_y,native_z,ravs_offset_x,ravs_offset_y,ravs_events,ravs_accepted,ravs_limited,ravs_deadline,ravs_blocked,ravs_age,ravs_target_s,ravs_residual_x,ravs_residual_y\n"));
            const bool B=WriteHeader(TEXT("mover_rollbacks.csv"),TEXT("time_s,segment,rollback_count,to_server_frame,from_server_frame,research_trial,callback_root_x,callback_root_y,callback_root_z\n"));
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
        if (auto* MP=Cast<ALocalRubberbandMoverPawn>(P)) Visual=MP->FindComponentByClass<USkeletalMeshComponent>();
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
    UMoverComponent* ServerMover=Mode==3 && Server?Server->FindComponentByClass<UMoverComponent>():nullptr;
    FVector SimIntent=FVector::ZeroVector;
    const bool bIntentKnown=M && ReadMoverReturn<FStructProperty>(M,TEXT("GetMovementIntent"),SimIntent);
    const FVector ServerPos=ServerRoot ? ServerRoot->GetComponentLocation() : FVector::ZeroVector;
    const double Dt=Now-LastSampleTime;
    const bool bSpeed=bHasLastSample && LastRoot.Get()==Root && LastVisual.Get()==Visual && Dt>0.0001 && Dt<0.25;
    if ((SuiteStage==2 || SuiteStage==4) && bAutoRunningTrial && Now-AutoTrialStart>=2.4 && Now-AutoTrialStart<=5.5)
    {
        ++SuiteTrialSamples;
        if (bSpeed && bCamera && bLastCamera && Visual && Dt<.05 && !CameraPos.ContainsNaN() && !LastCameraPosition.ContainsNaN())
        { ++SuiteTrialValid; SuiteTrialDtSum+=Dt; SuiteTrialPeak=FMath::Max(SuiteTrialPeak,(CameraPos-LastCameraPosition).Size2D()); }
    }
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
    if (bShowMarkers && !bResearch)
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
        PendingRows+=VectorCSV(RootPos)+TEXT(",")+(Visual?VectorCSV(VisualPos):TEXT("NA,NA,NA"))+TEXT(",")+(bCamera?VectorCSV(CameraPos):TEXT("NA,NA,NA"))+TEXT(",")+(ServerRoot?VectorCSV(ServerPos):TEXT("NA,NA,NA"))+TEXT(",")+Reported+TEXT(",")+RootSpeed+TEXT(",")+VisualSpeed+TEXT(",")+CameraSpeed+TEXT(",")+Gap+TEXT(",")+ServerGap+TEXT(",")+Corrections+TEXT(",")+(Movement && Movement->GetDemoCorrectionCount()>CMCCounterBase?Number(Movement->GetDemoLastShift()):TEXT("NA"))+TEXT(",")+Rollbacks+TEXT(",")+(bAutoRun?FString::Printf(TEXT("%.6f,%s"),Now-AutoTrialStart,AutoDirection>0?TEXT("W"):AutoDirection<0?TEXT("S"):TEXT("REST")):TEXT("NA,NA"))+TEXT(",")+(bAutoRun?Number(AutoStartYaw):TEXT("NA"))+TEXT(",")+Number(Root->GetComponentRotation().Yaw)+TEXT(",")+(bCamera?Number(PC->PlayerCameraManager->GetCameraRotation().Yaw)+TEXT(",")+Number(PC->PlayerCameraManager->GetCameraRotation().Pitch):TEXT("NA,NA"));
        PendingRows+=FString::Printf(TEXT(",%d,%s,%d,%s,%s,"),bResearch?ResearchTrial+1:0,bResearch?*ResearchCondition():TEXT("NA"),bResearchProfileApplied?1:0,*LastSimFrame(M),*LastSimFrame(ServerMover));
        PendingRows+=(bVelocityKnown?VectorCSV(Velocity):TEXT("NA,NA,NA"))+TEXT(",")+(bIntentKnown?VectorCSV(SimIntent):TEXT("NA,NA,NA"));
        if (bMatrix && bAutoRunningTrial)
        {
            const FVector Intent=bMatrixReleased?FVector::ZeroVector:FRotator(0.,AutoStartYaw+(bMatrixTurned?LocalRubberbandMatrixPlan::Select(MatrixIndex(),bDiagnostic&&!bRavsRun).Angle:0),0.).Vector();
            PendingRows+=TEXT(",")+VectorCSV(Intent);
        }
        else PendingRows+=TEXT(",NA,NA,NA");
        if (auto* MP=Cast<ALocalRubberbandMoverPawn>(P)) { const auto* RC=MP->GetRavs(); const auto& O=RC->GetOutput(); PendingRows+=FString::Printf(TEXT(",%d,%s,%.3f,%.3f,%d,%d,%d,%d,%d,%.4f,%.4f,%.3f,%.3f"),RC->GetMode(),*VectorCSV(MP->GetNativeVisualAnchor()->GetComponentLocation()),O.offset.x,O.offset.y,O.events,int(O.accepted),int(O.limited),int(O.deadlineHit),int(RC->WasBlocked()),O.age,O.targetTime,O.residual.x,O.residual.y); }
        else PendingRows+=TEXT(",NA,NA,NA,NA,NA,NA,NA,NA,NA,NA,NA,NA,NA,NA,NA");
        PendingRows+=TEXT("\n");
        if (Now-LastFlushTime>=1.0) FlushTelemetry();
    }
    if (bWriteFailed) Status+=TEXT("\nCSV write failed (check Saved directory)");
    LastRoot=Root; LastVisual=Visual; LastRootPosition=RootPos; LastVisualPosition=VisualPos; LastCameraPosition=CameraPos; bLastCamera=bCamera; LastSampleTime=Now; bHasLastSample=true;
}
FString ULocalRubberbandComparisonSubsystem::ResearchCondition() const
{
    const char* Name=bMatrix?LocalRubberbandMatrixPlan::Select(MatrixIndex(),bDiagnostic&&!bRavsRun).Name:LocalRubberbandResearchPlan::At(ResearchTrial).Name;
    return bRavsRun?FString::Printf(TEXT("R%d_%s"),RavsMode(),ANSI_TO_TCHAR(Name)):FString(ANSI_TO_TCHAR(Name));
}
int32 ULocalRubberbandComparisonSubsystem::ResearchTotal() const
{
    return bRavsRun?7*LocalRubberbandMatrixPlan::Total:bDiagnostic?LocalRubberbandMatrixPlan::DiagnosticTotal:bMatrix?LocalRubberbandMatrixPlan::Total:LocalRubberbandResearchPlan::Total;
}

int32 ULocalRubberbandComparisonSubsystem::MatrixIndex() const { return bRavsRun?ResearchTrial/7:ResearchTrial; }
int32 ULocalRubberbandComparisonSubsystem::RavsMode() const { return bRavsRun?(ResearchTrial%7+MatrixIndex()%7)%7:0; }

bool ULocalRubberbandComparisonSubsystem::BindMatrixTelemetry(APawn* Pawn)
{
    APawn* Server=FindComparisonServerPawn(Pawn);
    MatrixClientMover=Pawn?Pawn->FindComponentByClass<UMoverComponent>():nullptr;
    MatrixServerMover=Server?Server->FindComponentByClass<UMoverComponent>():nullptr;
    if (!MatrixClientMover.IsValid() || !MatrixServerMover.IsValid()) return false;
    MatrixClientMover->OnPostSimulationTick.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveMatrixClientTick);
    MatrixServerMover->OnPostSimulationTick.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveMatrixServerTick);
    if (bDiagnostic)
    {
        MatrixClientMover->OnPreSimulationTick.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagClientPre);
        MatrixServerMover->OnPreSimulationTick.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagServerPre);
        MatrixClientMover->OnPostFinalize.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagFinalize);
        MatrixClientMover->OnPostSimulationRollback.AddUniqueDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagRollback);
    }
    return true;
}
void ULocalRubberbandComparisonSubsystem::UnbindMatrixTelemetry()
{
    if (MatrixClientMover.IsValid()) MatrixClientMover->OnPostSimulationTick.RemoveDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveMatrixClientTick);
    if (MatrixServerMover.IsValid()) MatrixServerMover->OnPostSimulationTick.RemoveDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveMatrixServerTick);
    if (MatrixClientMover.IsValid())
    {
        MatrixClientMover->OnPreSimulationTick.RemoveDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagClientPre);
        MatrixClientMover->OnPostFinalize.RemoveDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagFinalize);
        MatrixClientMover->OnPostSimulationRollback.RemoveDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagRollback);
    }
    if (MatrixServerMover.IsValid()) MatrixServerMover->OnPreSimulationTick.RemoveDynamic(this,&ULocalRubberbandComparisonSubsystem::ObserveDiagServerPre);
    MatrixClientMover.Reset(); MatrixServerMover.Reset();
}
void ULocalRubberbandComparisonSubsystem::RecordMatrixTick(UMoverComponent* M,const FMoverTimeStep& Step,bool bServer)
{
    // NP game-thread path only. Record callback frame AND cache frame: do not assume the latter is already updated.
    if (!IsInGameThread() || !bMatrix || !bAutoRunningTrial || !M || bWriteFailed) return;
    if (bServer) ++MatrixServerTicks; else ++MatrixClientTicks;
    if (bDiagnostic) RecordDiag(M,TEXT("post_sim"),&Step);
    FMoverTimeStep Cache;
    bool bCache=false;
    if (UFunction* Fn=M->FindFunction(TEXT("GetLastTimeStep")))
    {
        auto* Ret=CastField<FStructProperty>(Fn->GetReturnProperty());
        if (Fn->NumParms==1 && Ret && Ret->Struct==FMoverTimeStep::StaticStruct())
        { FStructOnScope Params(Fn); M->ProcessEvent(Fn,Params.GetStructMemory()); Cache=*Ret->ContainerPtrToValuePtr<FMoverTimeStep>(Params.GetStructMemory()); bCache=true; }
    }
    FVector Input=FVector::ZeroVector, Velocity=FVector::ZeroVector;
    bool bInput=false;
    if (UFunction* Fn=M->FindFunction(TEXT("GetLastInputCmd")))
    {
        auto* Ret=CastField<FStructProperty>(Fn->GetReturnProperty());
        if (Fn->NumParms==1 && Ret && Ret->Struct==FMoverInputCmdContext::StaticStruct())
        {
            FStructOnScope Params(Fn); M->ProcessEvent(Fn,Params.GetStructMemory());
            const auto* Cmd=Ret->ContainerPtrToValuePtr<FMoverInputCmdContext>(Params.GetStructMemory());
            if (const auto* Data=Cmd->InputCollection.FindDataByType<FCharacterDefaultInputs>()) { Input=Data->GetMoveInput(); bInput=true; }
        }
    }
    const bool bV=ReadMoverReturn<FStructProperty>(M,TEXT("GetVelocity"),Velocity);
    USceneComponent* Root=nullptr; ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetUpdatedComponent"),Root);
    PendingSimRows+=FString::Printf(TEXT("%.6f,%d,%s,%s,%d,%.3f,%.3f,%d,%d,%s,%s,"),FPlatformTime::Seconds()-AutoRunStart,ResearchTrial+1,*ResearchCondition(),bServer?TEXT("server"):TEXT("client"),Step.ServerFrame,Step.BaseSimTimeMs,Step.StepMs,int32(Step.bIsResimulating),int32(Step.bIsFirstResimFrame),bCache?*FString::FromInt(Cache.ServerFrame):TEXT("NA"),bCache?*Number(Cache.BaseSimTimeMs):TEXT("NA"));
    PendingSimRows+=(bInput?VectorCSV(Input):TEXT("NA,NA,NA"))+TEXT(",")+(Root?VectorCSV(Root->GetComponentLocation()):TEXT("NA,NA,NA"))+TEXT(",")+(bV?VectorCSV(Velocity):TEXT("NA,NA,NA"))+TEXT("\n");
}

bool ULocalRubberbandComparisonSubsystem::TickMatrixTrial(APlayerController* PC,APawn* P,double Now)
{
    using namespace LocalRubberbandMatrixPlan;
    const auto& Plan=Select(MatrixIndex(),bDiagnostic&&!bRavsRun);
    auto* MP=CastChecked<ALocalRubberbandMoverPawn>(P);
    const double Elapsed=Now-AutoTrialStart;
    const double Prev=AutoLastTick-AutoTrialStart;
    AutoLastTick=Now;
    const FVector Forward=FRotator(0.,AutoStartYaw,0.).Vector();
    if (Prev<1.5 && Elapsed>=1.5 && FVector::DotProduct(P->GetActorLocation()-AutoStartPosition,Forward)<300.)
    { EndAutoRun(false,TEXT("matrix_no_forward_or_wall")); return false; }
    if (!bMatrixFaultStarted && Elapsed>=FaultStart)
    {
        if (Elapsed-FaultStart>.035 || !CleanDriver.IsValid() || bBurst) { EndAutoRun(false,TEXT("matrix_fault_schedule_missed")); return false; }
        bMatrixFaultStarted=true; bResearchProfileApplied=true;
        if (Plan.Seconds>0.)
        {
            BurstDriver=CleanDriver; OriginalSettings=CleanDriver->PacketSimulationSettings;
            FPacketSimulationSettings Fault=OriginalSettings; Fault.PktLoss=Plan.TX; Fault.PktIncomingLoss=Plan.RX;
            CleanDriver->SetPacketSimulationSettings(Fault);
            bBurst=true; BurstEnd=Now+Plan.Seconds; ++BurstCount;
            const auto& Actual=CleanDriver->PacketSimulationSettings;
            if (Actual.PktLoss!=Plan.TX || Actual.PktIncomingLoss!=Plan.RX || !WriteAutoEvent(TEXT("burst_start"),*FString::Printf(TEXT("tx=%d_rx=%d_duration=%.3f"),Plan.TX,Plan.RX,Plan.Seconds),Now)) { EndAutoRun(false,TEXT("matrix_fault_apply_failed")); return false; }
        }
        else if (!WriteAutoEvent(TEXT("sham_start"),TEXT("no_loss"),Now)) { EndAutoRun(false,TEXT("matrix_event_failed")); return false; }
    }
    if (!bMatrixTurned && Elapsed>=TurnTime)
    {
        if (Elapsed-TurnTime>.035 || (Plan.Seconds>0. && !bBurst)) { EndAutoRun(false,TEXT("matrix_turn_schedule_missed")); return false; }
        bMatrixTurned=true;
        MP->SetResearchIntent(true,FRotator(0.,AutoStartYaw+Plan.Angle,0.).Vector());
        if (!WriteAutoEvent(TEXT("turn"),*FString::Printf(TEXT("angle=%d"),Plan.Angle),Now)) { EndAutoRun(false,TEXT("matrix_event_failed")); return false; }
    }
    if (!bMatrixReleased && Elapsed>=ReleaseTime)
    {
        bMatrixReleased=true; MP->SetResearchIntent(true,FVector::ZeroVector);
        if (!WriteAutoEvent(TEXT("release"),TEXT("zero_intent"),Now)) { EndAutoRun(false,TEXT("matrix_event_failed")); return false; }
    }
    if (Elapsed>=TrialSeconds)
    {
        MP->SetResearchIntent(false,FVector::ZeroVector); RestoreNetwork(); FlushTelemetry();
        if (((SuiteStage==2 || SuiteStage==4) && !SuiteSettingsValid()) || !bMatrixTurned || !bMatrixReleased || BurstCount!=(Plan.Seconds>0.?1:0) || MatrixClientTicks<100 || MatrixServerTicks<100 || AutoSampleCount<100 || bWriteFailed || !RecordSuiteTrial() || !WriteAutoEvent(TEXT("trial_complete"),*FString::Printf(TEXT("samples=%d_client_ticks=%d_server_ticks=%d"),AutoSampleCount,MatrixClientTicks,MatrixServerTicks),Now))
        { EndAutoRun(false,TEXT("matrix_trial_incomplete")); return false; }
        if (ResearchTrial+1>=ResearchTotal()) EndAutoRun(true,bRavsRun?TEXT("all_ravs_trials"):bDiagnostic?TEXT("all_diagnostic_trials"):TEXT("all_matrix_trials"));
        else { ++ResearchTrial; StartAutoTrial(PC,3,Now); }
        return false;
    }
    return true;
}
#endif

void ULocalRubberbandComparisonSubsystem::ObserveMatrixClientTick(const FMoverTimeStep& Step)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    RecordMatrixTick(MatrixClientMover.Get(),Step,false);
#endif
}
void ULocalRubberbandComparisonSubsystem::ObserveMatrixServerTick(const FMoverTimeStep& Step)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    RecordMatrixTick(MatrixServerMover.Get(),Step,true);
#endif
}

void ULocalRubberbandComparisonSubsystem::ObserveDiagClientPre(const FMoverTimeStep& Step,const FMoverInputCmdContext& Cmd)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    RecordDiag(MatrixClientMover.Get(),TEXT("pre_sim"),&Step,&Cmd);
#endif
}
void ULocalRubberbandComparisonSubsystem::ObserveDiagServerPre(const FMoverTimeStep& Step,const FMoverInputCmdContext& Cmd)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    RecordDiag(MatrixServerMover.Get(),TEXT("pre_sim"),&Step,&Cmd);
#endif
}
void ULocalRubberbandComparisonSubsystem::ObserveDiagFinalize(const FMoverSyncState& Sync,const FMoverAuxStateContext& Aux)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    RecordDiag(MatrixClientMover.Get(),TEXT("finalize"),nullptr,nullptr,&Sync);
#endif
}
void ULocalRubberbandComparisonSubsystem::ObserveDiagRollback(const FMoverTimeStep& Step,const FMoverTimeStep& Invalidated)
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    ++DiagRollbackSerial;
    RecordDiag(MatrixClientMover.Get(),TEXT("rollback"),&Step,nullptr,nullptr,&Invalidated);
#endif
}
#if WITH_EDITOR && DO_ENABLE_NET_TEST
bool ULocalRubberbandComparisonSubsystem::CheckDiagSettings(APawn* Pawn,double Now)
{
    auto* Client=GetWorld()->GetSubsystem<UNetworkPredictionWorldManager>();
    APawn* SP=FindComparisonServerPawn(Pawn);
    auto* Server=SP?SP->GetWorld()->GetSubsystem<UNetworkPredictionWorldManager>():nullptr;
    if (!Client || !Server) return false;
    const auto& C=Client->GetSettings(); const auto& S=Server->GetSettings();
    auto* Disable=IConsoleManager::Get().FindConsoleVariable(TEXT("np.DisableSmoothing"));
    if ((SuiteStage==2 || SuiteStage==4) && !SuiteSettingsValid()) return false;
    if (C.PreferredTickingPolicy!=ENetworkPredictionTickingPolicy::Fixed || S.PreferredTickingPolicy!=ENetworkPredictionTickingPolicy::Fixed || C.bEnableFixedTickSmoothing!=S.bEnableFixedTickSmoothing || (Disable&&Disable->GetInt()!=0) || (bDiagCamera&&!C.bEnableFixedTickSmoothing)) return false;
    auto* M=Pawn->FindComponentByClass<UMoverComponent>();
    USceneComponent* Root=nullptr; USceneComponent* Visual=nullptr;
    if (!M || !ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetUpdatedComponent"),Root) || !ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetPrimaryVisualComponent"),Visual) || Root!=Pawn->GetRootComponent() || Visual!=CastChecked<ALocalRubberbandMoverPawn>(Pawn)->GetNativeVisualAnchor() || M->SmoothingMode!=EMoverSmoothingMode::VisualComponentOffset) return false;
    if (!CastChecked<ALocalRubberbandMoverPawn>(Pawn)->SetDiagnosticCameraFollow(bDiagCamera)) return false;
    CastChecked<ALocalRubberbandMoverPawn>(Pawn)->ConfigureRavs(RavsMode());
    if(bRavsRun) { const auto& R=CastChecked<ALocalRubberbandMoverPawn>(Pawn)->GetRavs()->GetSettings();
        if(!WriteAutoEvent(TEXT("ravs_settings"),*FString::Printf(TEXT("mode=%d_threshold=%.3f_offset=%.3f_gap=%.3f_scale=%.3f_deadline=%.3f_gate=%.3f_accel=%.3f_maxspeed=%.3f"),R.mode,R.threshold,R.maxOffset,R.maxGap,R.timeScale,R.deadline,R.gate,R.accel,R.maxSpeed),Now)) return false; }
    return WriteAutoEvent(TEXT("diag_settings"),*FString::Printf(TEXT("smooth=%d_camera=%s_client_rate=%d_server_rate=%d_send_count=%d_fault_limit=%d_disable_cvar=%d"),int(C.bEnableFixedTickSmoothing),bDiagCamera?TEXT("visual"):TEXT("root"),C.FixedTickFrameRate,S.FixedTickFrameRate,C.FixedTickInputSendCount,S.MaximumRemoteInputFaultLimit,Disable?Disable->GetInt():-1),Now);
}
void ULocalRubberbandComparisonSubsystem::ObserveDiagEndFrame()
{
    if (bDiagnostic && bAutoRun && bAutoRunningTrial) RecordDiag(MatrixClientMover.Get(),TEXT("end_frame"));
}
void ULocalRubberbandComparisonSubsystem::RecordDiag(UMoverComponent* M,const TCHAR* Phase,const FMoverTimeStep* Step,const FMoverInputCmdContext* Cmd,const FMoverSyncState* Sync,const FMoverTimeStep* Invalidated)
{
    if (!IsInGameThread() || !bDiagnostic || !bAutoRun || !bAutoRunningTrial || bWriteFailed || !M || !M->GetOwner()) return;
    auto* NP=M->GetWorld()->GetSubsystem<UNetworkPredictionWorldManager>();
    const bool bServer=M==MatrixServerMover.Get();
    const auto* Disable=IConsoleManager::Get().FindConsoleVariable(TEXT("np.DisableSmoothing"));
    FMoverTimeStep Cache; bool bCache=false;
    if (UFunction* Fn=M->FindFunction(TEXT("GetLastTimeStep")))
    {
        auto* Ret=CastField<FStructProperty>(Fn->GetReturnProperty());
        if (Fn->NumParms==1 && Ret && Ret->Struct==FMoverTimeStep::StaticStruct())
        { FStructOnScope Params(Fn); M->ProcessEvent(Fn,Params.GetStructMemory()); Cache=*Ret->ContainerPtrToValuePtr<FMoverTimeStep>(Params.GetStructMemory()); bCache=true; }
    }
    USceneComponent* Root=nullptr; USceneComponent* Visual=nullptr;
    ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetUpdatedComponent"),Root);
    ReadMoverReturn<FObjectPropertyBase>(M,TEXT("GetPrimaryVisualComponent"),Visual);
    const auto* PC=bServer?nullptr:AutoController.Get();
    const auto* Input=Cmd?Cmd->InputCollection.FindDataByType<FCharacterDefaultInputs>():nullptr;
    const auto* State=Sync?Sync->SyncStateCollection.FindDataByType<FMoverDefaultSyncState>():nullptr;
    PendingDiagRows+=FString::Printf(TEXT("%.6f,%d,%s,%d,%llu,%s,%s,"),FPlatformTime::Seconds()-AutoRunStart,ResearchTrial+1,*ResearchCondition(),++DiagSequence,static_cast<unsigned long long>(GFrameCounter),Phase,bServer?TEXT("server"):TEXT("client"));
    PendingDiagRows+=Step?FString::Printf(TEXT("%d,%.3f,%.3f,%d,%d,"),Step->ServerFrame,Step->BaseSimTimeMs,Step->StepMs,int(Step->bIsResimulating),int(Step->bIsFirstResimFrame)):TEXT("NA,NA,NA,NA,NA,");
    PendingDiagRows+=(Invalidated?FString::FromInt(Invalidated->ServerFrame):TEXT("NA"))+FString::Printf(TEXT(",%d,"),bServer?0:DiagRollbackSerial);
    if (NP) { const auto& F=NP->GetFixedTickState(); PendingDiagRows+=FString::Printf(TEXT("%d,%d,%d,%d,"),F.PendingFrame,F.Offset,F.FixedStepMS,int(NP->GetSettings().bEnableFixedTickSmoothing)); }
    else PendingDiagRows+=TEXT("NA,NA,NA,NA,");
    PendingDiagRows+=FString::Printf(TEXT("%d,"),Disable?Disable->GetInt():-1);
    PendingDiagRows+=bCache?FString::Printf(TEXT("%d,%.3f,"),Cache.ServerFrame,Cache.BaseSimTimeMs):TEXT("NA,NA,");
    PendingDiagRows+=(Input?VectorCSV(Input->GetMoveInput()):TEXT("NA,NA,NA"))+TEXT(",")+(Root?VectorCSV(Root->GetComponentLocation()):TEXT("NA,NA,NA"))+TEXT(",")+(Visual?VectorCSV(Visual->GetComponentLocation()):TEXT("NA,NA,NA"))+TEXT(",")+(PC&&PC->PlayerCameraManager?VectorCSV(PC->PlayerCameraManager->GetCameraLocation()):TEXT("NA,NA,NA"))+TEXT(",")+(State?VectorCSV(State->GetLocation_WorldSpace())+TEXT(",")+VectorCSV(State->GetVelocity_WorldSpace()):TEXT("NA,NA,NA,NA,NA,NA"));
    // Read presentation and pending snapshots only at frame-output stages, never write them.
    // Query through the native virtual interface to avoid calling non-exported MinimalAPI methods directly.
    IMoverBackendLiaisonInterface* Liaison=M->GetOwner()->FindComponentByClass<UMoverNetworkPredictionLiaisonComponent>();
    FMoverSyncState Pending,Presentation,Previous;
    const bool bOutput=!bServer && (FCString::Strcmp(Phase,TEXT("end_frame"))==0 || FCString::Strcmp(Phase,TEXT("post_actor"))==0 || FCString::Strcmp(Phase,TEXT("finalize"))==0);
    const auto ReadPosition=[](const FMoverSyncState& S,bool bValid)
    {
        const auto* D=bValid?S.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>():nullptr;
        return D?VectorCSV(D->GetLocation_WorldSpace()):FString(TEXT("NA,NA,NA"));
    };
    const bool bPending=bOutput&&Liaison&&Liaison->ReadPendingSyncState(Pending);
    const bool bPresentation=bOutput&&Liaison&&Liaison->ReadPresentationSyncState(Presentation);
    const bool bPrevious=bOutput&&Liaison&&Liaison->ReadPrevPresentationSyncState(Previous);
    PendingDiagRows+=TEXT(",")+ReadPosition(Pending,bPending)+TEXT(",")+ReadPosition(Presentation,bPresentation)+TEXT(",")+ReadPosition(Previous,bPrevious)+TEXT("\n");
}
#endif
