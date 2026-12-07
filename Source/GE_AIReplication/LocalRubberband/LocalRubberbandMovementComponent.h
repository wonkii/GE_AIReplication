#pragma once
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "LocalRubberbandMovementComponent.generated.h"
// Asset compatibility only; ordinary native CMC behavior, no experiment or mitigation.
UCLASS()
class GE_AIREPLICATION_API ULocalRubberbandMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()
};
