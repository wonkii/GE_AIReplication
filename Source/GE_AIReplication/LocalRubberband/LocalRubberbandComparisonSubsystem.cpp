#include "LocalRubberbandComparisonSubsystem.h"
#include "LocalRubberbandMoverPawn.h"
#include "LocalRubberbandCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "HAL/IConsoleManager.h"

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
#include "GameFramework/GameModeBase.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "EnhancedActionKeyMapping.h"
#include "InputMappingContext.h"
#include "InputCoreTypes.h"
#include "UObject/UObjectIterator.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/BoxComponent.h"
#include "TxTestPlan.h"
#endif

bool ULocalRubberbandComparisonSubsystem::IsComparisonMap(const UWorld* W)
{
    return W && W->WorldType==EWorldType::PIE && W->GetMapName().EndsWith(TEXT("Lv_LocalRubberbandCompare"));
}
bool ULocalRubberbandComparisonSubsystem::DoesSupportWorldType(EWorldType::Type Type) const { return Type==EWorldType::PIE; }
TStatId ULocalRubberbandComparisonSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(ULocalRubberbandComparisonSubsystem,STATGROUP_Tickables); }

#if WITH_EDITOR && DO_ENABLE_NET_TEST
namespace
{
    bool bDemoArmed=false,bDemoClaimed=false;
    bool bAutoSuite=false,bCaseDone=false,bCaseLaunched=false,bCaseMeasurementFailed=false;
    int32 AutoId=0,AutoWorker=0,AutoWorkers=1,AutoPort=0;
    FString AutoDir;
    double AutoLaunchTime=0.;
    FTSTicker::FDelegateHandle AutoTicker;
    const TCHAR* PatternName(int32 P) { static const TCHAR* Names[]={TEXT("STRAIGHT"),TEXT("START"),TEXT("STOP"),TEXT("TURN90"),TEXT("REVERSE"),TEXT("WALL")}; return Names[P]; }
    FString CaseFile(const TCHAR* Suffix) { return FPaths::Combine(AutoDir,FString::Printf(TEXT("case_%03d_%s.csv"),AutoId,Suffix)); }
    bool SaveTest(const FString& Data,const FString& Path) { return FFileHelper::SaveStringToFile(Data,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); }
    void RecordCase(const TCHAR* Reason,double Start=-1.,double End=-1.,double Speed=0.,double Face=0.,double Radius=0.,double Epoch=-1.)
    {
        const auto C=TxTest::Get(AutoId);
        const FString Row=FString::Printf(TEXT("id,pattern,loss_s,repeat,status,loss_start,loss_end,max_speed,wall_face,capsule_radius,start_wall_time,input_history_count\n%d,%s,%.3f,%d,%s,%.6f,%.6f,%.3f,%.6f,%.6f,%.6f,%d\n"),C.id,PatternName(C.pattern),C.loss,C.repeat,Reason,Start,End,Speed,Face,Radius,Epoch,TxRecovery::InputHistoryCount);
        const bool bSaved=SaveTest(Row,CaseFile(TEXT("meta")));
        bCaseMeasurementFailed=!bSaved || FCString::Strcmp(Reason,TEXT("complete"))!=0;
        if (!bSaved) { UE_LOG(LogTemp,Error,TEXT("[TXTest] metadata write failed")); }
        if (bCaseMeasurementFailed)
        {
            UE_LOG(LogTemp,Error,TEXT("[TXTest] Case %d failed: %s (metadata saved=%d)"),AutoId,Reason,int32(bSaved));
        }
        bCaseDone=true;
    }

    FDelegateHandle EndHandle;
    FTSTicker::FDelegateHandle Watchdog;
    TStrongObjectPtr<ULevelEditorPlaySettings> PlaySettings;
    TOptional<FNetworkPredictionSettings> OldNP;
    int32 OldDilation=1;
    EConsoleVariableFlags DilationPriority=ECVF_SetByConstructor;
    bool bDilationChanged=false;
    double ArmedAt=0.;
    TAutoConsoleVariable<int32> TxDemoSeed(TEXT("ravs.Demo.Seed"),-1,TEXT("Random TX seed (-1: random)."));
    TAutoConsoleVariable<float> TxTrailSeconds(TEXT("ravs.Demo.TrailSeconds"),3.f,TEXT("Trail duration, seconds (0.25..10)."));
    void RestoreLaunch()
    {
        if (bDilationChanged)
            if (auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("np.TimeDilation.Enable"))) C->Set(OldDilation,DilationPriority);
        bDilationChanged=false;
        if (OldNP.IsSet()) { GetMutableDefault<UNetworkPredictionSettingsObject>()->Settings=OldNP.GetValue(); OldNP.Reset(); }
        bDemoArmed=bDemoClaimed=false; PlaySettings.Reset();
    }
    void StartTxDemo()
    {
        if (!GEditor || bDemoArmed || GEditor->PlayWorld || GEditor->GetPlaySessionRequest().IsSet()) return;
        const FString Map=TEXT("/Game/SCB/LocalRubberband/Lv_LocalRubberbandCompare");
        UWorld* Current=GEditor->GetEditorWorldContext().World();
        if (!Current || Current->GetOutermost()->GetName()!=Map)
        {
            if (!UEditorLoadingAndSavingUtils::SaveDirtyPackagesWithDialog(true,false)) return;
            if (!UEditorLoadingAndSavingUtils::LoadMap(Map)) return;
        }
        Current=GEditor->GetEditorWorldContext().World();
        if (!Current || Current->GetOutermost()->GetName()!=Map || Current->GetOutermost()->IsDirty())
        { UE_LOG(LogTemp,Warning,TEXT("[TX] Save the demo map first.")); return; }
        auto* C=IConsoleManager::Get().FindConsoleVariable(TEXT("np.TimeDilation.Enable"));
        if (!C) { UE_LOG(LogTemp,Error,TEXT("[TX] Missing NP TimeDilation CVar; launch cancelled.")); return; }
        OldDilation=C->GetInt(); DilationPriority=static_cast<EConsoleVariableFlags>(C->GetFlags() & ECVF_SetByMask);
        bDilationChanged=true; C->Set(0,DilationPriority);
        if (C->GetInt()!=0) { RestoreLaunch(); UE_LOG(LogTemp,Error,TEXT("[TX] Cannot disable NP time dilation.")); return; }
        auto* NP=GetMutableDefault<UNetworkPredictionSettingsObject>();
        OldNP=NP->Settings;
        NP->Settings.PreferredTickingPolicy=ENetworkPredictionTickingPolicy::Fixed;
        NP->Settings.FixedTickFrameRate=60;
        NP->Settings.bEnableFixedTickSmoothing=true;
        // Native bounded sliding input history. 18 commands = nominal 300 ms at 60 Hz.
        // Server still processes native inputs, not submitted client positions.
        NP->Settings.FixedTickInputSendCount=TxRecovery::InputHistoryCount;
        NP->Settings.MaximumRemoteInputFaultLimit=2;
        PlaySettings.Reset(DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(),GetTransientPackage()));
        auto* S=PlaySettings.Get();
        S->SetPlayNetMode(PIE_Client); S->SetPlayNumberOfClients(1); S->SetRunUnderOneProcess(true);
        S->bLaunchSeparateServer=false; S->NetworkEmulationSettings.bIsNetworkEmulationEnabled=false;
        if (bAutoSuite && AutoPort>0)
        {
            // UE 5.8 uses uint16, not FIntProperty (int32). Use its public accessors.
            S->SetServerPort(static_cast<uint16>(AutoPort));
            uint16 ActualPort=0;
            if (!S->GetServerPort(ActualPort) || ActualPort!=static_cast<uint16>(AutoPort))
            {
                UE_LOG(LogTemp,Error,TEXT("[TXTest] PIE port setting failed: requested=%d readback=%u"),AutoPort,static_cast<uint32>(ActualPort));
                RecordCase(TEXT("port_setting_failed"));
                RestoreLaunch();
                return;
            }
            UE_LOG(LogTemp,Display,TEXT("[TXTest] PIE port configured: worker=%d port=%u"),AutoWorker,static_cast<uint32>(ActualPort));
        }
        S->ClientFixedFPS.Reset(); S->ServerFixedFPS=0; S->GameGetsMouseControl=true;
        bDemoArmed=true; bDemoClaimed=false; ArmedAt=FPlatformTime::Seconds();
        if (EndHandle.IsValid()) FEditorDelegates::EndPIE.Remove(EndHandle);
        EndHandle=FEditorDelegates::EndPIE.AddLambda([](bool){
            if (bAutoSuite && !bCaseDone) RecordCase(TEXT("interrupted"));
            RestoreLaunch();
        });
        if (Watchdog.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Watchdog);
        Watchdog=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float){
            if (!bDemoArmed || bDemoClaimed) return false;
            if (FPlatformTime::Seconds()-ArmedAt<60.) return true;
            UE_LOG(LogTemp,Error,TEXT("[TX] PIE startup timeout."));
            if (GEditor && GEditor->PlayWorld) GEditor->RequestEndPlayMap(); else RestoreLaunch();
            return false;
        }),1.f);
        FRequestPlaySessionParams Params;
        Params.WorldType=EPlaySessionWorldType::PlayInEditor; Params.SessionDestination=EPlaySessionDestinationType::InProcess;
        Params.EditorPlaySettings=S; GEditor->RequestPlaySession(Params);
    }
    FAutoConsoleCommand LaunchTxCommand(TEXT("Ravs.PlayDemo"),TEXT("Launch single-system TX recovery demo."),FConsoleCommandDelegate::CreateLambda([](){ if (!bAutoSuite) StartTxDemo(); }));
    void RunTxTests(const TArray<FString>& Args)
    {
        if (!GEditor || bAutoSuite || bDemoArmed || GEditor->PlayWorld || GEditor->GetPlaySessionRequest().IsSet()) return;
        if (Args.Num()!=0 && Args.Num()!=3) { UE_LOG(LogTemp,Warning,TEXT("Usage: Ravs.RunTxTests [workerIndex workerCount port]")); return; }
        AutoWorker=Args.Num()?FCString::Atoi(*Args[0]):0; AutoWorkers=Args.Num()?FCString::Atoi(*Args[1]):1; AutoPort=Args.Num()?FCString::Atoi(*Args[2]):0;
        if (AutoWorker<0 || AutoWorkers<1 || AutoWorkers>TxTest::Patterns*TxTest::Repeats || AutoWorker>=AutoWorkers || (Args.Num() && (AutoPort<1024 || AutoPort>65000))) return;
        AutoDir=FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("TxTests"),FGuid::NewGuid().ToString()));
        if (!IFileManager::Get().MakeDirectory(*AutoDir,true)) return;
        AutoId=TxTest::NextForWorker(0,AutoWorker,AutoWorkers); bAutoSuite=true; bCaseLaunched=false; bCaseDone=false; bCaseMeasurementFailed=false;
        UE_LOG(LogTemp,Display,TEXT("[TXTest] Worker %d/%d output %s"),AutoWorker,AutoWorkers,*AutoDir);
        AutoTicker=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float){
            if (!bAutoSuite) return false;
            if (!GEditor) { bAutoSuite=false; return false; }
            if (bCaseLaunched)
            {
                if (bDemoArmed || GEditor->PlayWorld || GEditor->GetPlaySessionRequest().IsSet())
                {
                    if (FPlatformTime::Seconds()-AutoLaunchTime>90. && !bCaseDone)
                    { RecordCase(TEXT("timeout")); if (GEditor->PlayWorld) GEditor->RequestEndPlayMap(); else RestoreLaunch(); }
                    return true;
                }
                if (!bCaseDone) RecordCase(TEXT("launch_failed"));
                // Stop this worker on infrastructure/measurement failure. Valid measurements
                // with poor performance are still analyzed and do not stop the suite.
                if (bCaseMeasurementFailed)
                {
                    bAutoSuite=false;
                    SaveTest(TEXT("failed\n"),FPaths::Combine(AutoDir,TEXT("suite_status.txt")));
                    UE_LOG(LogTemp,Error,TEXT("[TXTest] Suite stopped after failed case %d: %s"),AutoId,*AutoDir);
                    if (FParse::Param(FCommandLine::Get(),TEXT("TxAutoWorker"))) FPlatformMisc::RequestExit(false);
                    return false;
                }
                AutoId=TxTest::NextForWorker(AutoId+1,AutoWorker,AutoWorkers); bCaseLaunched=false;
            }
            if (AutoId>=TxTest::Count)
            {
                bAutoSuite=false;
                SaveTest(TEXT("finished\n"),FPaths::Combine(AutoDir,TEXT("suite_status.txt")));
                UE_LOG(LogTemp,Display,TEXT("[TXTest] Suite finished: %s"),*AutoDir);
                if (FParse::Param(FCommandLine::Get(),TEXT("TxAutoWorker"))) FPlatformMisc::RequestExit(false);
                return false;
            }
            bCaseDone=false; bCaseMeasurementFailed=false; bCaseLaunched=true; AutoLaunchTime=FPlatformTime::Seconds(); StartTxDemo(); return true;
        }),.5f);
    }
    FAutoConsoleCommand TxTestCommand(TEXT("Ravs.RunTxTests"),TEXT("Run 54 TX checks; optional workerIndex workerCount port."),FConsoleCommandWithArgsDelegate::CreateStatic(&RunTxTests));
    FAutoConsoleCommand TxStopCommand(TEXT("Ravs.StopTxTests"),TEXT("Stop TX test suite."),FConsoleCommandDelegate::CreateLambda([](){
        if (!bAutoSuite) return;
        if (bCaseLaunched && !bCaseDone) RecordCase(TEXT("cancelled"));
        bAutoSuite=false;
        if (GEditor && GEditor->PlayWorld) GEditor->RequestEndPlayMap();
        SaveTest(TEXT("cancelled\n"),FPaths::Combine(AutoDir,TEXT("suite_status.txt")));
    }));
    UEnhancedInputLocalPlayerSubsystem* InputSubsystem(APlayerController* PC)
    { return PC && PC->GetLocalPlayer()?ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()):nullptr; }
    bool HasMoveKeys(APlayerController* PC)
    {
        auto* Input=PC?Cast<UEnhancedPlayerInput>(PC->PlayerInput):nullptr;
        if (!Input) return false;
        bool W=false,S=false;
        for (const auto& M:Input->GetEnhancedActionMappingsView())
        { if (M.Action && !M.bShouldBeIgnored) { W|=M.Key==EKeys::W; S|=M.Key==EKeys::S; } }
        return W&&S;
    }
    APlayerController* ServerController(APawn* Client)
    {
        if (!GEngine || !Client || !Client->GetPlayerState()) return nullptr;
        UWorld* Server=nullptr;
        for (const FWorldContext& Context:GEngine->GetWorldContexts())
        {
            UWorld* W=Context.World();
            if (!ULocalRubberbandComparisonSubsystem::IsComparisonMap(W) || W->GetNetMode()!=NM_DedicatedServer) continue;
            if (Server) return nullptr;
            Server=W;
        }
        if (!Server) return nullptr;
        const int32 Id=Client->GetPlayerState()->GetPlayerId();
        for (auto It=Server->GetPlayerControllerIterator();It;++It)
        {
            auto* PC=It->Get(); APawn* P=PC?PC->GetPawn():nullptr;
            if (P && P->HasAuthority() && P->GetPlayerState() && P->GetPlayerState()->GetPlayerId()==Id) return PC;
        }
        return nullptr;
    }
    APawn* ServerPawn(APawn* Client)
    {
        auto* PC=ServerController(Client); APawn* P=PC?PC->GetPawn():nullptr;
        return P && Client && P->GetClass()==Client->GetClass()?P:nullptr;
    }
}

void ULocalRubberbandComparisonSubsystem::RegisterTxWorkerStartup()
{
    // Only explicit external workers auto-start. Normal editor launches are unchanged.
    if (!FParse::Param(FCommandLine::Get(),TEXT("TxAutoWorker"))) return;
    int32 Worker=-1, Workers=0, Port=0;
    if (!FParse::Value(FCommandLine::Get(),TEXT("TxWorkerIndex="),Worker) ||
        !FParse::Value(FCommandLine::Get(),TEXT("TxWorkerCount="),Workers) ||
        !FParse::Value(FCommandLine::Get(),TEXT("TxWorkerPort="),Port) ||
        Worker<0 || Workers<1 || Workers>TxTest::Patterns*TxTest::Repeats || Worker>=Workers || Port<1024 || Port>65000)
    {
        UE_LOG(LogTemp,Error,TEXT("[TXTest] Invalid automated worker arguments."));
        FPlatformMisc::RequestExit(false);
        return;
    }
    // The primary game module loads before editor initialization. Wait for an editor world.
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Worker,Workers,Port](float){
        if (!GEditor || !GEngine || GEditor->PlayWorld || GEditor->GetPlaySessionRequest().IsSet()) return true;
        bool bEditorWorldReady=false;
        for (const FWorldContext& Context:GEngine->GetWorldContexts())
            if (Context.WorldType==EWorldType::Editor && Context.World()) { bEditorWorldReady=true; break; }
        if (!bEditorWorldReady) return true;
        TArray<FString> Args;
        Args.Add(FString::FromInt(Worker)); Args.Add(FString::FromInt(Workers)); Args.Add(FString::FromInt(Port));
        RunTxTests(Args);
        return false;
    }),2.f);
}

bool ULocalRubberbandComparisonSubsystem::SpawnMover(APlayerController* PC)
{
    auto* ServerPC=ServerController(PC->GetPawn());
    if (!ServerPC || !ServerPC->GetPawn()) return false;
    UWorld* Server=ServerPC->GetWorld(); auto* GM=Server->GetAuthGameMode();
    AActor* Start=GM?GM->FindPlayerStart(ServerPC):nullptr;
    auto* Input=InputSubsystem(PC);
    if (!Start || !Input || !HasMoveKeys(PC)) return false;
    SavedContexts.Reset();
    for (TObjectIterator<UInputMappingContext> It;It;++It)
    {
        int32 Priority=0; const UInputMappingContext* C=*It;
        if (Input->HasMappingContext(C,Priority)) SavedContexts.Add(TWeakObjectPtr<const UInputMappingContext>(C),Priority);
    }
    if (SavedContexts.IsEmpty()) return false;
    APawn* Old=ServerPC->GetPawn(); const bool bOldCollision=Old->GetActorEnableCollision();
    Old->SetActorEnableCollision(false);
    FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    auto* New=Server->SpawnActor<ALocalRubberbandMoverPawn>(ALocalRubberbandMoverPawn::StaticClass(),Start->GetActorTransform(),Params);
    if (!New || !New->IsComparisonReady())
    { if (New) New->Destroy(); Old->SetActorEnableCollision(bOldCollision); return false; }
    ServerPC->Possess(New);
    if (ServerPC->GetPawn()!=New)
    { New->Destroy(); Old->SetActorEnableCollision(bOldCollision); ServerPC->Possess(Old); return false; }
    Old->Destroy(); Input->ClearAllMappings();
    bSpawned=true; SpawnDeadline=FPlatformTime::Seconds()+10.; return true;
}

void ULocalRubberbandComparisonSubsystem::RestoreNetwork()
{
    if (bBurst && BurstDriver.IsValid()) BurstDriver->SetPacketSimulationSettings(OriginalSettings);
    bBurst=false; BurstDriver.Reset();
}

void ULocalRubberbandComparisonSubsystem::OnPostActorTick(UWorld* W,ELevelTick,float Dt)
{
    if (W!=GetWorld() || !bReady || !DemoPawn.IsValid()) return;
    auto* P=DemoPawn.Get();
    if (bAutoSuite) { if (bAutoStarted && !bCaseDone && AutoServer.IsValid()) SampleAutoCase(P,AutoServer.Get(),FPlatformTime::Seconds(),Dt); }
    else DrawTrails(P,ServerPawn(P),FPlatformTime::Seconds());
}

void ULocalRubberbandComparisonSubsystem::DrawTrails(ALocalRubberbandMoverPawn* P,APawn* Server,double Now)
{
    auto* Root=Cast<UCapsuleComponent>(P->GetRootComponent());
    const auto* Native=P->GetNativeVisualAnchor(); const auto* Display=P->GetDisplayAnchor();
    if (!Root || !Native || !Display) return;
    auto* W=GetWorld(); auto* SR=Server?Cast<UCapsuleComponent>(Server->GetRootComponent()):nullptr;
    if (TrailServer.Get()!=Server) { Trails[0].Reset(); TrailServer=Server; }
    const FVector Foot=Root->GetComponentLocation()-Root->GetUpVector()*Root->GetScaledCapsuleHalfHeight();
    const FVector Base=Root->GetComponentTransform().TransformPosition(P->GetVisualBaseLocation());
    FVector Feet[]={FVector::ZeroVector,Foot,Foot+Native->GetComponentLocation()-Base,Foot+Display->GetComponentLocation()-Base};
    const FColor Colors[]={FColor::Magenta,FColor::Red,FColor::Blue,FColor::Green};
    const float Widths[]={7.f,5.f,3.f,2.f}, Radii[]={48.f,37.f,28.f,19.f};
    if (SR)
    {
        Feet[0]=SR->GetComponentLocation()-SR->GetUpVector()*SR->GetScaledCapsuleHalfHeight();
        DrawDebugCapsule(W,SR->GetComponentLocation(),SR->GetScaledCapsuleHalfHeight(),SR->GetScaledCapsuleRadius(),SR->GetComponentQuat(),Colors[0],false,-1.f,1,2.f);
    }
    const double Seconds=FMath::Clamp(TxTrailSeconds.GetValueOnGameThread(),.25f,10.f);
    const int32 MaxPoints=FMath::CeilToInt(Seconds*30.)+2;
    for (int32 I=0;I<4;++I)
    {
        auto& Trail=Trails[I];
        if ((I==0 && !SR) || Feet[I].ContainsNaN()) { Trail.Reset(); continue; }
        const FVector Pos=Feet[I]+FVector(0,0,3);
        for (int32 J=0;J<24;++J)
        {
            const double A=2.*PI*J/24.,B=2.*PI*(J+1)/24.;
            DrawDebugLine(W,Pos+FVector(FMath::Cos(A),FMath::Sin(A),0)*Radii[I],Pos+FVector(FMath::Cos(B),FMath::Sin(B),0)*Radii[I],Colors[I],false,-1.f,1,2.f);
        }
        int32 Expired=0; while(Expired<Trail.Num() && Now-Trail[Expired].Time>Seconds) ++Expired;
        if (Expired) Trail.RemoveAt(0,Expired,EAllowShrinking::No);
        if (!Trail.IsEmpty() && Now-Trail.Last().Time>.25) Trail.Reset();
        if (Trail.IsEmpty() || Now-Trail.Last().Time>=1./30.)
        {
            if (Trail.Num()>=MaxPoints) Trail.RemoveAt(0,Trail.Num()-MaxPoints+1,EAllowShrinking::No);
            Trail.Add({Now,Pos});
        }
        for (int32 J=1;J<Trail.Num();++J)
            if (!Trail[J-1].Position.Equals(Trail[J].Position,.1f)) DrawDebugLine(W,Trail[J-1].Position,Trail[J].Position,Colors[I],false,-1.f,0,Widths[I]);
        if (!Trail.IsEmpty() && !Trail.Last().Position.Equals(Pos,.1f)) DrawDebugLine(W,Trail.Last().Position,Pos,Colors[I],false,-1.f,0,Widths[I]);
    }
}
namespace
{
    bool SpawnTestWall(UWorld* W,const FVector& Center)
    {
        FActorSpawnParameters P; P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AActor* A=W->SpawnActor<AActor>(AActor::StaticClass(),Center,FRotator::ZeroRotator,P);
        if (!A) return false;
        auto* B=NewObject<UBoxComponent>(A,TEXT("TxTestWall"));
        A->SetRootComponent(B); A->AddInstanceComponent(B); B->SetBoxExtent(FVector(20,250,220));
        B->SetCollisionProfileName(TEXT("BlockAll")); B->RegisterComponent();
        A->SetActorLocation(Center); return B->IsRegistered();
    }
    FVector DisplayCenter(ALocalRubberbandMoverPawn* P)
    {
        return P->GetActorLocation()+P->GetDisplayAnchor()->GetComponentLocation()-P->GetActorTransform().TransformPosition(P->GetVisualBaseLocation());
    }
    FString VecRow(const FVector& V) { return FString::Printf(TEXT("%.6f,%.6f,%.6f"),V.X,V.Y,V.Z); }
}
bool ULocalRubberbandComparisonSubsystem::StartAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP)
{
    if (!P || !SP || !P->GetDisplayAnchor() || !P->GetNativeVisualAnchor() || P->GetTxMaxSpeed()<=0.f) return false;
    auto* Capsule=Cast<UCapsuleComponent>(SP->GetRootComponent());
    if (!Capsule) return false;
    AutoRadius=Capsule->GetScaledCapsuleRadius();
    const auto C=TxTest::Get(AutoId);
    if (C.pattern==5)
    {
        const FVector Origin=SP->GetActorLocation();
        AutoWallFace=Origin.X+P->GetTxMaxSpeed()*1.10+AutoRadius;
        const FVector Center(AutoWallFace+20.,Origin.Y,Origin.Z+50.);
        if (!SpawnTestWall(SP->GetWorld(),Center) || !SpawnTestWall(P->GetWorld(),Center)) return false;
    }
    if (auto* ServerDriver=SP->GetWorld()->GetNetDriver())
    {
        UE_LOG(LogTemp,Display,TEXT("[TXTest] Case %d server endpoint=%s requested_port=%d"),AutoId,*ServerDriver->LowLevelGetNetworkNumber(),AutoPort);
    }
    P->EnableTxTest(true); SP->EnableTxTest(true); AutoServer=SP;
    AutoRows=TEXT("time,dt,loss,phase,isolated,fallback,produced,client_ack,server_ack,intent_x,intent_y,root_x,root_y,root_z,native_x,native_y,native_z,display_x,display_y,display_z,server_x,server_y,server_z,root_vx,root_vy,root_vz\n");
    AutoStart=FPlatformTime::Seconds()+1.0; bAutoStarted=true;
    return true;
}
void ULocalRubberbandComparisonSubsystem::TickAutoCase(ALocalRubberbandMoverPawn* P,ALocalRubberbandMoverPawn* SP,UNetDriver* Driver,double Now)
{
    if (!SP || !Driver || !SP->GetWorld()->GetNetDriver()) { FinishAutoCase(TEXT("missing_peer")); return; }
    if (!bAutoStarted) { if (!StartAutoCase(P,SP)) FinishAutoCase(TEXT("setup_failed")); return; }
    const auto C=TxTest::Get(AutoId); const double T=Now-AutoStart;
    if (T>=1. && !bAutoLossStarted)
    {
        bAutoLossStarted=true; AutoLossStart=T;
        if (C.loss>0.)
        {
            OriginalSettings=Driver->PacketSimulationSettings; auto Fault=OriginalSettings; Fault.PktLoss=100; Fault.PktIncomingLoss=0;
            BurstDriver=Driver; bBurst=true; BurstEnd=Now+C.loss; Driver->SetPacketSimulationSettings(Fault);
        }
    }
    if (bAutoLossStarted && !bAutoLossEnded && (C.loss==0. || Now>=BurstEnd))
    { RestoreNetwork(); bAutoLossEnded=true; AutoLossEnd=T; }
    const auto& S=SP->GetWorld()->GetNetDriver()->PacketSimulationSettings;
    if (Driver->PacketSimulationSettings.PktLoss!=(bBurst?100:0) || Driver->PacketSimulationSettings.PktIncomingLoss!=0 || S.PktLoss!=0 || S.PktIncomingLoss!=0)
    { FinishAutoCase(TEXT("network_mismatch")); return; }
    const auto I=T<0.?TxTest::Input{0,0}:TxTest::Intent(C.pattern,T);
    AutoIntent=FVector(I.x,I.y,0.); P->SetTxTestIntent(AutoIntent);
    if (T>=6.5) FinishAutoCase(TEXT("complete"));
}
void ULocalRubberbandComparisonSubsystem::SampleAutoCase(ALocalRubberbandMoverPawn* P,ALocalRubberbandMoverPawn* SP,double Now,float Dt)
{
    const FVector Native=P->GetActorLocation()+P->GetNativeVisualAnchor()->GetComponentLocation()-P->GetActorTransform().TransformPosition(P->GetVisualBaseLocation());
    AutoRows+=FString::Printf(TEXT("%.6f,%.6f,%d,%s,%d,%d,%u,%u,%u,%.6f,%.6f,"),Now-AutoStart,Dt,int(bBurst),P->GetRecoveryLabel(),int(P->GetTxIsolated()),int(P->GetTxFallback()),P->GetTxProduced(),P->GetTxConsumed(),SP->GetTxConsumed(),AutoIntent.X,AutoIntent.Y)+VecRow(P->GetActorLocation())+TEXT(",")+VecRow(Native)+TEXT(",")+VecRow(DisplayCenter(P))+TEXT(",")+VecRow(SP->GetActorLocation())+TEXT(",")+VecRow(P->GetVelocity())+TEXT("\n");
}
void ULocalRubberbandComparisonSubsystem::FinishAutoCase(const TCHAR* Reason)
{
    RestoreNetwork();
    auto* P=DemoPawn.Get(); auto* SP=AutoServer.Get();
    bool bSaved=SaveTest(AutoRows,CaseFile(TEXT("samples")));
    if (P) { P->SetTxTestIntent(FVector::ZeroVector); bSaved=SaveTest(TEXT("wall_time,sim_time_ms,sequence,input_x,input_y\n")+P->TxTickRows,CaseFile(TEXT("client_inputs")))&&bSaved; }
    if (SP) bSaved=SaveTest(TEXT("wall_time,server_frame,sequence,input_x,input_y\n")+SP->TxTickRows,CaseFile(TEXT("server_inputs")))&&bSaved;
    RecordCase(bSaved?Reason:TEXT("write_failed"),AutoLossStart,AutoLossEnd,P?P->GetTxMaxSpeed():0.,AutoWallFace,AutoRadius,AutoStart);
    if (GEditor) GEditor->RequestEndPlayMap();
}

#else
void ULocalRubberbandComparisonSubsystem::RegisterTxWorkerStartup() {}
#endif

void ULocalRubberbandComparisonSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    UWorld* W=GetWorld();
    if (!bDemoArmed || !IsComparisonMap(W) || W->GetNetMode()!=NM_Client) return;
    const double Now=FPlatformTime::Seconds();
    if (!bAutoSuite && bBurst && Now>=BurstEnd) { RestoreNetwork(); Schedule(Now); }
    auto* PC=W->GetFirstPlayerController(); APawn* P=PC?PC->GetPawn():nullptr;
    if (!PC || !PC->IsLocalController() || !P || !P->IsLocallyControlled() || P->GetLocalRole()!=ROLE_AutonomousProxy)
    { RestoreNetwork(); return; }
    auto* MP=Cast<ALocalRubberbandMoverPawn>(P);
    if (!bReady)
    {
        if (bSpawned && Now>=SpawnDeadline) { if (GEditor) GEditor->RequestEndPlayMap(); return; }
        if (!MP) { if (!bSpawned && Cast<ALocalRubberbandCharacter>(P)) SpawnMover(PC); return; }
        if (!MP->IsComparisonReady() || !ServerPawn(MP)) return;
        if (!bMappingsRestored)
        {
            if (auto* Input=InputSubsystem(PC))
            {
                for (const auto& Pair:SavedContexts) if (Pair.Key.IsValid()) Input->AddMappingContext(Pair.Key.Get(),Pair.Value);
                bMappingsRestored=true;
            }
            else return;
        }
        if (!HasMoveKeys(PC)) return;
        MP->SetDemoCameraPreset(CameraPreset); DemoPawn=MP;
        const int32 Configured=TxDemoSeed.GetValueOnGameThread();
        Random.Initialize(Configured==-1?static_cast<int32>(GetTypeHash(FGuid::NewGuid())&0x7fffffffU):Configured);
        Schedule(Now); bReady=true; bDemoClaimed=true;
    }
    if (!MP || DemoPawn.Get()!=MP) { RestoreNetwork(); bFailed=true; bReady=false; if (GEditor) GEditor->RequestEndPlayMap(); return; }
    if (bAutoSuite)
    {
        if (!bCaseDone) TickAutoCase(MP,Cast<ALocalRubberbandMoverPawn>(ServerPawn(MP)),W->GetNetDriver(),Now);
        return;
    }
    const bool bC=PC->IsInputKeyDown(EKeys::C);
    if (bC && !bPrevC) { CameraPreset=CameraPreset%3+1; MP->SetDemoCameraPreset(CameraPreset); }
    bPrevC=bC;
    auto* Driver=W->GetNetDriver(); APawn* SP=ServerPawn(MP); auto* SD=SP?SP->GetWorld()->GetNetDriver():nullptr;
    if (!Driver || !SD || Driver->PacketSimulationSettings.PktLoss!=(bBurst?100:0) || Driver->PacketSimulationSettings.PktIncomingLoss!=0 || SD->PacketSimulationSettings.PktLoss!=0 || SD->PacketSimulationSettings.PktIncomingLoss!=0)
    { RestoreNetwork(); bFailed=true; }
    const bool Moving=PC->IsInputKeyDown(EKeys::W)||PC->IsInputKeyDown(EKeys::A)||PC->IsInputKeyDown(EKeys::S)||PC->IsInputKeyDown(EKeys::D);
    if (!bFailed && !bBurst && Moving && Now>=NextDecision && MP->IsRecoveryIdle())
    {
        if (Random.FRand()<.7f)
        {
            constexpr double Durations[]={.1,.25,.5,1.,1.2,1.5};
            const double Duration=Durations[Random.RandRange(0,UE_ARRAY_COUNT(Durations)-1)];
            OriginalSettings=Driver->PacketSimulationSettings; auto Fault=OriginalSettings; Fault.PktLoss=100; Fault.PktIncomingLoss=0;
            BurstDriver=Driver; bBurst=true; BurstEnd=Now+Duration; Driver->SetPacketSimulationSettings(Fault);
            if (Driver->PacketSimulationSettings.PktLoss!=100 || Driver->PacketSimulationSettings.PktIncomingLoss!=0) { RestoreNetwork(); bFailed=true; }
        }
        else Schedule(Now);
    }
    if (GEngine)
    {
        const FString Status=FString::Printf(TEXT("%s | %s\nWASD Move | C Camera\nMagenta Server | Red Root | Blue Native | Green Display"),bFailed?TEXT("TX injection disabled"):bBurst?TEXT("TX Loss"):TEXT("TX Normal"),MP->GetRecoveryLabel());
        GEngine->AddOnScreenDebugMessage(912341,.25f,bBurst?FColor::Red:FColor::Cyan,Status);
    }
#endif
}

void ULocalRubberbandComparisonSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (GetWorld() && GetWorld()->WorldType==EWorldType::PIE)
        PostTickHandle=FWorldDelegates::OnWorldPostActorTick.AddUObject(this,&ULocalRubberbandComparisonSubsystem::OnPostActorTick);
#endif
}
void ULocalRubberbandComparisonSubsystem::Deinitialize()
{
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    RestoreNetwork(); FWorldDelegates::OnWorldPostActorTick.Remove(PostTickHandle);
#endif
    Super::Deinitialize();
}
