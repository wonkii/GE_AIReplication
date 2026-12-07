#pragma once
#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/NetDriver.h"
#include "LocalRubberbandComparisonSubsystem.generated.h"

class ALocalRubberbandMoverPawn;
class APlayerController;
class APawn;
class UInputMappingContext;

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
    bool SpawnMover(APlayerController* PC);
    void OnPostActorTick(UWorld* World,ELevelTick TickType,float DeltaSeconds);
    void DrawTrails(ALocalRubberbandMoverPawn* Pawn,APawn* Server,double Now);
    FDelegateHandle PostTickHandle;
    TWeakObjectPtr<UNetDriver> BurstDriver;
    FPacketSimulationSettings OriginalSettings;
    TWeakObjectPtr<ALocalRubberbandMoverPawn> DemoPawn;
    TWeakObjectPtr<APawn> TrailServer;
    TMap<TWeakObjectPtr<const UInputMappingContext>,int32> SavedContexts;
    struct FTrailPoint { double Time; FVector Position; };
    TArray<FTrailPoint> Trails[4];
    FRandomStream Random;
    double BurstEnd=0.,NextDecision=0.,SpawnDeadline=0.;
    bool bBurst=false,bSpawned=false,bMappingsRestored=false,bReady=false,bFailed=false,bPrevC=false;
    int32 CameraPreset=2;
    bool StartAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP);
    void TickAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP, UNetDriver* Driver, double Now);
    void FinishAutoCase(const TCHAR* Reason);
    void SampleAutoCase(ALocalRubberbandMoverPawn* P, ALocalRubberbandMoverPawn* SP, double Now, float Dt);
    bool bAutoStarted=false, bAutoLossStarted=false, bAutoLossEnded=false;
    double AutoStart=0., AutoLossStart=-1., AutoLossEnd=-1., AutoWallFace=0., AutoRadius=0.;
    FVector AutoIntent=FVector::ZeroVector;
    FString AutoRows;
    TWeakObjectPtr<ALocalRubberbandMoverPawn> AutoServer;

    void Schedule(double Now) { NextDecision=Now+Random.FRandRange(3.f,7.f); }
#endif
};
