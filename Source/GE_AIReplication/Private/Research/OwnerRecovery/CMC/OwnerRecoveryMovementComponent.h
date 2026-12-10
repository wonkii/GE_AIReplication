#pragma once
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "OwnerRecoveryMovementComponent.generated.h"
// Asset compatibility only; ordinary native CMC behavior, no experiment or mitigation.
UCLASS()
class GE_AIREPLICATION_API UOwnerRecoveryMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()
};
