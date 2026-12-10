#pragma once
#include "CoreMinimal.h"
#include "Gameplay/Framework/GE_AIReplicationCharacter.h"
#include "ObserverSmoothingCharacter.generated.h"

class UObserverSmoothingInputScriptComponent;

/**
 * Player character for the rubber-banding mitigation (B) experiments.
 * Same as the template character, plus a recording movement component and a scripted input player.
 * Create a Blueprint child (or reparent a copy of BP_ThirdPersonCharacter) to use it.
 */
UCLASS(abstract)
class GE_AIREPLICATION_API AObserverSmoothingCharacter : public AGE_AIReplicationCharacter
{
	GENERATED_BODY()
public:
	AObserverSmoothingCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="ObserverSmoothing")
	TObjectPtr<UObserverSmoothingInputScriptComponent> InputScript;
};
