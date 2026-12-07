#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "MoverSimulationTypes.h"
#include "TxRecoveryState.h"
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
    const TCHAR* GetRecoveryLabel() const;
    bool IsRecoveryIdle() const { return Recovery.phase == TxRecovery::Phase::Normal; }
    // Demo camera presets: 1/2/3 = near/mid/far.
    bool SetDemoCameraPreset(int32 Preset);
    bool IsComparisonReady() const { return bReady; }
#if WITH_EDITOR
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
#if WITH_EDITOR
    bool bTestInput=false;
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
