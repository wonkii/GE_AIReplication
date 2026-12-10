#pragma once

#include "CoreMinimal.h"
#include "Engine/NetDriver.h"

class ASprintTrialCharacter;
class FJsonObject;

namespace SprintTapCompare
{
	struct FCell
	{
		int32 Block;
		int32 Order;
		FString Profile;
		FString Variant;
	};

	constexpr double MainSeconds = 8.;
	constexpr double WarmupSeconds = 2.;
	constexpr double TotalSeconds = 18.;
	constexpr double LargeCm = 10.;
	constexpr double ForwardSeconds = 6.;
	constexpr double TapSeconds = .1;
	inline FVector StartFoot() { return FVector(-30., 2420., 2.); }
	inline FRotator Heading() { return FRotator(0., 85.975, 0.); }

	TArray<FCell> Plan(int32 Blocks);
	FPacketSimulationSettings Network(const FString& Profile);
	bool ApplyNetwork(UNetDriver& Driver, const FPacketSimulationSettings& Settings, FJsonObject& OutActual);
	double CourseLength(const ASprintTrialCharacter& Character);
	bool IsCourseClear(const ASprintTrialCharacter& Character, const FVector& Forward, FString& Error);
}
