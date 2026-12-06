#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "MoverSimulationTypes.h"
#include "Mitigation/RavsCameraCore.h"
#include "LocalRubberbandMoverPawn.generated.h"

class UCapsuleComponent;
class USceneComponent;
class URollbackAdaptiveSmoothingComponent;
class USkeletalMeshComponent;
class USpringArmComponent;
class UCameraComponent;
class UCharacterMoverComponent;
class UInputAction;
class UCommonLegacyMovementSettings;
struct FInputActionValue;

// A project-owned comparison pawn. Mover/NetworkPrediction own movement, not this actor's Tick.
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
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    const RavsCamera::Output& GetCameraRavsOutput() const { return CameraRavs.out; }
    const RavsCamera::Core& GetCameraRavsCore() const { return CameraRavs; }
    bool WasRavsCameraEligible() const { return bRavsCameraEligible; }
    FVector GetRavsBaseCamera() const { return RavsBaseCamera; }
    bool WasRavsCameraBlocked() const { return bRavsCameraBlocked; }
    bool HasRavsCameraSample() const { return bRavsCameraSample; }
    uint64 GetRavsBaseCameraFrame() const { return RavsBaseCameraFrame; }
    // Local input producer only; never sets server inputs or transforms.
    void SetResearchIntent(bool bEnabled, const FVector& Intent) { bResearchIntent=bEnabled; ResearchIntent=Intent; }
    void ConfigureRavs(int32 Mode);
    URollbackAdaptiveSmoothingComponent* GetRavs() const;
    USceneComponent* GetNativeVisualAnchor() const;
    bool SetDiagnosticCameraFollow(bool bFollow);
    // Manual demo only: 0 restores the exact original camera, 1/2/3 = near/mid/far.
    bool SetDemoCameraPreset(int32 Preset);
    bool IsComparisonReady() const { return bReady; }
    const UCommonLegacyMovementSettings* GetComparisonSettings() const { return Settings; }
private:
    void Move(const FInputActionValue& Value);
    void StopMove(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void JumpPressed(const FInputActionValue& Value);
    void JumpReleased(const FInputActionValue& Value);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> NativeVisualAnchor;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> MitigationVisualAnchor;
    UPROPERTY(VisibleAnywhere) TObjectPtr<URollbackAdaptiveSmoothingComponent> RavsComponent;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> CameraBoom;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> FollowCamera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCharacterMoverComponent> Mover;
    UPROPERTY(Transient) TObjectPtr<UCommonLegacyMovementSettings> Settings;
    UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
UPROPERTY(Transient) TObjectPtr<UInputAction> LookAction;
UPROPERTY(Transient) TObjectPtr<UInputAction> MouseLookAction;
UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
    struct FDemoCameraBackup
    {
        FTransform ArmTransform, CameraTransform;
        FVector SocketOffset, TargetOffset;
        float ArmLength=0.f, FOV=0.f;
        bool bArmControl=false, bCameraControl=false, bPitch=false, bYaw=false, bRoll=false;
    } DemoCameraBackup;
    int32 DemoCameraPreset=0;
    RavsCamera::Core CameraRavs;
    FVector RavsBaseCamera=FVector::ZeroVector;
    uint64 CameraRavsFrame=~uint64(0), RavsBaseCameraFrame=0;
    bool bRavsCameraBlocked=false, bRavsCameraSample=false, bRavsCameraEligible=false;
    bool bResearchIntent=false;
    FVector ResearchIntent=FVector::ZeroVector;
    FVector2D MoveAxes=FVector2D::ZeroVector;
    bool bSpeedAxisX=false;
    bool bJumpHeld=false, bJumpEdge=false, bReady=false;
};
