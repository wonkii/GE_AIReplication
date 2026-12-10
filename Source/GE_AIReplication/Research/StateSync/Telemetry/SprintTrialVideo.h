#pragma once

#include "CoreMinimal.h"

#if DO_ENABLE_NET_TEST

class ACameraActor;
class APlayerController;
class ASprintTrialCharacter;

namespace SprintTrialVideo
{
	constexpr float SprintStart = 3.f;
	constexpr float SprintEnd = 6.f;
	constexpr float StopStart = 8.f;
	constexpr float Duration = 10.f;

	int32 PhaseAt(double Seconds);
	const TCHAR* PhaseName(int32 Phase);
	ACameraActor* PlaceCamera(APlayerController& Viewer, const ASprintTrialCharacter& Subject,
		const FVector& Forward, FString& Error, bool bTapCompare = false);
	void DrawPositions(const ASprintTrialCharacter& Local, const ASprintTrialCharacter& Server, const ASprintTrialCharacter* CorrectionOwner);
	void DrawLocalPositions(const ASprintTrialCharacter& Local, const ASprintTrialCharacter* CorrectionOwner);
}

#endif
