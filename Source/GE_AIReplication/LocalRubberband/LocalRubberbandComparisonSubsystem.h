#pragma once
#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/NetDriver.h"
#include "TxCheckpointPlan.h"
#include "LocalRubberbandComparisonSubsystem.generated.h"

class ALocalRubberbandMoverPawn;
class APlayerController;
class APawn;
class USkeletalMeshComponent;
class UInputMappingContext;
class ACameraActor;

// Editor-only TX fault injector and read-only presentation. Never drives recovery logic.
UCLASS()
class GE_AIREPLICATION_API ULocalRubberbandComparisonSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static void RegisterTxWorkerStartup();
    static bool IsComparisonMap(const UWorld* World);
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
private:
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    void RestoreNetwork();
    void TickABCObserver(APlayerController* PC,double Now);
    void RestoreABCObserverNetwork();
    void SampleABC(ALocalRubberbandMoverPawn* P,bool bObserver,double Now);
    TWeakObjectPtr<ALocalRubberbandMoverPawn> ABCObservedPawn;
    TWeakObjectPtr<ACameraActor> ABCObserverCamera;
    TWeakObjectPtr<UNetDriver> ABCObserverDriver;
    FPacketSimulationSettings ABCObserverOriginal;
    bool bABCObserverJitter=false,bPrevJ=false,bPrevK=false,bPrevO=false,bABCObserverReady=false;
    FString ABCSampleRows, ABCSamplePath;
    int32 ABCSampleCount=0;
    double ABCPreviousSample=-1.;
    FVector ABCPreviousDisplay=FVector::ZeroVector;
    bool StartDemoBurst(UNetDriver* Driver,double Now,double Duration);
    bool SpawnMover(APlayerController* PC);
    void OnPostActorTick(UWorld* World,ELevelTick TickType,float DeltaSeconds);
    void DrawTrails(ALocalRubberbandMoverPawn* Pawn,APawn* Server,double Now);
    FDelegateHandle PostTickHandle;
    TWeakObjectPtr<UNetDriver> BurstDriver;
    FPacketSimulationSettings OriginalSettings;
    TWeakObjectPtr<ALocalRubberbandMoverPawn> DemoPawn;
    TWeakObjectPtr<APawn> TrailServer;
    TMap<TWeakObjectPtr<const UInputMappingContext>,int32> SavedContexts;
    struct FTrailPoint { double Time; FVector Position; bool bPop; };
    TArray<FTrailPoint> Trails[4];
    FRandomStream Random;
    double BurstEnd=0.,NextDecision=0.,SpawnDeadline=0.;
    bool bBurst=false,bSpawned=false,bMappingsRestored=false,bReady=false,bFailed=false,bPrevC=false;
    bool bPrevF=false,bPrevG=false,bPrevM=false,bPrevR=false,bAutoFaults=false;
    double AmrWarmupUntil=0.;
    uint32 LastBurstGeneration=0,LastBurstGap=0;
    // Presentation only: never used by movement or recovery.
    int32 VisualMode=0; // 0 actual positions, 1 technical (also actual positions)
    bool bPrevV=false;
    TWeakObjectPtr<USkeletalMeshComponent> ServerVisualProxy;
    TWeakObjectPtr<ALocalRubberbandMoverPawn> VisualOwner;
    float TrailSpeeds[4]={};
    double PopUntil[4]={};
    double LastBurstDuration=0.;
    int32 CameraPreset=2;
    bool StartAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP);
    void TickAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP, UNetDriver* Driver, double Now);
    void FinishAutoCase(const TCHAR* Reason,const TCHAR* EndReason=TEXT(""),double ActualEnd=-1.);
    void SampleAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP, double Now, float Dt);
    bool bRecordEpochSent=false,bCheckpointStartChecked=false;
    TxCheckpoint::StableGate ManualStableGate;
    FVector ManualPreviousDisplay=FVector::ZeroVector;
    double ManualPreviousTime=-1., ManualDisplaySpeed=-1.;
    bool bManualStable=false;
    struct FInputMarker { FVector Position; FVector Intent; double Time; };
    TArray<FInputMarker> InputMarkers;
    bool bAutoStarted=false, bAutoLossStarted=false, bAutoLossEnded=false;
    double AutoStart=0., AutoLossStart=-1., AutoLossEnd=-1., AutoWallFace=0., AutoRadius=0.;
    FVector AutoIntent=FVector::ZeroVector;
    FVector LastVisualIntent=FVector::ZeroVector,VisualLossStart=FVector::ZeroVector,VisualLossEnd=FVector::ZeroVector;
    bool bVisualIntentInitialized=false,bVisualLossWasActive=false,bVisualLossStartValid=false,bVisualLossEndValid=false;
    FString AutoRows;
    // Presentation/measurement only, independent from movement state.
    double RootNearSince=-1., DisplayNearSince=-1., RootLastSample=-1., DisplayLastSample=-1.;
    bool bRootSynchronized=false,bDisplaySynchronized=false;
    void ObserveSynchronization(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP,double Now);
    TWeakObjectPtr<ALocalRubberbandMoverPawn> AutoServer;

    void Schedule(double Now) { NextDecision=Now+Random.FRandRange(3.f,7.f); }
#endif
};
