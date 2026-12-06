#pragma once
#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/NetDriver.h"
#include "MoverTypes.h"
#include "MoverSimulationTypes.h"
#include "LocalRubberbandComparisonSubsystem.generated.h"

class APawn;
class AActor;
class UMoverComponent;
class USceneComponent;
class APlayerController;
class UInputMappingContext;

/** Same-process PIE-only A/B/C lab. Does not change shipping movement or accept client RPCs. */
UCLASS()
class GE_AIREPLICATION_API ULocalRubberbandComparisonSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static bool IsComparisonMap(const UWorld* World);
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
private:
    // Keep UFUNCTION visible to UHT in all configurations.
    UFUNCTION()
    void ObserveMoverRollback(const FMoverTimeStep& NewTimeStep, const FMoverTimeStep& InvalidatedTimeStep);
    UFUNCTION()
    void ObserveMatrixClientTick(const FMoverTimeStep& Step);
    UFUNCTION()
    void ObserveMatrixServerTick(const FMoverTimeStep& Step);
    UFUNCTION()
    void ObserveDiagClientPre(const FMoverTimeStep& Step, const FMoverInputCmdContext& Cmd);
    UFUNCTION()
    void ObserveDiagServerPre(const FMoverTimeStep& Step, const FMoverInputCmdContext& Cmd);
    UFUNCTION()
    void ObserveDiagFinalize(const FMoverSyncState& Sync, const FMoverAuxStateContext& Aux);
    UFUNCTION()
    void ObserveDiagRollback(const FMoverTimeStep& Step, const FMoverTimeStep& Invalidated);
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    void RestoreNetwork();
    // 0=manual, 1=preflight, 2=baseline, 3=between, 4=matrix, 5=terminal.
    int32 SuiteStage=0;
    double SuiteWaitStart=0., SuiteReadySince=0.;
    FString SuitePath;
    int32 SuiteTrialSamples=0, SuiteTrialValid=0;
    double SuiteTrialPeak=0., SuiteTrialDtSum=0.;
    TArray<double> SuitePeaks[6], SuiteDts[6];
    TArray<int32> SuiteRollbacks[6];
    bool TickSuite(APlayerController* PC, APawn* Pawn, double Now);
    TMap<FString,TArray<double>> SuiteMatrixPeaks;
    bool RecordSuiteTrial();
    bool WriteSuiteSummary();
    bool PassSuiteBaseline();
    void FinishSuite(bool bSuccess, const TCHAR* Reason);
    bool SuiteSettingsValid() const;

    bool bRavsRun=false, bPrevL=false;
    int32 FocusedProfile=0; // 0 legacy, 1 fast, 2 detailed, 3 micro, 4 confirm, 5 camera micro, 6 camera confirm, 7 nano, 8 recovery micro, 9 recovery confirm, 10 motion nano, 11 motion micro, 12 motion confirm, 13 final confirm
    bool IsFocused() const { return FocusedProfile!=0 && bRavsRun; }
    int32 RavsMode() const;
    int32 MatrixIndex() const;
    bool bDiagnostic=false, bDiagCamera=false, bPrevH=false, bPrevG=false;
    FString PendingDiagRows;
    int32 DiagSequence=0, DiagRollbackSerial=0;
    FDelegateHandle EndFrameHandle;
    void ObserveDiagEndFrame();
    void RecordDiag(UMoverComponent* M, const TCHAR* Phase, const FMoverTimeStep* Step=nullptr, const FMoverInputCmdContext* Cmd=nullptr, const FMoverSyncState* Sync=nullptr, const FMoverTimeStep* Invalidated=nullptr);
    bool CheckDiagSettings(APawn* Pawn, double Now);

    bool SwitchPawn(APlayerController* PC, bool bWantMover);
    void CaptureCMCContexts(APlayerController* PC);
    void RestoreCMCContexts(APlayerController* PC);
    void StartBurst();
    // Interactive presentation lab, independent of the scripted runner.
    bool TickDemoBootstrap(APlayerController* PC, double Now);
    bool ApplyManualRavs(APawn* Pawn, int32 Mode, double Now);
    void TickSimpleDemo(APlayerController* PC, double Now);
    void ScheduleDemoDecision(double Now);
    FRandomStream DemoRandom, DemoTimingRandom;
    int32 DemoSeed=0, DemoDecision=0, DemoRequestedMode=14, DemoRequestedCamera=2;
    double DemoScheduledDelay=0.;
    bool bDemoRandomReady=false, bDemoLastDecisionLoss=false, bPrevQ=false, bPrevE=false;
    bool CanChangeManualMode(APawn* Pawn) const;
    void StopManualRavs();
    bool bManualRavs=false, bManualModePending=false;
    int32 ManualMode=0, ManualLossIndex=2, ManualLossDirection=0; // 500 ms, TX
    double ManualSwitchAfter=0.;
    bool bPrev4=false, bPrev5=false, bPrev6=false, bPrev7=false, bPrev8=false, bPrev9=false, bPrevT=false, bPrevY=false, bPrevU=false, bPrevI=false;
    bool bPrevLeftBracket=false, bPrevRightBracket=false;
    FString PendingManualRows, LastManualControlState;
    TWeakObjectPtr<APawn> ManualRavsPawn;
    void RecordManualControls(double Now);
    void ResetDemoTrails();
    void DrawDemoPresentation(APawn* Pawn, USceneComponent* Root, USceneComponent* Visual,
        const FTransform& Base, bool bBaseKnown, APawn* Server, USceneComponent* ServerRoot, double Now, FString& Status);
    struct FDemoTrailPoint { double Time; FVector Position; };
    TArray<FDemoTrailPoint> DemoTrails[4]; // server, root, native, display
    TWeakObjectPtr<APawn> DemoTrailServer;
    int32 DemoCameraPreset=2;
    bool bDemoOverlay=true, bDemoTrails=true, bPrevC=false, bPrevB=false, bPrevX=false;
    bool StartAutoRun(APlayerController* PC, double Now, bool bCleanOnly, bool bResearchOnly=false, bool bMatrixOnly=false, bool bDiagOnly=false, bool bFollowVisual=false);
    bool StartAutoTrial(APlayerController* PC, int32 Mode, double Now);
    bool TickAutoRun(APlayerController* PC, APawn* Pawn, double Now);
    void EndAutoRun(bool bComplete, const TCHAR* Reason);
    void DriveAutoInput(APlayerController* PC, int32 Direction);
    bool WriteAutoEvent(const TCHAR* Event, const TCHAR* Detail, double Now);
    TWeakObjectPtr<APlayerController> AutoController;
    TWeakObjectPtr<APawn> AutoPreviousPawn, AutoTrialPawn;
    TWeakObjectPtr<AActor> AutoPlayerStart;
    FString AutoRunPath;
    double AutoRunStart=0., AutoTrialStart=0., AutoReadySince=0., AutoWaitDeadline=0., AutoLastTick=0., AutoLastSample=0.;
    float AutoStartYaw=0.f;
    FVector AutoStartPosition=FVector::ZeroVector, AutoReversePosition=FVector::ZeroVector;
    int32 AutoMode=0, AutoDirection=0, AutoSampleCount=0;
    TWeakObjectPtr<UNetDriver> CleanDriver, CleanServerDriver;
    FPacketSimulationSettings CleanOriginal, CleanServerOriginal;
    bool bAutoClean=false, bPrevN=false, bPrevK=false;
    bool bResearch=false, bResearchProfileApplied=false;
    int32 ResearchTrial=0;
    void ApplyResearchProfile();
    bool bMatrix=false, bPrevJ=false, bMatrixTurned=false, bMatrixReleased=false, bMatrixFaultStarted=false;
    TWeakObjectPtr<UMoverComponent> MatrixClientMover, MatrixServerMover;
    FString PendingSimRows;
    int32 MatrixClientTicks=0, MatrixServerTicks=0;
    bool BindMatrixTelemetry(APawn* Pawn);
    void UnbindMatrixTelemetry();
    void RecordMatrixTick(UMoverComponent* M, const FMoverTimeStep& Step, bool bServer);
    bool TickMatrixTrial(APlayerController* PC, APawn* P, double Now);
    FString ResearchCondition() const;
    int32 ResearchTotal() const;
    bool bAutoRun=false, bAutoRunningTrial=false, bAutoBeforeRun=false, bPrevO=false, bAutoLookLocked=false;
    void ResetTelemetry();
    void UnbindTelemetry();
    void SampleTelemetry(APawn* Pawn, APlayerController* PC, int32 Mode, double Now, FString& Status);
    void FlushTelemetry();
    void OnPostActorTick(UWorld* World, ELevelTick TickType, float DeltaSeconds);
    FDelegateHandle PostTickHandle;
    TWeakObjectPtr<UMoverComponent> TelemetryMover;
    TWeakObjectPtr<APawn> TelemetryPawn;
    TWeakObjectPtr<USceneComponent> LastRoot, LastVisual;
    FString TelemetryPath, PendingRows, PendingEvents, TelemetryStatus;
    double LastSampleTime = 0., LastFlushTime = 0., TelemetryStart = 0.;
    FVector LastRootPosition = FVector::ZeroVector, LastVisualPosition = FVector::ZeroVector;
    FVector LastCameraPosition = FVector::ZeroVector;
    int32 TelemetryMode = 0, RollbackCount = 0, LastRollbackFrom = -1, LastRollbackTo = -1;
    int32 CMCCounterBase = 0, SegmentId = 0;
    bool bLastCamera = false, bHasLastSample = false, bShowMarkers = true, bPrevV = false, bWriteFailed = false;
    bool bTelemetryActive = false;
    TWeakObjectPtr<UNetDriver> BurstDriver;
    FPacketSimulationSettings OriginalSettings;
    TWeakObjectPtr<APawn> ObservedPawn;
    TMap<TWeakObjectPtr<const UInputMappingContext>, int32> CMCContexts;
    double BurstEnd = 0.0, NextBurst = 0.0, SwitchDeadline = 0.0;
    int32 RequestedMode = 1, BurstCount = 0;
    bool bAuto = true, bBurst = false, bSwitching = false, bContextsSaved = false;
    bool bPrev1 = false, bPrev2 = false, bPrev3 = false, bPrevR = false;
    FString Notice;
#endif
};
