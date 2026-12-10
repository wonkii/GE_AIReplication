// Copyright Epic Games, Inc. All Rights Reserved.

#include "GE_AIReplicationGameMode.h"
#include "LanSessionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AGE_AIReplicationGameMode::AGE_AIReplicationGameMode()
{
	// stub
}

FString AGE_AIReplicationGameMode::InitNewPlayer(APlayerController* NewPlayerController,
	const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
#if !UE_BUILD_SHIPPING
	if (Error.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("SprintPackaged")))
	{
		const FString Participant = UGameplayStatics::ParseOption(Options, TEXT("SprintParticipant"));
		// The listen host still creates a local controller even when it never enters play.
		if (Participant.IsEmpty()) { return Error; }
		if (Participant != TEXT("owner") && Participant != TEXT("observer")) { return TEXT("Invalid sprint trial participant."); }
		const FName Tag(*FString::Printf(TEXT("SprintParticipant.%s"), *Participant));
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (const auto* Controller = It->Get(); Controller && Controller->ActorHasTag(Tag))
			{
				return TEXT("Sprint trial participant already connected.");
			}
		}
		NewPlayerController->Tags.Add(Tag);
	}
#endif
	return Error;
}

void AGE_AIReplicationGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	// Keep the packaged Host out of gameplay until the explicit connect button.
	// Remote players have already pressed connect before reaching this world.
	if (GetWorld()->WorldType == EWorldType::Game && NewPlayer && NewPlayer->IsLocalController())
	{
		const ULanSessionSubsystem* LAN = GetGameInstance()->GetSubsystem<ULanSessionSubsystem>();
		if (LAN && !LAN->HasEnteredGame()) return;
	}
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
}
