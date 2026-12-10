#include "LocalRubberbandCharacter.h"
#include "Research/OwnerRecovery/Experiments/LocalRubberbandInputScriptComponent.h"
#include "LocalRubberbandMovementComponent.h"
// Existing BP assets reference these native subobject classes. Preserve their identity only.
ALocalRubberbandCharacter::ALocalRubberbandCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<ULocalRubberbandMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    InputScript=CreateDefaultSubobject<ULocalRubberbandInputScriptComponent>(TEXT("InputScript"));
}
