#pragma once
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LocalRubberbandMovementComponent.generated.h"
struct FMovementBaseInterfaceData;
/** Native correction probe; optional PIE-only visual A/B prototype. */
UCLASS()
class GE_AIREPLICATION_API ULocalRubberbandMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    void ToggleDemoMitigation();
    void SetComparisonMitigation(bool bEnabled);
    int32 GetDemoCorrectionCount() const { return DemoCorrectionCount; }
    float GetDemoLastShift() const { return DemoLastShift; }
    float GetDemoVisualOffset() const { return DemoVisualOffset.Size(); }
    void ToggleDemoFaults();
    void DisableDemoForRecording();
    void ResetObservation() { FirstEvent = LastEvent = 0; }
protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData,
        float TimeStamp, FVector NewLocation, FVector NewVelocity,
        FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName,
        bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection) override;
    virtual bool ClientUpdatePositionAfterServerUpdate() override;
private:
    bool IsDemoPawn() const;
    void RemoveDemoVisualOffset();
    void ApplyDemoVisualOffset();
    void CompleteDemoCorrection();
    void TickDemo(float DeltaTime);
    bool TryDemoFault();
    bool bDemoMitigation = false, bDemoFaults = true, bDemoPending = false;
    bool bDemoTickOrderSet = false;
    FVector DemoBeforeCorrection = FVector::ZeroVector;
    FVector DemoVisualOffset = FVector::ZeroVector;
    FVector DemoAppliedMeshOffset = FVector::ZeroVector;
    FVector DemoAppliedCameraOffset = FVector::ZeroVector;
    float DemoFaultClock = 0.f;
    float DemoDecaySpeed = 0.f;
    float DemoLastShift = 0.f;
    int32 DemoCorrectionCount = 0, DemoFaultCount = 0;
    int32 FirstEvent = 0, LastEvent = 0;
    FVector BeforeFirst = FVector::ZeroVector;
};
