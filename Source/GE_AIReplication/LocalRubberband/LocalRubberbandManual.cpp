#include "LocalRubberbandManual.h"
#include "LocalRubberbandCharacter.h"
#include "LocalRubberbandInputScriptComponent.h"
#include "LocalRubberbandMovementComponent.h"
#include "LocalRubberbandRecordingSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogLocalRubberbandManual, Log, All);
namespace LocalRubberbandManual
{
    bool IsManualMap(const UWorld* W)
    {
        return W && W->WorldType == EWorldType::PIE && W->GetMapName().EndsWith(TEXT("Lv_LocalRubberbandManual"));
    }
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    namespace
    {
        struct FProfile { int32 Min=0, Max=0, Loss=0; };
        struct FSession
        {
            TWeakObjectPtr<UWorld> Client, Server;
            TWeakObjectPtr<ALocalRubberbandCharacter> Pawn, ServerPawn;
            FPacketSimulationSettings Original, Active;
            FString Directory, Profile, Direction;
            int32 PlayerId=-1;
            FTimerHandle Timer;
            FDelegateHandle Cleanup;
            bool bClientRecorder=false, bServerRecorder=false, bDisturbed=false, bBurst=false;
            double BurstUntil=0;
        };
        TUniquePtr<FSession> Session;
        ULocalRubberbandRecordingSubsystem* Recorder(UWorld* W)
        { return W ? W->GetSubsystem<ULocalRubberbandRecordingSubsystem>() : nullptr; }
        void Say(const FString& Msg)
        {
            UE_LOG(LogLocalRubberbandManual, Display, TEXT("%s"), *Msg);
            // Intended for a single visible PIE client. UE screen messages are process-wide.
            if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Yellow, TEXT("LRB Manual: ")+Msg);
        }
        bool ParseProfile(const FString& Name, FProfile& P)
        {
            if (Name==TEXT("N0")) return true;
            if (Name==TEXT("L100")) { P={100,100,0}; return true; }
            if (Name==TEXT("L200")) { P={200,200,0}; return true; }
            if (Name==TEXT("L300")) { P={300,300,0}; return true; }
            if (Name==TEXT("J50-150")) { P={50,150,0}; return true; }
            if (Name==TEXT("J100-300")) { P={100,300,0}; return true; }
            if (Name==TEXT("L200-P3")) { P={200,200,3}; return true; }
            return false;
        }
        FPacketSimulationSettings Settings(const FProfile& P, const FString& Direction)
        {
            FPacketSimulationSettings S;
            if (Direction==TEXT("In") || Direction==TEXT("Both"))
            { S.PktIncomingLagMin=P.Min; S.PktIncomingLagMax=P.Max; S.PktIncomingLoss=P.Loss; }
            if (Direction==TEXT("Out") || Direction==TEXT("Both"))
            { S.PktLagMin=P.Min; S.PktLagMax=P.Max; S.PktLoss=P.Loss; }
            return S;
        }
        void Mark(const FString& Event)
        {
            if (Session)
                if (auto* R=Recorder(Session->Client.Get()))
                    if (auto* C=Session->Pawn.Get()) R->RecordScriptEvent(*C,Event,-1,-1,FName(TEXT("Manual")));
        }
        void Finish(const FString& Reason)
        {
            if (!Session) return;
            Mark(TEXT("ManualStop:")+Reason);
            if (UWorld* W=Session->Client.Get())
            {
                W->GetTimerManager().ClearTimer(Session->Timer);
                if (W->GetNetDriver()) W->GetNetDriver()->SetPacketSimulationSettings(Session->Original);
            }
            FWorldDelegates::OnWorldCleanup.Remove(Session->Cleanup);
            if (Session->bClientRecorder) if (auto* R=Recorder(Session->Client.Get())) R->Stop(Reason);
            if (Session->bServerRecorder) if (auto* R=Recorder(Session->Server.Get())) R->Stop(Reason);
            const FString Directory=Session->Directory;
            Session.Reset();
            Say(Reason+TEXT(" | ")+Directory);
        }
        void Cleanup(UWorld* W, bool, bool)
        {
            if (Session && (Session->Client.Get()==W || Session->Server.Get()==W)) Finish(TEXT("WorldEnded"));
        }
        bool Valid(UWorld* W)
        {
            if (!Session || Session->Client.Get()!=W) { Say(TEXT("Start a session first (6 or lrb.ManualStart).")); return false; }
            auto* C=Session->Pawn.Get();
            auto* SC=Session->ServerPawn.Get();
            auto* L=Recorder(W); auto* S=Recorder(Session->Server.Get());
            if (!W || !W->GetNetDriver() || !C || !C->IsLocallyControlled() || !C->GetPlayerState() ||
                C->GetPlayerState()->GetPlayerId()!=Session->PlayerId || !SC || !SC->HasAuthority() || !SC->GetPlayerState() || SC->GetPlayerState()->GetPlayerId()!=Session->PlayerId || !L || !S || !L->IsHealthy() || !S->IsHealthy())
            { Finish(TEXT("Aborted: pawn, world or recorder lost")); return false; }
            return true;
        }
        void Tick()
        {
            if (!Session) return;
            UWorld* W=Session->Client.Get();
            if (!Valid(W)) return;
            if (Session->bBurst && FPlatformTime::Seconds()>=Session->BurstUntil)
            {
                W->GetNetDriver()->SetPacketSimulationSettings(Session->Active);
                Session->bBurst=false;
                Mark(TEXT("BurstEnd"));
                Say(TEXT("Burst ended; network profile restored."));
            }
        }
    }
    void Start(UWorld* W, const TArray<FString>& Args)
    {
        if (!IsManualMap(W) || W->GetNetMode()!=NM_Client || !W->GetNetDriver())
        { Say(TEXT("Use Lv_LocalRubberbandManual in single-process Play As Client PIE.")); return; }
        if (Session && !Session->Client.IsValid()) Finish(TEXT("Previous world ended"));
        if (Session) { Say(TEXT("Session already active; stop first.")); return; }
        const FString Profile=Args.Num()>0?Args[0]:TEXT("N0");
        const FString Direction=Args.Num()>1?Args[1]:TEXT("Out");
        FProfile P;
        if (Args.Num()>2 || !ParseProfile(Profile,P) || (Direction!=TEXT("In") && Direction!=TEXT("Out") && Direction!=TEXT("Both")))
        { Say(TEXT("Usage: lrb.ManualStart [N0|L100|L200|L300|J50-150|J100-300|L200-P3] [In|Out|Both]")); return; }
        APlayerController* PC=W->GetFirstPlayerController();
        auto* C=PC?Cast<ALocalRubberbandCharacter>(PC->GetPawn()):nullptr;
        auto* M=C?Cast<ULocalRubberbandMovementComponent>(C->GetCharacterMovement()):nullptr;
        if (!C || !C->IsLocallyControlled() || C->GetLocalRole()!=ROLE_AutonomousProxy || !C->GetPlayerState() || !M || !C->InputScript || C->InputScript->IsRunning())
        { Say(TEXT("Local pawn/PlayerState not ready or wrong BP; retry after spawn.")); return; }
        UWorld* Server=nullptr;
        for (const FWorldContext& Context:GEngine->GetWorldContexts())
        {
            UWorld* Candidate=Context.World();
            if (!IsManualMap(Candidate) || Candidate->GetNetMode()!=NM_DedicatedServer) continue;
            if (Server) { Say(TEXT("Multiple dedicated servers; abort.")); return; }
            Server=Candidate;
        }
        if (!Server) { Say(TEXT("Dedicated server must be in the same editor process.")); return; }
        const int32 Id=C->GetPlayerState()->GetPlayerId();
        ALocalRubberbandCharacter* ServerPawn=nullptr;
        for (TActorIterator<ALocalRubberbandCharacter> It(Server);It;++It)
            if (It->GetPlayerState() && It->GetPlayerState()->GetPlayerId()==Id && It->HasAuthority()) { ServerPawn=*It; break; }
        auto* L=Recorder(W); auto* S=Recorder(Server);
        if (!ServerPawn || !L || !S || L->IsRecording() || S->IsRecording()) { Say(TEXT("Server pawn not ready or recorder busy.")); return; }
        auto New=MakeUnique<FSession>();
        New->Client=W; New->Server=Server; New->Pawn=C; New->ServerPawn=ServerPawn; New->PlayerId=Id; New->Profile=Profile; New->Direction=Direction;
        New->Original=W->GetNetDriver()->PacketSimulationSettings; New->Active=Settings(P,Direction);
        New->Directory=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Experiments/LocalRubberbandManual"),
            FDateTime::UtcNow().ToString(TEXT("M%Y%m%d-%H%M%S"))+TEXT("_")+FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8));
        const FString Meta=FString::Printf(TEXT("Variant=NativeManualBaseline\nCondition=%s\nDirection=%s\nLagMinMs=%d\nLagMaxMs=%d\nLossPct=%d\nPlayerId=%d\nInitialClientLocation=%s\nInput=Manual\n"),*Profile,*Direction,P.Min,P.Max,P.Loss,Id,*C->GetActorLocation().ToString());
        if (!IFileManager::Get().MakeDirectory(*New->Directory,true) || !FFileHelper::SaveStringToFile(Meta,*FPaths::Combine(New->Directory,TEXT("manual_session.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
        { Say(TEXT("Cannot create session directory.")); return; }
        Session=MoveTemp(New);
        const bool bLocal=L->Start(Session->Directory,Id,true); Session->bClientRecorder=L->IsRecording();
        const bool bServer=bLocal && S->Start(Session->Directory,Id,false); Session->bServerRecorder=S->IsRecording();
        if (!bLocal || !bServer) { Finish(TEXT("Recording start failed")); return; }
        M->DisableDemoForRecording(); // Keep the legacy recording experiment baseline-only.
        M->ResetObservation();
        W->GetNetDriver()->SetPacketSimulationSettings(Session->Active);
        Mark(TEXT("ManualStart"));
        Session->Cleanup=FWorldDelegates::OnWorldCleanup.AddStatic(&Cleanup);
        W->GetTimerManager().SetTimer(Session->Timer,FTimerDelegate::CreateStatic(&Tick),0.05f,true);
        Say(TEXT("Recording ")+Profile+TEXT(" ")+Direction+TEXT(" | WASD / mouse / Space; 7 inject, 8 burst, 9 stop"));
    }
    void Inject(UWorld* W, float Cm)
    {
        if (!IsManualMap(W) || !Valid(W)) return;
        if (Session->Profile!=TEXT("N0") || Session->bDisturbed || !FMath::IsFinite(Cm) || Cm<50.f || Cm>600.f)
        { Say(TEXT("One disturbance per N0 session; injection range 50-600 cm.")); return; }
        auto* C=Session->Pawn.Get();
        if (!C->GetCharacterMovement()->IsMovingOnGround()) { Say(TEXT("Inject on the ground only.")); return; }
        FVector Dir=C->GetVelocity().GetSafeNormal2D();
        if (Dir.IsNearlyZero()) Dir=C->GetActorForwardVector().GetSafeNormal2D();
        const FVector Before=C->GetActorLocation();
        Session->bDisturbed=true;
        // Deliberate client-only fault, swept to avoid forcing passage through walls.
        const bool bMoved=C->SetActorLocation(Before+Dir*Cm,true,nullptr,ETeleportType::TeleportPhysics);
        const double Actual=FVector::Dist(Before,C->GetActorLocation());
        Mark(FString::Printf(TEXT("SyntheticDesync:%d:%.2f"),bMoved && Actual>0.1?1:0,Actual));
        Mark(FString::Printf(TEXT("ManualInjectionRequestedCm:%.2f"),Cm));
        Say(FString::Printf(TEXT("Synthetic offset %.0f / %.0f cm; observe subsequent native correction (not guaranteed)."),Actual,Cm));
    }
    void Burst(UWorld* W, int32 Ms)
    {
        if (!IsManualMap(W) || !Valid(W)) return;
        if (Session->Profile!=TEXT("N0") || Session->bDisturbed || Ms<100 || Ms>2000)
        { Say(TEXT("One disturbance per N0 session; burst range 100-2000 ms.")); return; }
        Session->bDisturbed=true; Session->bBurst=true;
        FProfile P; P.Loss=100;
        W->GetNetDriver()->SetPacketSimulationSettings(Settings(P,Session->Direction));
        Session->BurstUntil=FPlatformTime::Seconds()+Ms/1000.0;
        Mark(FString::Printf(TEXT("ManualBurstRequestedMs:%d"),Ms)); Mark(TEXT("BurstStart"));
        Say(FString::Printf(TEXT("%d ms loss burst (%s). Keep moving."),Ms,*Session->Direction));
    }
    void Stop(UWorld* W)
    {
        if (!IsManualMap(W) || !Valid(W)) return;
        if (Session->bBurst) { Mark(TEXT("BurstCancelled")); Finish(TEXT("Cancelled: burst active")); }
        else Finish(TEXT("Completed"));
    }
    static FAutoConsoleCommandWithWorldAndArgs StartCmd(TEXT("lrb.ManualStart"),TEXT("Manual lab: [Profile=N0] [Direction=Out]"),FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A,UWorld* W){Start(W,A);}));
    static FAutoConsoleCommandWithWorldAndArgs InjectCmd(TEXT("lrb.ManualInject"),TEXT("Manual lab: [Cm=200]"),FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A,UWorld* W){Inject(W,A.Num()?FCString::Atof(*A[0]):200.f);}));
    static FAutoConsoleCommandWithWorldAndArgs BurstCmd(TEXT("lrb.ManualBurst"),TEXT("Manual lab: [Ms=1000]"),FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A,UWorld* W){Burst(W,A.Num()?FCString::Atoi(*A[0]):1000);}));
    static FAutoConsoleCommandWithWorld StopCmd(TEXT("lrb.ManualStop"),TEXT("Manual lab: stop recording and restore network settings"),FConsoleCommandWithWorldDelegate::CreateStatic(&Stop));
#else
    void Start(UWorld*, const TArray<FString>&) {}
    void Inject(UWorld*, float) {}
    void Burst(UWorld*, int32) {}
    void Stop(UWorld*) {}
#endif
}
