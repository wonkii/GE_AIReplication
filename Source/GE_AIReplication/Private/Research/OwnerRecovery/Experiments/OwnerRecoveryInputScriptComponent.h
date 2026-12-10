#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OwnerRecoveryInputScriptComponent.generated.h"

UENUM(BlueprintType)
enum class EOwnerRecoveryStepType : uint8
{
	/** Hold movement input towards a fixed world yaw. Scale 0 means "release input" (sudden stop). */
	Move,
	/** Same as Move, and press jump when the step starts. */
	JumpMove,
	/** Walk back to the script origin; ends early within ArriveRadius. Closes the loop so runs do not drift. */
	ReturnHome
};

USTRUCT(BlueprintType)
struct FOwnerRecoveryScriptStep
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EOwnerRecoveryStepType Type = EOwnerRecoveryStepType::Move;
	/** World yaw in degrees (0 = +X). Ignored by ReturnHome. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float YawDegrees = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) float InputScale = 1.f;
	/** Seconds. For ReturnHome this is the maximum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float Duration = 1.f;
};

/** Asset compatibility only. Historical script execution is retired. */
UCLASS(ClassGroup=(OwnerRecovery), meta=(BlueprintSpawnableComponent))
class GE_AIREPLICATION_API UOwnerRecoveryInputScriptComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UOwnerRecoveryInputScriptComponent();

	/** Serialized legacy fields only; no scripts are executed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OwnerRecovery")
	TArray<FOwnerRecoveryScriptStep> Steps;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OwnerRecovery", meta=(ClampMin="1"))
	int32 Loops = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OwnerRecovery", meta=(ClampMin="10"))
	float ArriveRadius = 60.f;

	UFUNCTION(BlueprintCallable, Category="OwnerRecovery") bool StartScript(int32 LoopCount = 0) { return false; }
	UFUNCTION(BlueprintCallable, Category="OwnerRecovery") void StopScript(FName Reason = NAME_None) {}
	UFUNCTION(BlueprintPure, Category="OwnerRecovery") bool IsRunning() const { return false; }

};
