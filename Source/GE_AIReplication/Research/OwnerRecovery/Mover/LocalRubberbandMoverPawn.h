#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "MoverSimulationTypes.h"
#include "MoveLibrary/MovementUtilsTypes.h"
#include "Research/OwnerRecovery/Core/TxRecoveryState.h"
#include "Research/Integration/Mover/ABCIntegrationCore.h"
#include "Research/OwnerRecovery/MovementRecovery/TxAmrTypes.h"
#include "LocalRubberbandMoverPawn.generated.h"

class UCapsuleComponent;
class USceneComponent;
class USkeletalMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UCharacterMoverComponent;
class UInputAction;
class UCommonLegacyMovementSettings;
struct FInputActionValue;

// Diagnostic server sample. It is not an NP sync state or a client position.
USTRUCT()
struct FABCObserverSample
{
    GENERATED_BODY()
    UPROPERTY() float ServerStamp=0.f;
    UPROPERTY() uint32 Sequence=0;
    UPROPERTY() bool bWalk=false;
    UPROPERTY() bool bHasWalkState=false;
    UPROPERTY() float IntentMagnitude=0.f;
};

// A project-owned TX recovery pawn. Mover/NetworkPrediction own movement, not this actor's Tick.
UCLASS()
class GE_AIREPLICATION_API ALocalRubberbandMoverPawn : public APawn, public IMoverInputProducerInterface
{
    GENERATED_BODY()
public:
    ALocalRubberbandMoverPawn();
    virtual void PostInitializeComponents() override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& InputCmdResult) override;
    virtual FVector GetVelocity() const override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    USceneComponent* GetNativeVisualAnchor() const;
    USceneComponent* GetDisplayAnchor() const;
    FVector GetVisualBaseLocation() const { return VisualBaseLocation; }
    FQuat GetVisualBaseRotation() const { return VisualBaseRotation; }
    USkeletalMeshComponent* GetDemoMesh() const { return Mesh.Get(); }
    const TCHAR* GetRecoveryLabel() const;
    bool IsRecoveryIdle() const { return Recovery.phase == TxRecovery::Phase::Normal; }
    // Demo camera presets: 1/2/3 = near/mid/far.
    bool SetDemoCameraPreset(int32 Preset);
    bool IsComparisonReady() const { return bReady; }
    bool IsAmrEnabled() const { return (AmrGeneration&1u)!=0; }
    bool IsAmrBusy() const { return AmrResult.Status==ETxAmrStatus::AwaitingHistory || AmrResult.Status==ETxAmrStatus::Queued; }
    const FTxAmrResult& GetAmrResult() const { return AmrResult; }
    static const TCHAR* AmrStatusLabel(ETxAmrStatus Status);
    void SetAmrDemoEnabled(bool bEnable); // authority only; explicitly armed by editor demo
    bool IsABCIntegration() const { return bABCIntegration; }
    const FABCObserverSample& GetABCSample() const { return ABCSample; }
    bool IsABCWalkRequested() const;
    float GetABCJitter() const { return ABCJitter; }
    float GetABCSmoothTime() const;
    bool IsABCSampleFresh() const;
    int32 GetABCObserverMode() const { return ABCObserverMode; }
    bool IsABCObserverFilterApplied() const { return bABCVisualOverride; }
    void UpdateABCObserverPresentation(float Dt);
    void SetABCObserverMode(int32 Mode);
#if WITH_EDITOR
    void EnableABCIntegration(); // server, before possession; no runtime RPC
#endif

#if WITH_EDITOR
    void UseNativeWhenAmrOff(bool bEnable) { bNativeWhenAmrOff=bEnable; }
    void EnableTxTest(bool bEnable) { bTestInput=bEnable; }
    void SetTxTestIntent(FVector Intent) { TestIntent=Intent; }
    uint32 GetTxProduced() const { return ProducedInputSequence; }
    uint32 GetTxConsumed() const { return ConsumedInputSequence; }
    bool GetTxIsolated() const { return bIsolated; }
    bool GetTxFallback() const { return bSafetyFallback; }
    float GetTxMaxSpeed() const;
    FString TxTickRows;
#endif
private:
    UPROPERTY(Replicated) bool bABCIntegration=false;
    UPROPERTY(ReplicatedUsing=OnRep_ABCSample) FABCObserverSample ABCSample;
    FABCObserverSample ABCLatestInput; // server-only, copied at sample cadence
    UFUNCTION() void OnRep_ABCSample();
    void ObserveABCInput(const FMoverInputCmdContext& Cmd);
    void PublishABCSample();
    ABCIntegration::Filter ABCFilter;
    double ABCLastArrival=-1., ABCNextSample=0.;
    float ABCLastStamp=-1.f, ABCJitter=0.f, ABCGap=0.f;
    int32 ABCObserverMode=2; // 0 native, 1 fixed, 2 adaptive
    bool bABCVisualOverride=false;
#if WITH_EDITOR
    bool bTestInput=false, bNativeWhenAmrOff=false;
    FVector DemoCameraDisplayOffset=FVector::ZeroVector;
    FVector TestIntent=FVector::ZeroVector;
#endif
    void UpdateRecoveryPresentation(float DeltaSeconds);
    FVector GetMoveIntent() const;
    void FollowNativePresentation(const FVector& Native, const FVector& Velocity);
    bool IsDisplayPositionSafe(const FVector& Candidate, const FVector& NativeBase) const;
    void Move(const FInputActionValue& Value);
    void StopMove(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void JumpPressed(const FInputActionValue& Value);
    void JumpReleased(const FInputActionValue& Value);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> NativeVisualAnchor;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> MitigationVisualAnchor;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> CameraFollowAnchor;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> CameraBoom;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> FollowCamera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCharacterMoverComponent> Mover;
    UPROPERTY(Transient) TObjectPtr<UCommonLegacyMovementSettings> Settings;
    UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
    UPROPERTY(Transient) TObjectPtr<UInputAction> LookAction;
    UPROPERTY(Transient) TObjectPtr<UInputAction> MouseLookAction;
    UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
    int32 DemoCameraPreset=0;
    UFUNCTION() void ObserveServerInput(const FMoverTimeStep& Step, const FMoverInputCmdContext& Cmd);
    UPROPERTY(Replicated) uint32 ConsumedInputSequence=0;
    UPROPERTY(Replicated) uint32 AmrGeneration=0;
    UPROPERTY(Replicated) FTxAmrResult AmrResult;
    UFUNCTION(Server, Unreliable) void ServerSubmitAmrHistory(uint32 Generation,uint32 FirstSequence,const TArray<uint8>& Packed);
    void RecordAmrInput(uint32 Sequence,const FVector& Intent,bool bJump);
    void SendAmrHistory();
    void ObserveAmrFrame(const FMoverTimeStep& Step,const FMoverInputCmdContext& Cmd);
    void TryAmrRecovery(const FTxAmrFrame& Current);
    void BindAmrMovement();
    UFUNCTION() void ProcessAmrMovement(const FMoverTickStartData& StartState,const FMoverTimeStep& Step,FProposedMove& Proposed);
    void AdvanceAmrDebt(const FTxAmrFrame& Current);
    void UpdateAmrPreview(const FTxAmrFrame& Current);
    TArray<FVector> AmrDebt;
    FVector AmrPendingStart=FVector::ZeroVector,AmrPendingLive=FVector::ZeroVector,AmrPendingVelocity=FVector::ZeroVector;
    double AmrPendingDt=0.;
    int32 AmrPendingFrame=INDEX_NONE,AmrProgressStart=0;
    bool bAmrHookBound=false;
    FVector AmrClientPlanVelocity=FVector::ZeroVector;
public:
    FVector GetAmrClientPlanVelocity() const { return AmrClientPlanVelocity; }
private:
    void FinishAmr(ETxAmrStatus Status);
    bool IsAmrSegmentSafe(const FVector& From,const FVector& To);
    const FTxAmrFrame* FindAmrFrame(int32 Frame) const;
    const FTxAmrSample* FindAmrSample(uint32 Sequence) const;
    TArray<FTxAmrSample> AmrClientHistory,AmrReceivedHistory;
    TArray<FTxAmrFrame> AmrLedger;
    TxAmr::Plan AmrPlan;
    uint32 AmrClientGeneration=0,AmrAnchorSequence=0,AmrFreshSequence=0,AmrEpisodeAck=0;
    int32 AmrAnchorFrame=0,AmrFreshFrame=0,AmrCloseFrame=0;
    double AmrLastSend=-100.,AmrLastReceive=-100.,AmrSendUntil=0.;
    bool bAmrLongWait=false;

    uint32 ProducedInputSequence=0;
    TxRecovery::State Recovery;
    FVector VisualBaseLocation=FVector::ZeroVector;
    FQuat VisualBaseRotation=FQuat::Identity;
    FVector DisplayPosition=FVector::ZeroVector, DisplayVelocity=FVector::ZeroVector;
    float DisplayYaw=0.f;
    double PhaseStartTime=0.;
    bool bPresentationInitialized=false, bIsolated=false, bSafetyFallback=false;
    FVector2D MoveAxes=FVector2D::ZeroVector;
    bool bSpeedAxisX=false;
    bool bJumpHeld=false, bJumpEdge=false, bReady=false;
};
