#include "SprintTapCompare.h"

#include "Research/StateSync/Movement/SprintTrialCharacter.h"
#include "Research/StateSync/Movement/SprintTrialInput.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

namespace SprintTapCompare
{
	TArray<FCell> Plan(int32 Blocks)
	{
		const TCHAR* Profiles[] = {TEXT("OwnerUp"), TEXT("Fixed150"), TEXT("Jitter200Loss0"), TEXT("Jitter200Loss10")};
		const TCHAR* Variants[] = {TEXT("SeparateRpc"), TEXT("MoveData"), TEXT("MoveDataBit")};
		const int32 Permutations[][3] = {{0,1,2}, {1,2,0}, {2,0,1}, {0,2,1}, {2,1,0}, {1,0,2}};
		TArray<FCell> Cells;
		if (Blocks != 1 && Blocks != 6) { return Cells; }
		for (int32 Block = 0; Block < Blocks; ++Block)
		{
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Profiles); ++Index)
			{
				const int32 Profile = (Index + Block) % UE_ARRAY_COUNT(Profiles);
				for (const int32 Variant : Permutations[(Block + Profile) % UE_ARRAY_COUNT(Permutations)])
				{
					Cells.Add({Block + 1, Cells.Num() + 1, Profiles[Profile], Variants[Variant]});
				}
			}
		}
		return Cells;
	}

	FPacketSimulationSettings Network(const FString& Profile)
	{
		if (Profile == TEXT("Jitter200Loss10")) { return SprintTrialInput::OwnerEmulation(200, 10); }
		if (Profile == TEXT("Jitter200Loss0")) { return SprintTrialInput::OwnerEmulation(200, 0); }
		FPacketSimulationSettings Result;
		if (Profile == TEXT("OwnerUp"))
		{
			Result.PktLagMin = 50;
			Result.PktLagMax = 150;
			Result.PktLoss = 5;
		}
		else if (Profile == TEXT("Fixed150"))
		{
			Result.PktLagMin = Result.PktLagMax = 150;
			Result.PktIncomingLagMin = Result.PktIncomingLagMax = 50;
		}
		return Result;
	}

	bool ApplyNetwork(UNetDriver& Driver, const FPacketSimulationSettings& Settings, FJsonObject& OutActual)
	{
#if DO_ENABLE_NET_TEST
		Driver.SetPacketSimulationSettings(Settings);
		const auto& Applied = Driver.PacketSimulationSettings;
		const auto Read = [&](const TCHAR* Name, int32 FPacketSimulationSettings::* Field)
		{
			OutActual.SetNumberField(Name, Applied.*Field);
			return Applied.*Field == Settings.*Field;
		};
		bool bMatch = true;
		// Evaluate every field so a failed readback still leaves a complete diagnostic.
		bMatch &= Read(TEXT("UpMinMs"), &FPacketSimulationSettings::PktLagMin);
		bMatch &= Read(TEXT("UpMaxMs"), &FPacketSimulationSettings::PktLagMax);
		bMatch &= Read(TEXT("UpLossPct"), &FPacketSimulationSettings::PktLoss);
		bMatch &= Read(TEXT("DownMinMs"), &FPacketSimulationSettings::PktIncomingLagMin);
		bMatch &= Read(TEXT("DownMaxMs"), &FPacketSimulationSettings::PktIncomingLagMax);
		bMatch &= Read(TEXT("DownLossPct"), &FPacketSimulationSettings::PktIncomingLoss);
		bMatch &= Read(TEXT("PktJitter"), &FPacketSimulationSettings::PktJitter);
		bMatch &= Read(TEXT("PktLagVariance"), &FPacketSimulationSettings::PktLagVariance);
		bMatch &= Read(TEXT("PktLag"), &FPacketSimulationSettings::PktLag);
		bMatch &= Read(TEXT("PktOrder"), &FPacketSimulationSettings::PktOrder);
		bMatch &= Read(TEXT("PktDup"), &FPacketSimulationSettings::PktDup);
		bMatch &= Read(TEXT("PktLossMinSize"), &FPacketSimulationSettings::PktLossMinSize);
		bMatch &= Read(TEXT("PktLossMaxSize"), &FPacketSimulationSettings::PktLossMaxSize);
		bMatch &= Read(TEXT("PktFrameDelay"), &FPacketSimulationSettings::PktFrameDelay);
		bMatch &= Read(TEXT("PktIncomingFrameDelay"), &FPacketSimulationSettings::PktIncomingFrameDelay);
		bMatch &= Read(TEXT("PktBufferBloatInMS"), &FPacketSimulationSettings::PktBufferBloatInMS);
		bMatch &= Read(TEXT("PktIncomingBufferBloatInMS"), &FPacketSimulationSettings::PktIncomingBufferBloatInMS);
		return bMatch;
#else
		return false;
#endif
	}

	double CourseLength(const ASprintTrialCharacter& Character)
	{
		const double Walk = USprintTrialPolicy::WalkSpeed;
		const double Run = USprintTrialPolicy::RunSpeed;
		const double Brake = Character.GetCharacterMovement()->BrakingDecelerationWalking;
		const double BrakeRoom = Brake > 0. ? FMath::Min(Walk * Walk / (2. * Brake), Walk * (MainSeconds - ForwardSeconds))
			: Walk * (MainSeconds - ForwardSeconds);
		return Walk * (ForwardSeconds - TapSeconds) + Run * TapSeconds + BrakeRoom;
	}

	bool IsCourseClear(const ASprintTrialCharacter& Character, const FVector& Forward, FString& Error)
	{
		const auto* Capsule = Character.GetCapsuleComponent();
		const FVector Start = Capsule->GetComponentLocation();
		const FVector End = Start + Forward * CourseLength(Character);
		const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const float Radius = Capsule->GetScaledCapsuleRadius();
		const auto Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight - 2.);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(TapCompareRoute), false, &Character);
		FCollisionResponseParams Response;
		Capsule->InitSweepCollisionParams(Query, Response);
		FHitResult Obstacle;
		if (Character.GetWorld()->SweepSingleByChannel(Obstacle, Start, End, Capsule->GetComponentQuat(),
			Capsule->GetCollisionObjectType(), Shape, Query, Response))
		{
			Error = FString::Printf(TEXT("TapCompare course blocked %.1f cm from start at %s by %s."),
				Obstacle.Distance, *Obstacle.ImpactPoint.ToString(), *GetPathNameSafe(Obstacle.GetComponent()));
			return false;
		}
		constexpr int32 Segments = 8;
		constexpr float MaxFloorGapCm = 20.f;
		for (int32 Segment = 0; Segment <= Segments; ++Segment)
		{
			const FVector Point = FMath::Lerp(Start, End, double(Segment) / Segments);
			FFindFloorResult Floor;
			// Use the character's capsule and blocking responses, including walkable WorldDynamic floors.
			Character.GetCharacterMovement()->ComputeFloorDist(Point, MaxFloorGapCm, MaxFloorGapCm, Floor, Radius);
			if (!Floor.IsWalkableFloor())
			{
				const auto& Hit = Floor.HitResult;
				Error = FString::Printf(TEXT("TapCompare floor check failed at sample %d/%d, capsule center %s (max gap %.0f cm). ")
					TEXT("Blocking hit=%d, penetrating=%d, normal Z=%.3f, component=%s."),
					Segment, Segments, *Point.ToString(), MaxFloorGapCm, Hit.bBlockingHit, Hit.bStartPenetrating,
					Hit.ImpactNormal.Z, *GetPathNameSafe(Hit.GetComponent()));
				return false;
			}
		}
		return true;
	}
}
