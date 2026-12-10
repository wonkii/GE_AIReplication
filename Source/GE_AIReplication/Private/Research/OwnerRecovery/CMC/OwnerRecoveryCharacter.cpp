#include "OwnerRecoveryCharacter.h"
#include "Research/OwnerRecovery/Experiments/OwnerRecoveryInputScriptComponent.h"
#include "OwnerRecoveryMovementComponent.h"
// Existing BP assets reference these native subobject classes. Preserve their identity only.
AOwnerRecoveryCharacter::AOwnerRecoveryCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<UOwnerRecoveryMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    InputScript=CreateDefaultSubobject<UOwnerRecoveryInputScriptComponent>(TEXT("InputScript"));
}
