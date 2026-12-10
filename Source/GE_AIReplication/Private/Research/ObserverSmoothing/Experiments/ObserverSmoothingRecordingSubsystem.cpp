#include "ObserverSmoothingRecordingSubsystem.h"
#include "Research/ObserverSmoothing/CMC/ObserverSmoothingMovementComponent.h"
#include "Research/ObserverSmoothing/Core/ObserverSmoothingResearchScope.h"
#include "Research/ObserverSmoothing/CMC/ObserverSmoothingCharacter.h"
#include "Research/StateSync/Movement/SprintTrialCharacter.h"
#include "ObserverSmoothingInputScriptComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Camera/CameraActor.h"
#include "DrawDebugHelpers.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogObserverSmoothingRecorder, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarRbSprintTrials(TEXT("rb.SprintTrials"), 0, TEXT("Lv_Jang sprint trial observers only: 0 original, 1 Exp 0.06, 2 Ada-T g7.6."));
	TAutoConsoleVariable<int32> CVarRbRecord(TEXT("rb.Record"), 0, TEXT("1 = record rubber-banding samples in every game world of this process."));
	TAutoConsoleVariable<FString> CVarRbRunId(TEXT("rb.RunId"), TEXT("Run"), TEXT("Recording run id (folder name). Use a new id for every run."));
	TAutoConsoleVariable<FString> CVarRbCondition(TEXT("rb.Condition"), TEXT("Unlabeled"), TEXT("Network condition label, e.g. N0, L200, J100-300, L200-P3."));
	TAutoConsoleVariable<FString> CVarRbClientId(TEXT("rb.ClientId"), TEXT(""), TEXT("Optional client label (A, B). Default: -SharpClientId=, PIE instance or process id."));
	TAutoConsoleVariable<int32> CVarRbSmoothMode(TEXT("rb.Smooth.Mode"), -1, TEXT("Simulated proxy smoothing on clients: -1 keep, 0 Disabled, 1 Linear, 2 Exponential, 3 Adaptive (Exponential + B), 4 Interpolation buffer (M4)."));
	TAutoConsoleVariable<int32> CVarRbAdaUseTime(TEXT("rb.Ada.UseTime"), 1, TEXT("Adaptive: 1 = jitter-adaptive smoothing time (M2)."));
	TAutoConsoleVariable<int32> CVarRbAdaUseRate(TEXT("rb.Ada.UseRate"), 1, TEXT("Adaptive: 1 = catch-up speed limit (M3)."));
	TAutoConsoleVariable<float> CVarRbAdaGain(TEXT("rb.Ada.Gain"), -1.f, TEXT("Adaptive: seconds of smoothing per second of jitter (<0 keeps)."));
	TAutoConsoleVariable<float> CVarRbAdaDeadZone(TEXT("rb.Ada.DeadZone"), -1.f, TEXT("Adaptive: jitter treated as noise, s (<0 keeps)."));
	TAutoConsoleVariable<float> CVarRbAdaMaxTime(TEXT("rb.Ada.MaxTime"), -1.f, TEXT("Adaptive: maximum smoothing time, s (<0 keeps)."));
	TAutoConsoleVariable<float> CVarRbAdaCatchUp(TEXT("rb.Ada.CatchUpSpeed"), -1.f, TEXT("Adaptive: maximum catch-up speed, cm/s (<0 keeps)."));
	TAutoConsoleVariable<float> CVarRbAdaMaxOffset(TEXT("rb.Ada.MaxOffset"), -1.f, TEXT("Adaptive: offset above which the rate limit is lifted, cm (<0 keeps)."));
	TAutoConsoleVariable<int32> CVarRbBufAdaptive(TEXT("rb.Buf.Adaptive"), 0, TEXT("Buffer (mode 4): 1 = delay follows jitter, 0 = fixed rb.Buf.Delay."));
	TAutoConsoleVariable<float> CVarRbBufDelay(TEXT("rb.Buf.Delay"), -1.f, TEXT("Buffer (mode 4): fixed delay, s (<0 keeps)."));
	TAutoConsoleVariable<float> CVarRbBufGain(TEXT("rb.Buf.Gain"), -1.f, TEXT("Buffer (mode 4): adaptive delay per second of jitter (<0 keeps)."));
	TAutoConsoleVariable<float> CVarRbBufBase(TEXT("rb.Buf.Base"), -1.f, TEXT("Buffer (mode 4): adaptive base delay, s (<0 keeps)."));
	TAutoConsoleVariable<int32> CVarRbAutoScript(TEXT("rb.AutoScript"), 0, TEXT("Moving client: >0 starts the input script with this many loops once recording runs with 2+ players."));
	TAutoConsoleVariable<float> CVarRbMoveSpeed(TEXT("rb.MoveSpeed"), -1.f, TEXT("MaxWalkSpeed for every character in this process, cm/s (<=0 restores the original)."));
	TAutoConsoleVariable<float> CVarRbHitchMs(TEXT("rb.Hitch.Ms"), 0.f, TEXT("Viewer client: CPU spike length, ms (0 = off)."));
	TAutoConsoleVariable<float> CVarRbHitchProb(TEXT("rb.Hitch.Prob"), 0.f, TEXT("Viewer client: chance per frame of a CPU spike (0..1)."));
	TAutoConsoleVariable<int32> CVarRbGhostDraw(TEXT("rb.Ghost.Draw"), 0, TEXT("Viewer: 1 = hitbox capsule (green) and default-Exp ghost capsule (red); 2 = video overlay (see-through ghost body, afterimages, pops, speeds)."));
	TAutoConsoleVariable<int32> CVarRbViewCam(TEXT("rb.ViewCam"), 0, TEXT("Viewer: 1 = smooth follow camera on the moving remote player, 2 = side camera (perpendicular to the walk), 3 = fixed-direction camera that only slides along (never turns)."));
	TAutoConsoleVariable<float> CVarRbViewTrail(TEXT("rb.View.Trail"), 0.5f, TEXT("Video overlay: seconds the per-frame afterimage dots stay."));
	TAutoConsoleVariable<int32> CVarRbViewGap(TEXT("rb.View.Gap"), 0, TEXT("Video overlay: 1 = line from the mesh to the hitbox with its length (the cost of smoothing)."));
	TAutoConsoleVariable<float> CVarRbGhostSide(TEXT("rb.Ghost.Side"), 0.f, TEXT("Video overlay: 0 = ghost on top of the real mesh; > 0 = ghost walks beside it, this many cm to the side (parallel comparison)."));
	TAutoConsoleVariable<float> CVarRbViewYaw(TEXT("rb.View.Yaw"), 90.f, TEXT("rb.ViewCam 3: fixed look direction (deg). 90 = looking along +Y, so the script's forward run (+X) crosses the screen."));
	TAutoConsoleVariable<float> CVarRbViewPitch(TEXT("rb.View.Pitch"), -45.f, TEXT("rb.ViewCam 3: camera pitch (deg, negative = looking down)."));
	TAutoConsoleVariable<float> CVarRbViewDist(TEXT("rb.View.Dist"), 750.f, TEXT("rb.ViewCam 3: camera distance (cm)."));
	TAutoConsoleVariable<float> CVarRbViewFollow(TEXT("rb.View.Follow"), 0.25f, TEXT("rb.ViewCam 3: follow low-pass time (s). Larger = calmer camera, the character drifts more in the frame."));
	TAutoConsoleVariable<float> CVarRbViewOpacity(TEXT("rb.View.GhostOpacity"), 0.35f, TEXT("Video overlay: opacity of the see-through ghost body (needs /Game/Research/ObserverSmoothing/Materials/M_ObserverGhost)."));
	/** Translucent unlit material with Color / Opacity parameters, made by Scripts/Editor/AssetSetup/CreateObserverSmoothingGhostMaterial.py. */
	const TCHAR* RbGhostMaterialPath = TEXT("/Game/Research/ObserverSmoothing/Materials/M_ObserverGhost.M_ObserverGhost");
	TAutoConsoleVariable<int32> CVarRbViewLabel(TEXT("rb.ViewLabel"), 0, TEXT("Viewer: on-screen smoothing variant, condition and jitter."));
	TAutoConsoleVariable<int32> CVarRbAutoQuit(TEXT("rb.AutoQuit"), 0, TEXT("1 = exit when the auto script is done (moving client) or when a peer leaves (server, viewer)."));
	bool GRbWasNetworked = false; // this process has been in a networked world (a standalone world after it = disconnected)
	TAutoConsoleVariable<float> CVarRbSmoothTime(TEXT("rb.Smooth.LocationTime"), -1.f, TEXT("Simulated proxy NetworkSimulatedSmoothLocationTime on clients; <= 0 keeps the asset value."));

	const FString RbSampleHeader = TEXT("RunId,Condition,Role,ClientId,PlayerId,NetRole,HostTime,ServerTime,Frame,FrameMs");

	FString RbSafeName(const FString& Value) { return FPaths::MakeValidFileName(Value.IsEmpty() ? TEXT("Unlabeled") : Value); }
	FString RbVec(const FVector& V) { return FString::Printf(TEXT("%.4f,%.4f,%.4f"), V.X, V.Y, V.Z); }

	FString RbNetRoleName(ENetRole Role)
	{
		switch (Role)
		{
		case ROLE_Authority: return TEXT("Authority");
		case ROLE_AutonomousProxy: return TEXT("Autonomous");
		case ROLE_SimulatedProxy: return TEXT("Simulated");
		default: return TEXT("None");
		}
	}

	int32 RbPlayerIdOf(const APawn& Pawn) { return Pawn.GetPlayerState() ? Pawn.GetPlayerState()->GetPlayerId() : -1; }

	/** Smoothing time actually used: CMC caches it in client prediction data when that data is allocated. */
	float RbEffectiveSmoothTime(const UCharacterMovementComponent& Movement)
	{
		// M4 has no smoothing time; report its buffer delay in the same column.
		if (const UObserverSmoothingMovementComponent* Rubber = Cast<UObserverSmoothingMovementComponent>(&Movement))
		{
			if (Rubber->bInterpBuffer) { return Rubber->ComputeBufferDelay(); }
		}
		if (Movement.HasPredictionData_Client())
		{
			return const_cast<UCharacterMovementComponent&>(Movement).GetPredictionData_Client_Character()->SmoothNetUpdateTime;
		}
		return Movement.NetworkSimulatedSmoothLocationTime;
	}

	/** Label of the smoothing variant in effect, shared with rb.Batch run names (Dis, Lin, Exp, Exp-0.15, Ada, Ada-T, Ada-R). */
	FString RbVariant(const UCharacterMovementComponent& Movement)
	{
		const UObserverSmoothingMovementComponent* Rubber = Cast<UObserverSmoothingMovementComponent>(&Movement);
		if (Rubber && Rubber->bInterpBuffer)
		{
			return Rubber->bBufferAdaptive ? FString(TEXT("Buf-A")) : FString::Printf(TEXT("Buf-%.2f"), Rubber->BufferDelay);
		}
		if (Rubber && Rubber->bAdaptiveSmoothing)
		{
			const FString Name = Rubber->bAdaptiveTime && Rubber->bRateLimit ? TEXT("Ada") : Rubber->bAdaptiveTime ? TEXT("Ada-T") : Rubber->bRateLimit ? TEXT("Ada-R") : TEXT("Ada-0");
			return Rubber->bAdaptiveTime ? Name + UObserverSmoothingMovementComponent::TuningLabel(Rubber->JitterGain, Rubber->MaxSmoothTime) : Name;
		}
		FString Name;
		switch (Movement.NetworkSmoothingMode)
		{
		case ENetworkSmoothingMode::Disabled: return TEXT("Dis");
		case ENetworkSmoothingMode::Linear: Name = TEXT("Lin"); break;
		case ENetworkSmoothingMode::Exponential: Name = TEXT("Exp"); break;
		default: return TEXT("Replay");
		}
		const float Time = Movement.NetworkSimulatedSmoothLocationTime;
		return FMath::IsNearlyEqual(Time, 0.06f, 0.001f) ? Name : FString::Printf(TEXT("%s-%.2f"), *Name, Time);
	}

	FVector RbVisualLocation(const ACharacter& Character)
	{
		const USkeletalMeshComponent* Mesh = Character.GetMesh();
		if (!Mesh) { return Character.GetActorLocation(); }
		const FVector BaseOffset = Character.GetCapsuleComponent()->GetComponentTransform().TransformVector(Character.GetBaseTranslationOffset());
		return Mesh->GetComponentLocation() - BaseOffset;
	}
}

bool UObserverSmoothingRecordingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UObserverSmoothingRecordingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UObserverSmoothingRecordingSubsystem, STATGROUP_Tickables);
}

bool UObserverSmoothingRecordingSubsystem::IsServer() const
{
	return GetWorld() && GetWorld()->GetNetMode() != NM_Client;
}

FString UObserverSmoothingRecordingSubsystem::ClientId() const
{
	FString Id = CVarRbClientId.GetValueOnGameThread();
	if (!Id.IsEmpty()) { return RbSafeName(Id); }
	if (FParse::Value(FCommandLine::Get(), TEXT("SharpClientId="), Id) && !Id.IsEmpty()) { return RbSafeName(Id); }
	if (const FWorldContext* Context = GEngine ? GEngine->GetWorldContextFromWorld(GetWorld()) : nullptr)
	{
		if (Context->WorldType == EWorldType::PIE) { return FString::Printf(TEXT("PIE%d"), Context->PIEInstance); }
	}
	return FString::Printf(TEXT("P%u"), FPlatformProcess::GetCurrentProcessId());
}

double UObserverSmoothingRecordingSubsystem::ServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return IsServer() || !GameState ? World->GetTimeSeconds() : GameState->GetServerWorldTimeSeconds();
}

void UObserverSmoothingRecordingSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GetWorld()) { return; }
	if (ObserverSmoothingResearchScope::IsA(GetWorld())) { ApplySprintTrialSmoothing(); return; }
	if (!ObserverSmoothingResearchScope::IsC(GetWorld())) { RestoreAllSmoothing(); return; }
	ApplySmoothingOverrides();
	TickAutomation();
	TickPresentation(DeltaTime);
	if (bQuitRequested) { return; }

	const bool bWanted = CVarRbRecord.GetValueOnGameThread() != 0;
	if (bRecording && (!bWanted || RunId != CVarRbRunId.GetValueOnGameThread() || Condition != CVarRbCondition.GetValueOnGameThread()))
	{
		StopRecording(bWanted ? TEXT("LabelChanged") : TEXT("Stopped"));
	}
	const FString Key = CVarRbRunId.GetValueOnGameThread() + TEXT("/") + CVarRbCondition.GetValueOnGameThread();
	if (bWanted && !bRecording && Key != BlockedKey && GetWorld()->GetGameState()) { StartRecording(); }
	if (!bRecording) { return; }

	SampleCharacters(DeltaTime);
	const double Now = FPlatformTime::Seconds();
	if (Now - FlushTime >= 1.0) { Files.Flush(); FlushTime = Now; }
	if (!Files.IsHealthy()) { StopRecording(TEXT("WriteFailed")); }
}

ACharacter* UObserverSmoothingRecordingSubsystem::FindWatchedProxy()
{
	if (ACharacter* Cached = WatchedProxy.Get()) { return Cached; }
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		// The remote player that moves (the scripted Client B); the idle one never qualifies.
		if (It->IsA<AObserverSmoothingCharacter>() && It->GetLocalRole() == ROLE_SimulatedProxy && It->GetVelocity().Size2D() > 50.f) { WatchedProxy = *It; return *It; }
	}
	return nullptr;
}

void UObserverSmoothingRecordingSubsystem::TickPresentation(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World) { return; }
	const float MoveSpeed = CVarRbMoveSpeed.GetValueOnGameThread();
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		UCharacterMovementComponent* Movement = It->GetCharacterMovement();
		if (!Movement || !It->IsA<AObserverSmoothingCharacter>()) { continue; }
		if (MoveSpeed > 0.f)
		{
			if (!OriginalSpeeds.Contains(Movement)) { OriginalSpeeds.Add(Movement, Movement->MaxWalkSpeed); }
			Movement->MaxWalkSpeed = MoveSpeed;
		}
		else if (const float* Original = OriginalSpeeds.Find(Movement))
		{
			Movement->MaxWalkSpeed = *Original;
			OriginalSpeeds.Remove(Movement);
		}
	}
	if (IsServer()) { return; }
	ACharacter* Watched = FindWatchedProxy();
	if (!Watched) { return; }

	const float HitchMs = CVarRbHitchMs.GetValueOnGameThread();
	if (HitchMs > 0.f && FMath::FRand() < CVarRbHitchProb.GetValueOnGameThread())
	{
		const double End = FPlatformTime::Seconds() + HitchMs / 1000.0;
		while (FPlatformTime::Seconds() < End) { FPlatformProcess::YieldThread(); }
	}

	const UObserverSmoothingMovementComponent* Rubber = Cast<UObserverSmoothingMovementComponent>(Watched->GetCharacterMovement());
#if ENABLE_DRAW_DEBUG
	if (CVarRbGhostDraw.GetValueOnGameThread() == 1 && Rubber)
	{
		const UCapsuleComponent* Capsule = Watched->GetCapsuleComponent();
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight(), Radius = Capsule->GetScaledCapsuleRadius();
		DrawDebugCapsule(World, Watched->GetActorLocation(), HalfHeight, Radius, FQuat::Identity, FColor::Green, false, -1.f, 0, 1.f);
		FVector Ghost;
		if (Rubber->GetGhostLocation(Ghost)) { DrawDebugCapsule(World, Ghost, HalfHeight, Radius, FQuat::Identity, FColor::Red, false, -1.f, 0, 2.f); }
	}
#endif
	if (CVarRbGhostDraw.GetValueOnGameThread() >= 2 && Rubber) { DrawVideoOverlay(*Watched, *Rubber, DeltaTime); }
	else if (AActor* Ghost = GhostActor.Get()) { Ghost->SetActorHiddenInGame(true); }
	if (CVarRbViewLabel.GetValueOnGameThread() != 0 && GEngine && Rubber)
	{
		const uint64 Key = 0x5242000000ull + (static_cast<uint64>(reinterpret_cast<UPTRINT>(World)) & 0xFFFFFF);
		GEngine->AddOnScreenDebugMessage(Key, 0.2f, FColor::White, FString::Printf(
			TEXT("[%s] %s | %s | jitter %.0f ms | smoothing %.2f s%s"), *ClientId(), *RbVariant(*Rubber),
			*CVarRbCondition.GetValueOnGameThread(), Rubber->GetJitter() * 1000.f, RbEffectiveSmoothTime(*Rubber),
			CVarRbGhostDraw.GetValueOnGameThread() == 1 ? TEXT("   (green = hitbox, red = default Exp 0.06 s)") : TEXT("")));
	}
	if (CVarRbViewCam.GetValueOnGameThread() == 0 && ViewCamera.IsValid())
	{
		if (APlayerController* PC = World->GetFirstPlayerController(); PC && PC->GetViewTarget() == ViewCamera.Get() && PC->GetPawn())
		{ PC->SetViewTarget(PC->GetPawn()); }
		ViewCamera->Destroy(); ViewCamera.Reset();
	}
	if (CVarRbViewCam.GetValueOnGameThread() != 0)
	{
		APlayerController* Controller = World->GetFirstPlayerController();
		if (!Controller) { return; }
		const FVector Target = Watched->GetActorLocation();
		if (!ViewCamera.IsValid())
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			ViewCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Target, FRotator::ZeroRotator, Params);
			CamFocus = Target;
		}
		if (ACameraActor* Camera = ViewCamera.Get())
		{
			// Follow a low-pass of the capsule, so the camera itself never pops and the mesh's motion shows.
			const int32 CamMode = CVarRbViewCam.GetValueOnGameThread();
			const float FollowTime = CamMode == 3 ? FMath::Max(0.05f, CVarRbViewFollow.GetValueOnGameThread()) : 0.5f;
			CamFocus += (Target - CamFocus) * (1.f - FMath::Exp(-DeltaTime / FollowTime));
			if (CamMode == 3)
			{
				// Fixed direction: the camera never rotates, it only slides after the character. In parallel mode the
				// ghost is drawn farther away along the look direction, so it walks on a lane above the real one.
				const FRotator Look(CVarRbViewPitch.GetValueOnGameThread(), CVarRbViewYaw.GetValueOnGameThread(), 0.f);
				const float Lane = CVarRbGhostDraw.GetValueOnGameThread() >= 2 ? FMath::Max(0.f, CVarRbGhostSide.GetValueOnGameThread()) : 0.f;
				const FVector Focus = CamFocus + FixedLaneDir() * Lane * 0.5f;
				Camera->SetActorLocationAndRotation(Focus - Look.Vector() * CVarRbViewDist.GetValueOnGameThread(), Look);
				if (Controller->GetViewTarget() != Camera) { Controller->SetViewTarget(Camera); }
				return;
			}
			FVector Eye = CamFocus + FVector(-650.f, -350.f, 420.f);
			if (CVarRbViewCam.GetValueOnGameThread() == 2)
			{
				// Side view: the walking direction, low-passed over 1.5 s so turns do not swing the camera around
				// (the video overlay updates the heading itself when it is on).
				if (CVarRbGhostDraw.GetValueOnGameThread() < 2) { UpdateViewHeading(*Watched, DeltaTime); }
				const FVector Side = FVector::CrossProduct(FVector::UpVector, CamHeading).GetSafeNormal();
				const float Lane = CVarRbGhostDraw.GetValueOnGameThread() >= 2 ? FMath::Max(0.f, CVarRbGhostSide.GetValueOnGameThread()) : 0.f;
				if (Lane > 0.f)
				{
					// Parallel: look between the two lanes from higher up, so the far lane (ghost) sits above the near one.
					const FVector Focus = CamFocus + Side * Lane * 0.5f;
					Eye = Focus - Side * (430.f + Lane * 0.5f) + FVector(0.f, 0.f, 330.f);
					Camera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
					if (Controller->GetViewTarget() != Camera) { Controller->SetViewTarget(Camera); }
					return;
				}
				Eye = CamFocus - Side * 380.f + FVector(0.f, 0.f, 110.f);
			}
			Camera->SetActorLocationAndRotation(Eye, (CamFocus - Eye).Rotation());
			if (Controller->GetViewTarget() != Camera) { Controller->SetViewTarget(Camera); }
		}
	}
}

FVector UObserverSmoothingRecordingSubsystem::FixedLaneDir()
{
	return FRotator(0.f, CVarRbViewYaw.GetValueOnGameThread(), 0.f).Vector();
}

void UObserverSmoothingRecordingSubsystem::UpdateViewHeading(const ACharacter& Watched, float DeltaTime)
{
	const FVector Walk = Watched.GetVelocity().GetSafeNormal2D();
	if (Walk.IsNearlyZero()) { return; }
	CamHeading = (CamHeading + (Walk - CamHeading) * (1.f - FMath::Exp(-DeltaTime / 1.5f))).GetSafeNormal2D();
	if (CamHeading.IsNearlyZero()) { CamHeading = Walk; }
}

void UObserverSmoothingRecordingSubsystem::ResetViewCounters()
{
	MeshPopEvents = GhostPopEvents = MeshPopFrames = GhostPopFrames = 0;
	bMeshInPop = bGhostInPop = false;
	ViewFrames.Reset();
	bHasPrev = false;
}

namespace
{
	FAutoConsoleCommandWithWorld RbViewResetCommand(TEXT("rb.View.Reset"), TEXT("Clear the pop counters of the video overlay (rb.Ghost.Draw 2)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld*)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (UWorld* World = Context.World())
				{
					if (UObserverSmoothingRecordingSubsystem* Recorder = World->GetSubsystem<UObserverSmoothingRecordingSubsystem>()) { Recorder->ResetViewCountersPublic(); }
				}
			}
		}));
}

void UObserverSmoothingRecordingSubsystem::DrawVideoOverlay(ACharacter& Watched, const UObserverSmoothingMovementComponent& Rubber, float DeltaTime)
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	USkeletalMeshComponent* Mesh = Watched.GetMesh();
	FVector GhostRoot;
	if (!World || !Mesh || !Rubber.GetGhostLocation(GhostRoot) || DeltaTime <= 0.f) { return; }
	const double Now = World->GetTimeSeconds();
	const FVector MeshRoot = RbVisualLocation(Watched);
	const FVector Delta = GhostRoot - MeshRoot; // ghost body = real body moved by this
	const UCapsuleComponent* Capsule = Watched.GetCapsuleComponent();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Feet(0.f, 0.f, -HalfHeight + 2.f), Head(0.f, 0.f, HalfHeight + 35.f);
	const float Pop = 1.5f * Rubber.MaxWalkSpeed;
	const FColor Red(236, 70, 71), Blue(37, 125, 224), Green(0, 138, 23);

	// Video: no menus over the picture (the LAN lobby widget), checked once a second.
	if (Now - LastWidgetSweep > 1.0) { LastWidgetSweep = Now; UWidgetLayoutLibrary::RemoveAllWidgets(World); }

	// A step longer than this in one frame is a teleport (spawn, relevancy, beyond NetworkNoSmoothUpdateDistance),
	// not smoothing: restart the afterimage instead of drawing a 3 m bar and counting it as a pop.
	if (bHasPrev && (FVector::Dist2D(MeshRoot, PrevMesh) > 150.f || FVector::Dist2D(GhostRoot, PrevGhost) > 150.f))
	{
		bHasPrev = false; bMeshInPop = bGhostInPop = false; ViewFrames.Reset();
	}

	// Per-frame speeds on screen and pop events (consecutive frames over 1.5 x max speed = one event).
	bool bMeshPop = false, bGhostPop = false;
	if (bHasPrev)
	{
		const float MeshSpeed = FVector::Dist2D(MeshRoot, PrevMesh) / DeltaTime;
		const float GhostSpeed = FVector::Dist2D(GhostRoot, PrevGhost) / DeltaTime;
		bMeshPop = MeshSpeed > Pop; bGhostPop = GhostSpeed > Pop;
		if (bMeshPop) { ++MeshPopFrames; MeshPopFlash = Now; if (!bMeshInPop) { ++MeshPopEvents; } }
		if (bGhostPop) { ++GhostPopFrames; GhostPopFlash = Now; if (!bGhostInPop) { ++GhostPopEvents; } }
		bMeshInPop = bMeshPop; bGhostInPop = bGhostPop;
		// Shown numbers: fast attack so a pop is readable, slow release.
		auto Show = [DeltaTime](float& Shown, float Speed) { Shown = Speed > Shown ? Speed : Shown + (Speed - Shown) * (1.f - FMath::Exp(-DeltaTime / 0.25f)); };
		Show(MeshSpeedShown, MeshSpeed); Show(GhostSpeedShown, GhostSpeed);
	}
	PrevMesh = MeshRoot; PrevGhost = GhostRoot; bHasPrev = true;

	// Parallel mode: everything of the ghost is drawn this far to the side (speeds above use the true positions).
	UpdateViewHeading(Watched, DeltaTime);
	const float Lane = FMath::Max(0.f, CVarRbGhostSide.GetValueOnGameThread());
	// Fixed camera (rb.ViewCam 3): a fixed lane direction (away from the camera), so the lanes never swap or swing.
	const FVector LaneDir = CVarRbViewCam.GetValueOnGameThread() == 3 ? FixedLaneDir() : FVector::CrossProduct(FVector::UpVector, CamHeading).GetSafeNormal();
	const FVector Shift = Lane > 0.f ? LaneDir * Lane : FVector::ZeroVector;

	// See-through ghost body: a poseable copy of the real mesh, moved by Delta. Falls back to a red skeleton.
	if (!bGhostBodyTried)
	{
		bGhostBodyTried = true;
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, RbGhostMaterialPath))
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags |= RF_Transient;
			AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
			UPoseableMeshComponent* Body = Actor ? NewObject<UPoseableMeshComponent>(Actor, TEXT("RbGhostBody")) : nullptr;
			if (Body)
			{
				Actor->SetRootComponent(Body);
				Body->SetSkinnedAssetAndUpdate(Mesh->GetSkinnedAsset());
				Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Body->SetCastShadow(false);
				Body->RegisterComponent();
				UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(Base, Body);
				Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.12f, 0.12f));
				Mat->SetScalarParameterValue(TEXT("Opacity"), CVarRbViewOpacity.GetValueOnGameThread());
				for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot) { Body->SetMaterial(Slot, Mat); }
				GhostActor = Actor; GhostBody = Body;
			}
		}
		else
		{
			UE_LOG(LogObserverSmoothingRecorder, Warning, TEXT("rb.Ghost.Draw 2: %s not found, drawing the ghost as a red skeleton (run Scripts/Editor/AssetSetup/CreateObserverSmoothingGhostMaterial.py in the editor)"), RbGhostMaterialPath);
		}
	}
	if (UPoseableMeshComponent* Body = GhostBody.Get())
	{
		GhostActor->SetActorHiddenInGame(false);
		FTransform Transform = Mesh->GetComponentTransform();
		Transform.AddToTranslation(Delta + Shift);
		Body->SetWorldTransform(Transform);
		Body->CopyPoseFromSkeletalComponent(Mesh);
	}
	else
	{
		for (int32 Bone = 1; Bone < Mesh->GetNumBones(); ++Bone)
		{
			const FName Parent = Mesh->GetParentBone(Mesh->GetBoneName(Bone));
			if (Parent.IsNone()) { continue; }
			DrawDebugLine(World, Mesh->GetBoneLocation(Parent) + Delta + Shift, Mesh->GetBoneLocation(Mesh->GetBoneName(Bone)) + Delta + Shift, Red, false, -1.f, SDPG_Foreground, 1.5f);
		}
	}

	// Rings under the feet: blue = what this smoothing draws, red = the default.
	DrawDebugCircle(World, MeshRoot + Feet, 38.f, 32, Blue, false, -1.f, SDPG_Foreground, 3.f, FVector(1, 0, 0), FVector(0, 1, 0), false);
	DrawDebugCircle(World, GhostRoot + Shift + Feet, 44.f, 32, Red, false, -1.f, SDPG_Foreground, 2.f, FVector(1, 0, 0), FVector(0, 1, 0), false);

	// Afterimage: one dot per frame; pop frames as thick segments, so a jump is a long bar and a smooth catch-up a row of dots.
	const float Trail = FMath::Max(0.05f, CVarRbViewTrail.GetValueOnGameThread());
	ViewFrames.Add({ Now, MeshRoot, GhostRoot, bMeshPop, bGhostPop });
	ViewFrames.RemoveAll([Now, Trail](const FViewFrame& Frame) { return Now - Frame.Time > Trail; });
	for (int32 Index = 0; Index < ViewFrames.Num(); ++Index)
	{
		const FViewFrame& Frame = ViewFrames[Index];
		DrawDebugPoint(World, Frame.Mesh + Feet, 7.f, Blue, false, -1.f, SDPG_Foreground);
		DrawDebugPoint(World, Frame.Ghost + Shift + Feet + FVector(0, 0, 3), 6.f, Red, false, -1.f, SDPG_Foreground);
		if (Index > 0)
		{
			const FViewFrame& Prev = ViewFrames[Index - 1];
			if (Frame.bMeshPop) { DrawDebugLine(World, Prev.Mesh + Feet, Frame.Mesh + Feet, Blue, false, -1.f, SDPG_Foreground, 6.f); }
			if (Frame.bGhostPop) { DrawDebugLine(World, Prev.Ghost + Shift + Feet + FVector(0, 0, 3), Frame.Ghost + Shift + Feet + FVector(0, 0, 3), Red, false, -1.f, SDPG_Foreground, 6.f); }
		}
	}

	// Speed above the heads (red ghost text a little higher), POP! for 0.4 s after a pop frame.
	auto Label = [&](const FVector& Root, const FVector& Lift, const TCHAR* Name, float Speed, double Flash, const FColor& Color)
	{
		const bool bFlash = Flash >= 0.0 && Now - Flash < 0.4;
		DrawDebugString(World, Root + Head + Lift, FString::Printf(TEXT("%s %4.0f cm/s%s"), Name, Speed, bFlash ? TEXT("  POP!") : TEXT("")),
			nullptr, bFlash ? FColor::Yellow : Color, 0.f, true, 1.3f);
	};
	Label(MeshRoot, FVector::ZeroVector, *RbVariant(Rubber), MeshSpeedShown, MeshPopFlash, Blue);
	Label(GhostRoot + Shift, Lane > 0.f ? FVector::ZeroVector : FVector(0, 0, 28), Lane > 0.f ? TEXT("default (drawn beside)") : TEXT("default"), GhostSpeedShown, GhostPopFlash, Red);

	if (CVarRbViewGap.GetValueOnGameThread() != 0)
	{
		const FVector Hitbox = Watched.GetActorLocation();
		DrawDebugLine(World, MeshRoot, Hitbox, Green, false, -1.f, SDPG_Foreground, 2.f);
		DrawDebugString(World, (MeshRoot + Hitbox) * 0.5f + FVector(0, 0, 10), FString::Printf(TEXT("%.0f cm"), FVector::Dist2D(MeshRoot, Hitbox)), nullptr, Green, 0.f, true, 1.1f);
	}

	if (GEngine)
	{
		const uint64 Key = 0x5243000000ull + (static_cast<uint64>(reinterpret_cast<UPTRINT>(World)) & 0xFFFFFF);
		GEngine->AddOnScreenDebugMessage(Key, 0.2f, FColor::White, FString::Printf(
			TEXT("pops (frames over %.0f cm/s, one event per run of frames):   default (red ghost) %d events / %d frames     %s (blue) %d events / %d frames   [rb.View.Reset]"),
			Pop, GhostPopEvents, GhostPopFrames, *RbVariant(Rubber), MeshPopEvents, MeshPopFrames));
	}
#endif
}

void UObserverSmoothingRecordingSubsystem::TickAutomation()
{
	UWorld* World = GetWorld();
	if (!World || bQuitRequested) { return; }
	const ENetMode NetMode = World->GetNetMode();
	if (NetMode == NM_Client || NetMode == NM_DedicatedServer || NetMode == NM_ListenServer) { GRbWasNetworked = true; }
	const bool bAutoQuit = CVarRbAutoQuit.GetValueOnGameThread() != 0;
	auto Quit = [this](const TCHAR* Reason)
	{
		StopRecording(Reason);
		bQuitRequested = true;
		UE_LOG(LogObserverSmoothingRecorder, Display, TEXT("rb.AutoQuit: %s, exiting"), Reason);
		FPlatformMisc::RequestExit(false);
	};
	// Disconnected (server went away): the client falls back to a standalone world.
	if (bAutoQuit && NetMode == NM_Standalone && GRbWasNetworked) { Quit(TEXT("Disconnected")); return; }

	const AGameStateBase* GameState = World->GetGameState();
	if (!GameState) { return; }
	const int32 Players = GameState->PlayerArray.Num();
	PeakPlayers = FMath::Max(PeakPlayers, Players);

	const int32 AutoLoops = CVarRbAutoScript.GetValueOnGameThread();
	if (AutoLoops > 0 && !bAutoStarted && bRecording && !IsServer() && Players >= 2 && FPlatformTime::Seconds() - RecordingStartTime >= 3.0)
	{
		APlayerController* Controller = World->GetFirstPlayerController();
		UObserverSmoothingInputScriptComponent* Script = Controller && Controller->GetPawn()
			? Controller->GetPawn()->FindComponentByClass<UObserverSmoothingInputScriptComponent>() : nullptr;
		if (Script && !Script->IsRunning())
		{
			Script->bStopRecordingOnComplete = true; // turns rb.Record off 1 s after the last loop
			bAutoStarted = Script->StartScript(AutoLoops);
			UE_LOG(LogObserverSmoothingRecorder, Display, TEXT("rb.AutoScript: %s (%d loops)"), bAutoStarted ? TEXT("started") : TEXT("failed"), AutoLoops);
		}
	}
	if (!bAutoQuit) { return; }
	if (bAutoStarted && !bRecording && CVarRbRecord.GetValueOnGameThread() == 0) { Quit(TEXT("ScriptDone")); return; }
	if (PeakPlayers >= 2 && Players < 2)
	{
		const double Now = FPlatformTime::Seconds();
		if (PeerLeftTime < 0) { PeerLeftTime = Now; }
		// The server waits so the viewer also sees the peer leave (and records the tail) before the connection drops.
		if (Now - PeerLeftTime >= (IsServer() ? 3.0 : 1.0)) { Quit(TEXT("PeerLeft")); }
	}
}

void UObserverSmoothingRecordingSubsystem::SaveSmoothing(UObserverSmoothingMovementComponent& M)
{
	if (OriginalSmoothing.Contains(&M)) { return; }
	OriginalSmoothing.Add(&M, FOriginalSmoothing{M.NetworkSmoothingMode, M.NetworkSimulatedSmoothLocationTime,
		M.HasPredictionData_Client() ? M.GetPredictionData_Client_Character()->SmoothNetUpdateTime : M.NetworkSimulatedSmoothLocationTime,
		M.JitterGain, M.JitterDeadZone, M.MaxSmoothTime, M.MaxCatchUpSpeed, M.RateLimitMaxOffset,
		M.BufferDelay, M.BufferJitterGain, M.BufferBaseDelay, M.bObserverResearchEnabled, M.bAdaptiveSmoothing,
		M.bAdaptiveTime, M.bRateLimit, M.bInterpBuffer, M.bBufferAdaptive, static_cast<bool>(M.bNetworkAlwaysReplicateTransformUpdateTimestamp)});
}

void UObserverSmoothingRecordingSubsystem::RestoreSmoothing(UObserverSmoothingMovementComponent& M, const FOriginalSmoothing& O)
{
	M.NetworkSmoothingMode = O.Mode; M.NetworkSimulatedSmoothLocationTime = O.Time;
	M.JitterGain = O.Gain; M.JitterDeadZone = O.DeadZone; M.MaxSmoothTime = O.MaxTime;
	M.MaxCatchUpSpeed = O.CatchUp; M.RateLimitMaxOffset = O.MaxOffset;
	M.BufferDelay = O.BufDelay; M.BufferJitterGain = O.BufGain; M.BufferBaseDelay = O.BufBase;
	M.bObserverResearchEnabled = O.bEnabled; M.bAdaptiveSmoothing = O.bAdaptive;
	M.bAdaptiveTime = O.bTime; M.bRateLimit = O.bRate; M.bInterpBuffer = O.bBuffer;
	M.bBufferAdaptive = O.bBufAdaptive; M.bNetworkAlwaysReplicateTransformUpdateTimestamp = O.bTimestamp;
	M.ResetObserverResearchState();
	if (M.HasPredictionData_Client())
	{
		M.GetPredictionData_Client_Character()->SmoothNetUpdateTime = O.CachedTime;
	}
}

void UObserverSmoothingRecordingSubsystem::RestoreAllSmoothing()
{
	for (const auto& Pair : OriginalSmoothing)
	{
		if (auto* M = Pair.Key.Get()) { RestoreSmoothing(*M, Pair.Value); }
	}
	OriginalSmoothing.Reset();
}

void UObserverSmoothingRecordingSubsystem::ApplySprintTrialSmoothing()
{
	const int32 Mode = GetWorld()->WorldType == EWorldType::PIE ? CVarRbSprintTrials.GetValueOnGameThread() : 0;
	if (Mode != 1 && Mode != 2) { RestoreAllSmoothing(); return; }
	for (TActorIterator<ASprintTrialCharacter> It(GetWorld()); It; ++It)
	{
		auto* M = Cast<UObserverSmoothingMovementComponent>(It->GetCharacterMovement());
		if (!M) { continue; }
		if (It->HasAuthority())
		{
			SaveSmoothing(*M);
			M->bNetworkAlwaysReplicateTransformUpdateTimestamp = true;
		}
		if (It->GetLocalRole() != ROLE_SimulatedProxy || IsServer()) { continue; }
		SaveSmoothing(*M);
		if (!M->bObserverResearchEnabled || M->bAdaptiveSmoothing != (Mode == 2))
		{
			M->ResetObserverResearchState();
			UE_LOG(LogObserverSmoothingRecorder, Display, TEXT("[A+C] %s observer mode=%d"), *It->GetName(), Mode);
		}
		M->bObserverResearchEnabled = true; M->bAdaptiveSmoothing = Mode == 2;
		M->bAdaptiveTime = true; M->bRateLimit = false; M->bInterpBuffer = false;
		M->JitterGain = 7.6f; M->JitterDeadZone = 0.010f; M->MaxSmoothTime = 0.25f;
		M->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
		M->NetworkSimulatedSmoothLocationTime = 0.06f;
		if (M->HasPredictionData_Client()) { M->GetPredictionData_Client_Character()->SmoothNetUpdateTime = M->ComputeSmoothTime(); }
	}
	for (auto It = OriginalSmoothing.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
}

void UObserverSmoothingRecordingSubsystem::ApplySmoothingOverrides()
{
	if (IsServer()) { return; }
	const int32 Mode = CVarRbSmoothMode.GetValueOnGameThread();
	const float Time = CVarRbSmoothTime.GetValueOnGameThread();
	if (Mode < 0 && Time <= 0.f) { RestoreAllSmoothing(); return; }
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		UCharacterMovementComponent* Movement = It->GetCharacterMovement();
		if (!Movement || !It->IsA<AObserverSmoothingCharacter>() || It->GetLocalRole() != ROLE_SimulatedProxy) { continue; }
		UObserverSmoothingMovementComponent* Rubber = Cast<UObserverSmoothingMovementComponent>(Movement);
		if (!Rubber) { continue; }
		SaveSmoothing(*Rubber);
		Rubber->bObserverResearchEnabled = true;
		if (Mode == 4)
		{
			Movement->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
			if (Rubber)
			{
				Rubber->bAdaptiveSmoothing = false;
				Rubber->bInterpBuffer = true;
				Rubber->bBufferAdaptive = CVarRbBufAdaptive.GetValueOnGameThread() != 0;
				auto Keep = [](float Value, float& Target) { if (Value >= 0.f) { Target = Value; } };
				Keep(CVarRbBufDelay.GetValueOnGameThread(), Rubber->BufferDelay);
				Keep(CVarRbBufGain.GetValueOnGameThread(), Rubber->BufferJitterGain);
				Keep(CVarRbBufBase.GetValueOnGameThread(), Rubber->BufferBaseDelay);
			}
		}
		else if (Mode == 3)
		{
			Movement->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
			if (Rubber)
			{
				Rubber->bInterpBuffer = false;
				Rubber->bAdaptiveSmoothing = true;
				Rubber->bAdaptiveTime = CVarRbAdaUseTime.GetValueOnGameThread() != 0;
				Rubber->bRateLimit = CVarRbAdaUseRate.GetValueOnGameThread() != 0;
				auto Keep = [](float Value, float& Target) { if (Value >= 0.f) { Target = Value; } };
				Keep(CVarRbAdaGain.GetValueOnGameThread(), Rubber->JitterGain);
				Keep(CVarRbAdaDeadZone.GetValueOnGameThread(), Rubber->JitterDeadZone);
				Keep(CVarRbAdaMaxTime.GetValueOnGameThread(), Rubber->MaxSmoothTime);
				Keep(CVarRbAdaCatchUp.GetValueOnGameThread(), Rubber->MaxCatchUpSpeed);
				Keep(CVarRbAdaMaxOffset.GetValueOnGameThread(), Rubber->RateLimitMaxOffset);
			}
		}
		else if (Mode >= 0 && Mode <= 2)
		{
			Movement->NetworkSmoothingMode = static_cast<ENetworkSmoothingMode>(Mode);
			if (Rubber) { Rubber->bAdaptiveSmoothing = false; Rubber->bInterpBuffer = false; }
		}
		if (Time > 0.f)
		{
			Movement->NetworkSimulatedSmoothLocationTime = Time;
			// The property alone is not enough after prediction data exists (see AGE_AIReplicationCharacter::BeginPlay).
			// Adaptive sets the cached time itself on every correction (T0 = the property).
			if (!(Rubber && Rubber->bAdaptiveSmoothing))
			{
				if (FNetworkPredictionData_Client_Character* Data = Movement->GetPredictionData_Client_Character()) { Data->SmoothNetUpdateTime = Time; }
			}
		}
	}
}

void UObserverSmoothingRecordingSubsystem::StartRecording()
{
	RunId = CVarRbRunId.GetValueOnGameThread();
	Condition = CVarRbCondition.GetValueOnGameThread();
	RoleTag = IsServer() ? FString(TEXT("server")) : TEXT("client_") + ClientId();
	const FString Directory = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Experiments/ObserverSmoothing"), RbSafeName(RunId), RbSafeName(Condition)));
	IFileManager::Get().MakeDirectory(*Directory, true);
	if (IFileManager::Get().FileExists(*FPaths::Combine(Directory, RoleTag + TEXT("_meta.json"))))
	{
		BlockedKey = RunId + TEXT("/") + Condition;
		UE_LOG(LogObserverSmoothingRecorder, Error, TEXT("ObserverSmoothing recording %s already exists for %s. Use a new rb.RunId."), *Directory, *RoleTag);
		return;
	}
	const FString Readme = FPaths::Combine(Directory, TEXT("README.md"));
	if (!IFileManager::Get().FileExists(*Readme))
	{
		FFileHelper::SaveStringToFile(FString::Printf(
			TEXT("# ObserverSmoothing B recording\n\n")
			TEXT("- Generated by: UObserverSmoothingRecordingSubsystem (rb.Record 1)\n")
			TEXT("- Purpose: rubber-banding mitigation (B) baseline/adaptive smoothing measurement\n")
			TEXT("- Created (UTC): %s\n- RunId: %s\n- Condition: %s\n\n")
			TEXT("## Files and usage\n\n")
			TEXT("- server_samples.csv: authoritative character positions (server process)\n")
			TEXT("- client_<Id>_samples.csv: what each client shows (capsule and mesh/visual) per frame, with smoothing settings\n")
			TEXT("- client_<Id>_corrections.csv: every simulated-proxy correction received on that client\n")
			TEXT("- <role>_script.csv: scripted input step marks; <role>_meta.json: emulation and smoothing settings actually in effect\n")
			TEXT("- Analyse with Tools/Analysis/C_ObserverSmoothing/rubberband_metrics.py <this RunId folder>\n\n")
			TEXT("## Result and retention\n\n")
			TEXT("Written when recording starts; does not indicate success. Check each *_meta.json Outcome. Keep raw CSVs with reports.\n"),
			*FDateTime::UtcNow().ToIso8601(), *RunId, *Condition), *Readme, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	if (!Files.Open(Directory, 4096)) { BlockedKey = RunId + TEXT("/") + Condition; return; }
	bRecording = true; FlushTime = FPlatformTime::Seconds(); RecordingStartTime = FlushTime; Corrections.Reset();
	WriteMeta(TEXT("Recording"));
	UE_LOG(LogObserverSmoothingRecorder, Log, TEXT("ObserverSmoothing recording started: %s (%s)"), *Directory, *RoleTag);
}

void UObserverSmoothingRecordingSubsystem::StopRecording(const FString& Reason)
{
	if (!bRecording) { return; }
	if (Reason == TEXT("WriteFailed"))
	{
		BlockedKey = RunId + TEXT("/") + Condition;
		UE_LOG(LogObserverSmoothingRecorder, Error, TEXT("ObserverSmoothing recording failed for %s. Use a new rb.RunId (files are never mixed)."), *BlockedKey);
	}
	Files.Flush();
	WriteMeta(Reason);
	Files.Close();
	bRecording = false;
	UE_LOG(LogObserverSmoothingRecorder, Log, TEXT("ObserverSmoothing recording stopped (%s, %s)"), *RoleTag, *Reason);
}

void UObserverSmoothingRecordingSubsystem::Deinitialize()
{
	StopRecording(TEXT("WorldEnd"));
	RestoreAllSmoothing();
	for (const auto& Pair : OriginalSpeeds) { if (auto* M = Pair.Key.Get()) { M->MaxWalkSpeed = Pair.Value; } }
	OriginalSpeeds.Reset();
	Super::Deinitialize();
}

void UObserverSmoothingRecordingSubsystem::SampleCharacters(float DeltaTime)
{
	const double Host = FPlatformTime::Seconds(), Server = ServerTime();
	const bool bServer = IsServer();
	const FString Id = bServer ? FString(TEXT("Server")) : ClientId();
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const ACharacter& Character = **It;
		if (!Character.IsA<AObserverSmoothingCharacter>()) { continue; }
		const int32 PlayerId = RbPlayerIdOf(Character);
		const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
		if (PlayerId < 0 || !Movement) { continue; }
		const FString Common = FString::Printf(TEXT("%s,%s,%s,%s,%d,%s,%.6f,%.6f,%llu,%.3f"),
			*FSharpRecordingFiles::Csv(RunId), *FSharpRecordingFiles::Csv(Condition), bServer ? TEXT("Server") : TEXT("Client"),
			*Id, PlayerId, *RbNetRoleName(Character.GetLocalRole()), Host, Server, static_cast<unsigned long long>(GFrameCounter), DeltaTime * 1000.f);
		if (bServer)
		{
			Files.Add(TEXT("server_samples.csv"), RbSampleHeader + TEXT(",PosX,PosY,PosZ,VelX,VelY,VelZ,MovementMode"),
				Common + TEXT(",") + RbVec(Character.GetActorLocation()) + TEXT(",") + RbVec(Movement->Velocity)
				+ FString::Printf(TEXT(",%u"), static_cast<uint8>(Movement->MovementMode)));
			continue;
		}
		const FCorrectionState* State = Corrections.Find(PlayerId);
		const UObserverSmoothingMovementComponent* Rubber = Cast<UObserverSmoothingMovementComponent>(Movement);
		FVector Ghost;
		Files.Add(RoleTag + TEXT("_samples.csv"),
			RbSampleHeader + TEXT(",CapsuleX,CapsuleY,CapsuleZ,VisualX,VisualY,VisualZ,VelX,VelY,VelZ,SmoothingMode,SmoothLocationTime,CorrectionCount,LastCorrectionDist,Variant,Jitter,RateLimited,GhostX,GhostY,GhostZ"),
			Common + TEXT(",") + RbVec(Character.GetActorLocation()) + TEXT(",") + RbVec(RbVisualLocation(Character)) + TEXT(",") + RbVec(Movement->Velocity)
			+ FString::Printf(TEXT(",%d,%.4f,%d,%.4f,%s,%.5f,%d"), static_cast<int32>(Movement->NetworkSmoothingMode), RbEffectiveSmoothTime(*Movement),
				State ? State->Count : 0, State ? State->LastDistance : 0.f, *RbVariant(*Movement),
				Rubber ? Rubber->GetJitter() : -1.f, Rubber && Rubber->WasRateLimited() ? 1 : 0)
			+ (Rubber && Rubber->GetGhostLocation(Ghost) ? TEXT(",") + RbVec(Ghost) : FString(TEXT(",,,"))));
	}
}

void UObserverSmoothingRecordingSubsystem::RecordCorrection(const ACharacter& Character, const FVector& OldLocation, const FVector& NewLocation,
	float Speed, float ServerStateTime, float Jitter, float ArrivalGap)
{
	if (!bRecording || IsServer() || !ObserverSmoothingResearchScope::IsC(GetWorld()) || !Character.IsA<AObserverSmoothingCharacter>()) { return; }
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	const float Distance = FVector::Dist(OldLocation, NewLocation);
	FCorrectionState& State = Corrections.FindOrAdd(RbPlayerIdOf(Character));
	++State.Count; State.LastDistance = Distance;
	// Engine rule: corrections beyond NetworkNoSmoothUpdateDistance are applied without smoothing (a visible teleport).
	const bool bNoSmooth = Movement && Distance > Movement->NetworkNoSmoothUpdateDistance;
	Files.Add(RoleTag + TEXT("_corrections.csv"),
		TEXT("RunId,Condition,ClientId,PlayerId,HostTime,ServerTime,ServerStateTime,OldX,OldY,OldZ,NewX,NewY,NewZ,Distance,Speed,SmoothingMode,SmoothLocationTime,NoSmoothDistance,NoSmooth,Count,Variant,Jitter,ArrivalGap"),
		FString::Printf(TEXT("%s,%s,%s,%d,%.6f,%.6f,%.6f,%s,%s,%.4f,%.4f,%d,%.4f,%.2f,%d,%d,%s,%.5f,%.5f"),
			*FSharpRecordingFiles::Csv(RunId), *FSharpRecordingFiles::Csv(Condition), *ClientId(), RbPlayerIdOf(Character),
			FPlatformTime::Seconds(), ServerTime(), ServerStateTime, *RbVec(OldLocation), *RbVec(NewLocation), Distance, Speed,
			Movement ? static_cast<int32>(Movement->NetworkSmoothingMode) : -1, Movement ? RbEffectiveSmoothTime(*Movement) : -1.f,
			Movement ? Movement->NetworkNoSmoothUpdateDistance : -1.f, bNoSmooth, State.Count,
			Movement ? *RbVariant(*Movement) : TEXT("?"), Jitter, ArrivalGap));
}

void UObserverSmoothingRecordingSubsystem::RecordScriptEvent(const APawn& Pawn, const FString& Event, int32 Loop, int32 StepIndex, FName StepName)
{
	if (!bRecording || !ObserverSmoothingResearchScope::IsC(GetWorld()) || !Pawn.IsA<AObserverSmoothingCharacter>()) { return; }
	Files.Add(RoleTag + TEXT("_script.csv"),
		TEXT("RunId,Condition,PlayerId,HostTime,ServerTime,Event,Loop,StepIndex,StepName,PosX,PosY,PosZ"),
		FString::Printf(TEXT("%s,%s,%d,%.6f,%.6f,%s,%d,%d,%s,%s"),
			*FSharpRecordingFiles::Csv(RunId), *FSharpRecordingFiles::Csv(Condition), RbPlayerIdOf(Pawn), FPlatformTime::Seconds(), ServerTime(),
			*FSharpRecordingFiles::Csv(Event), Loop, StepIndex, *FSharpRecordingFiles::Csv(StepName.ToString()), *RbVec(Pawn.GetActorLocation())));
}

void UObserverSmoothingRecordingSubsystem::WriteMeta(const FString& Outcome) const
{
	const UWorld* World = GetWorld();
	FString Emulation = TEXT("{}");
#if DO_ENABLE_NET_TEST
	if (const UNetDriver* Driver = World ? World->GetNetDriver() : nullptr)
	{
		const FPacketSimulationSettings& S = Driver->PacketSimulationSettings;
		Emulation = FString::Printf(TEXT("{\"PktLag\":%d,\"PktLagVariance\":%d,\"PktLagMin\":%d,\"PktLagMax\":%d,\"PktLoss\":%d,")
			TEXT("\"PktIncomingLagMin\":%d,\"PktIncomingLagMax\":%d,\"PktIncomingLoss\":%d}"),
			S.PktLag, S.PktLagVariance, S.PktLagMin, S.PktLagMax, S.PktLoss, S.PktIncomingLagMin, S.PktIncomingLagMax, S.PktIncomingLoss);
	}
#endif
	const FString Json = FString::Printf(
		TEXT("{\n  \"RunId\": \"%s\",\n  \"Condition\": \"%s\",\n  \"Role\": \"%s\",\n  \"NetMode\": %d,\n  \"ProcessId\": %u,\n")
		TEXT("  \"WrittenUtc\": \"%s\",\n  \"Outcome\": \"%s\",\n  \"SmoothModeOverride\": %d,\n  \"SmoothLocationTimeOverride\": %.4f,\n")
		TEXT("  \"Adaptive\": {\"UseTime\":%d,\"UseRate\":%d,\"Gain\":%.3f,\"DeadZone\":%.4f,\"MaxTime\":%.3f,\"CatchUpSpeed\":%.1f,\"MaxOffset\":%.1f},\n")
		TEXT("  \"PacketSimulation\": %s\n}\n"),
		*RunId.ReplaceCharWithEscapedChar(), *Condition.ReplaceCharWithEscapedChar(), *RoleTag, World ? static_cast<int32>(World->GetNetMode()) : -1,
		FPlatformProcess::GetCurrentProcessId(), *FDateTime::UtcNow().ToIso8601(), *Outcome,
		CVarRbSmoothMode.GetValueOnGameThread(), CVarRbSmoothTime.GetValueOnGameThread(),
		CVarRbAdaUseTime.GetValueOnGameThread(), CVarRbAdaUseRate.GetValueOnGameThread(), CVarRbAdaGain.GetValueOnGameThread(),
		CVarRbAdaDeadZone.GetValueOnGameThread(), CVarRbAdaMaxTime.GetValueOnGameThread(), CVarRbAdaCatchUp.GetValueOnGameThread(),
		CVarRbAdaMaxOffset.GetValueOnGameThread(), *Emulation);
	FFileHelper::SaveStringToFile(Json, *FPaths::Combine(Files.GetDirectory(), RoleTag + TEXT("_meta.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
