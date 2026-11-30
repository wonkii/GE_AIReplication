#include "LocalRubberbandCharacter.h"
#include "LocalRubberbandInputScriptComponent.h"
#include "LocalRubberbandMovementComponent.h"
#include "LocalRubberbandManual.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Engine/NetDriver.h"
ALocalRubberbandCharacter::ALocalRubberbandCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer.SetDefaultSubobjectClass<ULocalRubberbandMovementComponent>(ACharacter::CharacterMovementComponentName))
{
    InputScript = CreateDefaultSubobject<ULocalRubberbandInputScriptComponent>(TEXT("InputScript"));
    GetCharacterMovement()->bNetworkAlwaysReplicateTransformUpdateTimestamp = true;
}

void ALocalRubberbandCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
#if WITH_EDITOR && DO_ENABLE_NET_TEST
    if (PlayerInputComponent && GetNetMode()==NM_Client && LocalRubberbandManual::IsManualMap(GetWorld()))
    {
        PlayerInputComponent->BindKey(EKeys::M,IE_Pressed,this,&ALocalRubberbandCharacter::DemoToggleMitigation);
        PlayerInputComponent->BindKey(EKeys::R,IE_Pressed,this,&ALocalRubberbandCharacter::DemoToggleFaults);
        PlayerInputComponent->BindKey(EKeys::Six,IE_Pressed,this,&ALocalRubberbandCharacter::ManualStart);
        PlayerInputComponent->BindKey(EKeys::Seven,IE_Pressed,this,&ALocalRubberbandCharacter::ManualInject);
        PlayerInputComponent->BindKey(EKeys::Eight,IE_Pressed,this,&ALocalRubberbandCharacter::ManualBurst);
        PlayerInputComponent->BindKey(EKeys::Nine,IE_Pressed,this,&ALocalRubberbandCharacter::ManualStop);
    }
#endif
}
void ALocalRubberbandCharacter::ManualStart() { LocalRubberbandManual::Start(GetWorld(),{}); }
void ALocalRubberbandCharacter::ManualInject() { LocalRubberbandManual::Inject(GetWorld(),200.f); }
void ALocalRubberbandCharacter::ManualBurst() { LocalRubberbandManual::Burst(GetWorld(),1000); }
void ALocalRubberbandCharacter::ManualStop() { LocalRubberbandManual::Stop(GetWorld()); }

void ALocalRubberbandCharacter::DemoToggleMitigation()
{
    if (auto* M=Cast<ULocalRubberbandMovementComponent>(GetCharacterMovement())) M->ToggleDemoMitigation();
}
void ALocalRubberbandCharacter::DemoToggleFaults()
{
    if (auto* M=Cast<ULocalRubberbandMovementComponent>(GetCharacterMovement())) M->ToggleDemoFaults();
}
