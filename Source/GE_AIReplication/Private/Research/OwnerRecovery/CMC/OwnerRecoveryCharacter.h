#pragma once
#include "CoreMinimal.h"
#include "Gameplay/Framework/GE_AIReplicationCharacter.h"
#include "OwnerRecoveryCharacter.generated.h"
class UOwnerRecoveryInputScriptComponent;
UCLASS(abstract)
class GE_AIREPLICATION_API AOwnerRecoveryCharacter : public AGE_AIReplicationCharacter
{
    GENERATED_BODY()
public:
    AOwnerRecoveryCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OwnerRecovery")
    TObjectPtr<UOwnerRecoveryInputScriptComponent> InputScript;
};
