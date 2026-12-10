#include "ObserverSmoothingCharacter.h"
#include "Research/ObserverSmoothing/Experiments/ObserverSmoothingInputScriptComponent.h"
#include "Research/StateSync/Movement/ObservedPlayerMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

AObserverSmoothingCharacter::AObserverSmoothingCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Use the parent's A-capable CMC; its base provides C. Keep C-only default input behavior.
	if (auto* Movement = Cast<UObserverSmoothingMovementComponent>(GetCharacterMovement()))
	{
		Movement->bObserverResearchEnabled = true;
	}
#if !UE_BUILD_SHIPPING
	if (auto* Movement = Cast<UObservedPlayerMovementComponent>(GetCharacterMovement()))
	{
		Movement->SetManualSprintMode(EManualSprintMode::Off, 0);
	}
#endif
	InputScript = CreateDefaultSubobject<UObserverSmoothingInputScriptComponent>(TEXT("InputScript"));
	// Replicate the server move timestamp even while the server uses Exponential smoothing.
	// Linear smoothing on clients needs it (otherwise it completes instantly = no smoothing),
	// and the recorder/adaptive smoothing use it as the received state's server time.
	GetCharacterMovement()->bNetworkAlwaysReplicateTransformUpdateTimestamp = true;
}
