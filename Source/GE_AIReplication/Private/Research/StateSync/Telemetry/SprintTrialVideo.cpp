#include "SprintTrialVideo.h"

#if DO_ENABLE_NET_TEST

#include "Research/StateSync/Movement/SprintTrialCharacter.h"
#include "Research/StateSync/Experiments/SprintTapCompare.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"

namespace SprintTrialVideo
{
	int32 PhaseAt(double Seconds)
	{
		if (Seconds < SprintStart) { return 0; }
		if (Seconds < SprintEnd) { return 1; }
		return Seconds < StopStart ? 2 : 3;
	}

	const TCHAR* PhaseName(int32 Phase)
	{
		const TCHAR* Names[] = {TEXT("Walk 1"), TEXT("Sprint"), TEXT("Walk 2"), TEXT("Stop")};
		return Phase >= 0 && Phase < UE_ARRAY_COUNT(Names) ? Names[Phase] : TEXT("Ready");
	}

	ACameraActor* PlaceCamera(APlayerController& Viewer, const ASprintTrialCharacter& Subject,
		const FVector& Forward, FString& Error, bool bTapCompare)
	{
		const ULocalPlayer* Player = Viewer.GetLocalPlayer();
		FVector2D Size = FVector2D::ZeroVector;
		if (Player && Player->ViewportClient) { Player->ViewportClient->GetViewportSize(Size); }
		if (Size.X <= 0. || Size.Y <= 0.)
		{
			Error = TEXT("Resize the observer PIE window and make sure its viewport is visible.");
			return nullptr;
		}

		constexpr double Fov = 65.;
		constexpr double HorizontalFill = .9;
		constexpr double VerticalFill = .8;
		const auto* Capsule = Subject.GetCapsuleComponent();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const double WalkSpeed = USprintTrialPolicy::WalkSpeed;
		const double RunSpeed = USprintTrialPolicy::RunSpeed;
		const double SprintSeconds = SprintEnd - SprintStart;
		const double CourseLength = (StopStart - SprintSeconds) * WalkSpeed + SprintSeconds * RunSpeed;
		const double Braking = Subject.GetCharacterMovement()->BrakingDecelerationWalking;
		const double BrakingRoom = Braking > 0. ? FMath::Min(RunSpeed * RunSpeed / (2. * Braking),
			RunSpeed * (Duration - StopStart)) : RunSpeed * (Duration - StopStart);
		// A delayed release can leave the authority sprinting until forward input stops.
		// Frame that path too, so the very failure being measured remains visible.
		const double TapMaxBraking = Braking > 0. ? FMath::Min(RunSpeed * RunSpeed / (2. * Braking),
			RunSpeed * (SprintTapCompare::MainSeconds - SprintTapCompare::ForwardSeconds)) : RunSpeed * 2.;
		const double Length = bTapCompare ? 2. * WalkSpeed + (SprintTapCompare::ForwardSeconds - 2.) * RunSpeed + TapMaxBraking
			: CourseLength + BrakingRoom;
		const double TanHalfX = FMath::Tan(FMath::DegreesToRadians(Fov / 2.));
		const double TanHalfY = TanHalfX * Size.Y / Size.X;
		const double Distance = Radius + FMath::Max((Length / 2. + Radius) / (TanHalfX * HorizontalFill),
			HalfHeight / (TanHalfY * VerticalFill));
		const FVector Start = Capsule->GetComponentLocation();
		const FVector End = Start + Forward * Length;
		const FVector Center = (Start + End) * .5;
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
		UWorld* World = Viewer.GetWorld();
		const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(SprintVideoCamera), true, &Subject);
		const FVector CameraOffsets[] = {-Side, Side, (-Side + .6 * FVector::UpVector).GetSafeNormal(),
			(Side + .6 * FVector::UpVector).GetSafeNormal()};
		const int32 CameraCount = bTapCompare ? UE_ARRAY_COUNT(CameraOffsets) : 2;
		for (int32 Index = 0; Index < CameraCount; ++Index)
		{
			const FVector Location = Center + CameraOffsets[Index] * Distance;
			if (World->LineTraceTestByObjectType(Location, Start, Terrain, Query)
				|| World->LineTraceTestByObjectType(Location, Center, Terrain, Query)
				|| World->LineTraceTestByObjectType(Location, End, Terrain, Query))
			{
				continue;
			}
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			auto* Camera = World->SpawnActor<ACameraActor>(Location, (Center - Location).Rotation(), Params);
			if (!Camera) { break; }
			auto* Lens = Camera->GetCameraComponent();
			Lens->SetFieldOfView(Fov);
			Lens->SetConstraintAspectRatio(false);
			Lens->bOverrideAspectRatioAxisConstraint = true;
			Lens->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
			return Camera;
		}
		Error = TEXT("Could not place an unobstructed side camera for the Player Start course. Check the route and window size.");
		return nullptr;
	}

	void DrawPositions(const ASprintTrialCharacter& Local, const ASprintTrialCharacter& Server, const ASprintTrialCharacter* CorrectionOwner)
	{
		const auto* ServerCapsule = Server.GetCapsuleComponent();
		const FVector OriginDelta = FVector(Server.GetWorld()->OriginLocation) - FVector(Local.GetWorld()->OriginLocation);
		DrawDebugCapsule(Local.GetWorld(), ServerCapsule->GetComponentLocation() + OriginDelta, ServerCapsule->GetScaledCapsuleHalfHeight(),
			ServerCapsule->GetScaledCapsuleRadius(), ServerCapsule->GetComponentQuat(), FColor::Green, false, -1.f, SDPG_Foreground, 2.f);
		DrawLocalPositions(Local, CorrectionOwner);
	}

	void DrawLocalPositions(const ASprintTrialCharacter& Local, const ASprintTrialCharacter* CorrectionOwner)
	{
		UWorld* World = Local.GetWorld();
		const auto* LocalCapsule = Local.GetCapsuleComponent();
		DrawDebugCapsule(World, LocalCapsule->GetComponentLocation(), LocalCapsule->GetScaledCapsuleHalfHeight(),
			LocalCapsule->GetScaledCapsuleRadius(), LocalCapsule->GetComponentQuat(), FColor::Cyan, false, -1.f, SDPG_Foreground, 2.f);
		if (const auto* Mesh = Local.GetMesh(); Mesh && Mesh->GetSkeletalMeshAsset())
		{
			DrawDebugSphere(World, Local.GetTrialMeshCenter(), 10.f, 12, FColor::Yellow, false, -1.f, SDPG_Foreground, 2.f);
		}
		if (!CorrectionOwner) { return; }
		const double Now = FPlatformTime::Seconds();
		const auto* Movement = CastChecked<USprintObservedMovement>(CorrectionOwner->GetCharacterMovement());
		const FVector Origin(World->OriginLocation);
		for (const auto& Line : Movement->GetVideoCorrections())
		{
			if (Line.ExpiresAt <= Now) { continue; }
			const FVector Before = Line.BeforeZeroOrigin - Origin;
			const FVector After = Line.AfterZeroOrigin - Origin;
			if (Movement->IsTapCompareMeasurement())
			{
				const FColor Pink(255, 60, 160);
				DrawDebugPoint(World, Before, 9.f, FColor(255, 190, 220), false, -1.f, SDPG_Foreground);
				if (Before != After) { DrawDebugLine(World, Before, After, Pink, false, -1.f, SDPG_Foreground, 3.f); }
				DrawDebugPoint(World, After, 6.f, Pink, false, -1.f, SDPG_Foreground);
				continue;
			}
			if (Before == After) { continue; }
			DrawDebugLine(World, Before, After, FColor::Magenta, false, -1.f, SDPG_Foreground, 4.f);
			if (Line.Receipts > 1)
			{
				DrawDebugString(World, (Before + After) * .5 + FVector(0, 0, 20),
					FString::Printf(TEXT("x%d"), Line.Receipts), nullptr, FColor::Magenta, 0.f, true);
			}
		}
	}
}

#endif
