#include "Research/StateSync/Telemetry/SprintTrialReport.h"

#if WITH_EDITOR && DO_ENABLE_NET_TEST

#include "Research/StateSync/Diagnostics/RubberBandingCaptureSubsystem.h"
#include "Research/StateSync/Diagnostics/RubberBandingSweep.h"
#include "Research/StateSync/Telemetry/SprintTrialCapture.h"
#include "Research/StateSync/Movement/SprintTrialCharacter.h"
#include "SprintTrialProfile.h"
#include "Research/StateSync/Movement/SprintTrialInput.h"
#include "Research/StateSync/Telemetry/SprintTrialVideo.h"
#include "SprintTapCompare.h"
#include "Research/StateSync/Telemetry/SprintTapReport.h"
#include "Research/ObserverSmoothing/Core/ObserverSmoothingResearchScope.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Research/SharpMovement/Measurement/SharpRecordingFiles.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/OverlapResult.h"
#include "Engine/PlayerStartPIE.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameNetworkManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Crc.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "Serialization/JsonSerializer.h"
#include "Trace/Trace.h"

DEFINE_LOG_CATEGORY_STATIC(LogSprintTrialConsole, Log, All);

namespace
{
	constexpr const TCHAR* Usage =
		TEXT("SprintTrial.Run <SeparateRpc|MoveData> [Network] [Scenario] [Block] | CmcWalk Matrix [Block] | ProfileReport <batch-folder>");
	constexpr const TCHAR* VideoUsage = TEXT("SprintTrial.Video <SeparateRpc|MoveData|MoveDataBit>");

	void Announce(const FString& Message)
	{
		UE_LOG(LogSprintTrialConsole, Display, TEXT("%s"), *Message);
		if (GEngine) { GEngine->AddOnScreenDebugMessage(INDEX_NONE, 8.f, FColor::Cyan, Message); }
	}

	struct FOptions
	{
		FString Variant;
		FString Network = TEXT("Fixed50");
		FString Scenario = TEXT("Straight");
		int32 Block = 1;
		FIntVector Emulation = FIntVector(50, 50, 0);
		bool bProfile = false;
		bool bVideo = false;
		bool bTapCompare = false;

		bool ParseMatrix(TArray<FString> Args, const TCHAR* MatrixVariant)
		{
			Variant = MatrixVariant;
			const bool bWalk = Variant == TEXT("CmcWalk");
			Scenario = bWalk ? TEXT("Walk") : TEXT("Toggle");
			if (!bWalk && Args.Num() >= 2 && Args[Args.Num() - 2] == TEXT("Profile"))
			{
				const FString Pattern = Args.Pop();
				if (Pattern != TEXT("Toggle") && Pattern != TEXT("Hold") && Pattern != TEXT("Tap") && Pattern != TEXT("TapSweep")) { return false; }
				Scenario = Pattern;
			}
			bProfile = bWalk || (!Args.IsEmpty() && Args.Last() == TEXT("Profile"));
			if (bProfile && !bWalk) { Args.Pop(); }
			return Args.IsEmpty() || (Args.Num() == 1 && LexTryParseString(Block, *Args[0]) && Block >= 1 && Block <= 10000);
		}

		bool Parse(const TArray<FString>& Args)
		{
			if (Args.IsEmpty() || Args.Num() > 4)
			{
				return false;
			}
			if (Args[0] == TEXT("SeparateRpc")) { Variant = TEXT("SeparateRpc"); }
			else if (Args[0] == TEXT("MoveData")) { Variant = TEXT("MoveData"); }
			else { return false; }

			if (Args.IsValidIndex(1))
			{
				if (Args[1] == TEXT("Local")) { Network = TEXT("Local"); Emulation = FIntVector::ZeroValue; }
				else if (Args[1] == TEXT("Fixed50")) { Network = TEXT("Fixed50"); }
				else if (Args[1] == TEXT("Fixed100")) { Network = TEXT("Fixed100"); Emulation = FIntVector(100, 100, 0); }
				else if (Args[1] == TEXT("Jitter")) { Network = TEXT("Jitter"); Emulation = FIntVector(50, 100, 0); }
				else if (Args[1] == TEXT("Loss")) { Network = TEXT("Loss"); Emulation = FIntVector(50, 50, 2); }
				else { return false; }
			}
			if (Args.IsValidIndex(2))
			{
				if (Args[2] == TEXT("Straight")) { Scenario = TEXT("Straight"); }
				else if (Args[2] == TEXT("Turn90")) { Scenario = TEXT("Turn90"); }
				else if (Args[2] == TEXT("Toggle")) { Scenario = TEXT("Toggle"); }
				else { return false; }
			}
			return !Args.IsValidIndex(3) || (LexTryParseString(Block, *Args[3]) && Block >= 1 && Block <= 10000);
		}

	};


	FIntVector4 NetworkTotals(const APlayerController* Controller)
	{
		const UNetConnection* Connection = Controller ? Controller->GetNetConnection() : nullptr;
		return Connection ? FIntVector4(Connection->InTotalBytes, Connection->OutTotalBytes,
			Connection->InTotalPackets, Connection->OutTotalPackets) : FIntVector4(0);
	}

	struct FSuspendedPawn
	{
		TWeakObjectPtr<ACharacter> Original;
		bool bFoundOriginal = false;
		bool bHiddenBefore = false;
		bool bCollisionBefore = false;
		bool bMoveTickBefore = false;
		bool bAlwaysRelevantBefore = false;

		void SuspendOriginal(ACharacter* Character)
		{
			if (!Character || bFoundOriginal) { return; }
			Original = Character;
			bFoundOriginal = true;
			bHiddenBefore = Character->IsHidden();
			bCollisionBefore = Character->GetActorEnableCollision();
			bMoveTickBefore = Character->GetCharacterMovement()->IsComponentTickEnabled();
			bAlwaysRelevantBefore = Character->bAlwaysRelevant;
			if (Character->HasAuthority()) { Character->bAlwaysRelevant = true; }
			Character->SetActorHiddenInGame(true);
			Character->SetActorEnableCollision(false);
			Character->GetCharacterMovement()->SetComponentTickEnabled(false);
		}

		void RestoreOriginal() const
		{
			if (ACharacter* Character = Original.Get())
			{
				if (Character->HasAuthority()) { Character->bAlwaysRelevant = bAlwaysRelevantBefore; }
				Character->SetActorHiddenInGame(bHiddenBefore);
				Character->SetActorEnableCollision(bCollisionBefore);
				Character->GetCharacterMovement()->SetComponentTickEnabled(bMoveTickBefore);
			}
		}
	};

	struct FParticipant : FSuspendedPawn
	{
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<UNetDriver> Driver;
		TWeakObjectPtr<USprintTrialCapture> Capture;
		TWeakObjectPtr<ASprintTrialCharacter> Subject;
		TWeakObjectPtr<AActor> OriginalView;
		FPacketSimulationSettings NetworkBefore;
		FSuspendedPawn ObserverAvatar;
		bool bOpened = false;

		bool Configure(UWorld& InWorld)
		{
			World = &InWorld;
			Driver = InWorld.GetNetDriver();
			Capture = USprintTrialCapture::Find(&InWorld);
			if (!Driver.IsValid() || !Capture.IsValid() || IsRubberBandingSweepActive(&InWorld)
				|| URubberBandingCaptureSubsystem::GetActive(&InWorld) || Capture->IsRecording())
			{
				return false;
			}
			NetworkBefore = Driver->PacketSimulationSettings;
			return true;
		}
	};

	ACharacter* FindPlayerCharacter(UWorld& World, int32 PlayerId)
	{
		for (TActorIterator<ACharacter> It(&World); It; ++It)
		{
			if (It->GetPlayerState() && It->GetPlayerState()->GetPlayerId() == PlayerId) { return *It; }
		}
		return nullptr;
	}

	constexpr int32 JitterSettings[] = {100, 200, 300};
	constexpr int32 LossSettings[] = {0, 10, 20};
	constexpr int32 BaseLagMs = 50;

	struct FMatrixCell
	{
		int32 Jitter;
		int32 Loss;
		int32 TapMs = INDEX_NONE;
		FString Outcome = TEXT("Pending");
		FString Detail;
		FString AttemptId;

		FString Name() const
		{
			const FString Network = FString::Printf(TEXT("Jitter%dLoss%d"), Jitter, Loss);
			return TapMs == INDEX_NONE ? Network : Network + FString::Printf(TEXT("-Tap%d"), TapMs);
		}
	};

	enum class ETrialStage : uint8 { Idle, Replicating, Connecting, Warmup, Running, Drain, NextCell, CellFailed };

	class FTrialLauncher
	{
	public:
		void Run(const TArray<FString>& Args, UWorld* World)
		{
			if (!Args.IsEmpty() && Args[0] == TEXT("CmcWalk"))
			{
				if (Args.Num() < 2 || Args[1] != TEXT("Matrix")) { Announce(Usage); return; }
				TArray<FString> MatrixArgs = Args;
				MatrixArgs.RemoveAt(0, 2);
				Start(MatrixArgs, World, TEXT("CmcWalk"));
				return;
			}
			if (!Args.IsEmpty() && Args[0] == TEXT("ProfileReport"))
			{
				if (Stage != ETrialStage::Idle || UE::Trace::IsTracing())
				{
					Announce(TEXT("Wait for recording and trace shutdown to complete before rebuilding a profile."));
					return;
				}
				if (Args.Num() != 2 || !Args[1].StartsWith(TEXT("20")) || !Args[1].Contains(TEXT("-SprintMatrix-"))
					|| FPaths::GetCleanFilename(Args[1]) != Args[1] || !FPaths::ValidatePath(Args[1]))
				{
					Announce(Usage);
					return;
				}
				FString Result;
				FSprintTrialProfile::AnalyzeBatch(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tasks"), Args[1]), Result, true);
				Announce(Result);
				return;
			}
			Start(Args, World, nullptr);
		}

		void RunVideo(const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 1 || (Args[0] != TEXT("SeparateRpc") && Args[0] != TEXT("MoveData") && Args[0] != TEXT("MoveDataBit")))
			{
				Announce(VideoUsage);
				return;
			}
			Start(Args, World, *Args[0], true);
		}

		void RunTapCompare(const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() > 1 || (Args.Num() && Args[0] != TEXT("1") && Args[0] != TEXT("6")))
			{
				Announce(TEXT("SprintTrial.TapCompare [1|6]"));
				return;
			}
			const int32 Blocks = Args.IsEmpty() || Args[0] == TEXT("6") ? 6 : 1;
			Start(Args, World, TEXT("SeparateRpc"), true, Blocks);
		}

		void ToggleVideoOverlay(const TArray<FString>& Args, UWorld* World)
		{
			if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_Client
				|| Args.Num() != 1 || (Args[0] != TEXT("on") && Args[0] != TEXT("off")))
			{
				Announce(TEXT("Enter SprintTrial.VideoOverlay on or off in the owning PIE client."));
				return;
			}
			if (Options.bVideo && Stage != ETrialStage::Idle && World != Owner.World.Get()) { return; }
			OverlayOffWorld = Args[0] == TEXT("off") ? World : nullptr;
		}

		void Start(const TArray<FString>& Args, UWorld* World, const TCHAR* MatrixVariant, bool bVideo = false, int32 TapBlocks = 0)
		{
			if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_Client)
			{
				Announce(TEXT("Enter the command in a running PIE client. Use Play As Client, 2 players, and Run Under One Process."));
				return;
			}
			if (Stage != ETrialStage::Idle)
			{
				Announce(FString::Printf(TEXT("Sprint trial %s is already running. Enter SprintTrial.Close to cancel."), *BatchId));
				return;
			}
			Options = FOptions();
			if (bVideo)
			{
				Options.bVideo = true;
				Options.Variant = MatrixVariant;
				Options.Scenario = TEXT("Video");
				if (TapBlocks)
				{
					Options.bTapCompare = true;
					Options.Scenario = TEXT("TapCompare");
				}
			}
			else if (MatrixVariant)
			{
				if (!Options.ParseMatrix(Args, MatrixVariant))
				{
					Announce(Usage);
					return;
				}
			}
			else if (!Options.Parse(Args))
			{
				Announce(Usage);
				return;
			}
			if (Options.bProfile || Options.bTapCompare || (bVideo && Options.Variant == TEXT("MoveDataBit")))
			{
				const IConsoleVariable* PackedMoves = IConsoleManager::Get().FindConsoleVariable(TEXT("p.NetUsePackedMovementRPCs"));
				if (!PackedMoves || PackedMoves->GetInt() == 0)
				{
					Announce(TEXT("This sprint trial requires p.NetUsePackedMovementRPCs 1."));
					return;
				}
			}

			TArray<UWorld*> Servers, OtherClients;
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				UWorld* Candidate = Context.World();
				if (!Candidate || Candidate == World || Candidate->WorldType != EWorldType::PIE) { continue; }
				if (Candidate->GetNetMode() == NM_DedicatedServer) { Servers.Add(Candidate); }
				if (Candidate->GetNetMode() == NM_Client) { OtherClients.Add(Candidate); }
			}
			if (Servers.Num() != 1 || OtherClients.Num() != 1)
			{
				Announce(TEXT("Use two PIE players with Play As Client and Run Under One Process."));
				return;
			}
			Owner = FParticipant();
			Observer = FParticipant();
			Server = FParticipant();
			if (!Owner.Configure(*World) || !Observer.Configure(*OtherClients[0]) || !Server.Configure(*Servers[0]))
			{
				Announce(TEXT("Wait for both PIE clients to connect and finish any active movement recording."));
				return;
			}

			APlayerController* Local = World->GetFirstPlayerController();
			APlayerController* Viewer = OtherClients[0]->GetFirstPlayerController();
			auto* LocalPawn = Local ? Cast<ACharacter>(Local->GetPawn()) : nullptr;
			const APlayerState* PlayerState = Local ? Local->PlayerState.Get() : nullptr;
			if (!LocalPawn || !Local->PlayerCameraManager || !PlayerState || !Viewer || !Viewer->GetPawn() || LocalPawn->GetLocalRole() != ROLE_AutonomousProxy
				|| !LocalPawn->GetCharacterMovement()->IsMovingOnGround() || !LocalPawn->GetVelocity().IsNearlyZero(1.f))
			{
				Announce(TEXT("Stand still on the floor in the PIE client before starting."));
				return;
			}
			APlayerController* Authority = nullptr;
			for (auto It = Servers[0]->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* Candidate = It->Get();
				if (Candidate && Candidate->PlayerState && Candidate->PlayerState->GetPlayerId() == PlayerState->GetPlayerId())
				{
					Authority = Candidate;
					break;
				}
			}
			auto* AuthorityPawn = Authority ? Cast<ACharacter>(Authority->GetPawn()) : nullptr;
			if (!AuthorityPawn || !AuthorityPawn->GetCharacterMovement()->IsMovingOnGround() || !AuthorityPawn->GetVelocity().IsNearlyZero(1.f))
			{
				Announce(TEXT("Wait for the server copy of the character to stop on the floor."));
				return;
			}
			auto* OwnerOnObserver = FindPlayerCharacter(*OtherClients[0], PlayerState->GetPlayerId());
			ACharacter* ViewerOnOwner = nullptr;
			ACharacter* ViewerOnServer = nullptr;
			auto* ViewerPawn = Cast<ACharacter>(Viewer->GetPawn());
			if (Options.bTapCompare)
			{
				if (Viewer->PlayerState)
				{
					const int32 ViewerId = Viewer->PlayerState->GetPlayerId();
					ViewerOnOwner = FindPlayerCharacter(*World, ViewerId);
					ViewerOnServer = FindPlayerCharacter(*Servers[0], ViewerId);
				}
				if (!ViewerPawn || !ViewerOnServer || ViewerOnServer == AuthorityPawn || !ViewerOnOwner || !OwnerOnObserver)
				{
					Announce(TEXT("Wait for both Lv_Jang player characters to replicate before starting TapCompare."));
					return;
				}
			}

			Cells.Reset();
			TapPlan.Reset();
			bTapOutputFailed = false;
			CellIndex = 0;
			BatchId.Reset();
			bTookPossession = false;
			Command = Options.Variant == TEXT("CmcWalk") ? TEXT("SprintTrial.Run CmcWalk Matrix")
				: MatrixVariant ? FString(TEXT("SprintTrial.")) + MatrixVariant : TEXT("SprintTrial.Run");
			if (Options.bTapCompare)
			{
				Command = TEXT("SprintTrial.TapCompare");
				if (!Args.IsEmpty()) { Command += TEXT(" ") + Args[0]; }
			}
			else if (bVideo) { Command = FString(TEXT("SprintTrial.Video ")) + Options.Variant; }
			else if (!Args.IsEmpty()) { Command += TEXT(" ") + FString::Join(Args, TEXT(" ")); }
			StartFoot = AuthorityPawn->GetActorLocation();
			StartFoot.Z -= AuthorityPawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Camera = Local->PlayerCameraManager->GetCameraCacheView();
			Camera.Location -= LocalPawn->GetActorLocation();
			Heading = FRotator(0, MatrixVariant ? Camera.Rotation.Yaw : Local->GetControlRotation().Yaw, 0);
			if (Options.bTapCompare)
			{
				if (UWorld::RemovePIEPrefix(Servers[0]->GetOutermost()->GetName()) != TEXT("/Game/Research/StateSync/Maps/Lv_Jang"))
				{
					Announce(TEXT("Open /Game/Research/StateSync/Maps/Lv_Jang for TapCompare."));
					return;
				}
				StartFoot = SprintTapCompare::StartFoot();
				Heading = SprintTapCompare::Heading();
				TapPlan = SprintTapCompare::Plan(TapBlocks);
			}
			else if (bVideo)
			{
				if (!ResolveVideoStart(*Authority, *AuthorityPawn)) { return; }
			}
			if (MatrixVariant && !PrepareBatch())
			{
				Announce(TEXT("Could not create the sprint matrix output."));
				return;
			}
			FString ProfileError;
			if (Options.bProfile && !Profile.Start(BatchDirectory, ProfileError))
			{
				SaveBatch(ProfileError);
				Announce(ProfileError);
				return;
			}
			OwnerController = Local;
			ObserverController = Viewer;
			ServerController = Authority;
			OtherServerController.Reset();
			if (Viewer->PlayerState)
			{
				for (auto It = Servers[0]->GetPlayerControllerIterator(); It; ++It)
				{
					auto* Candidate = It->Get();
					if (Candidate && Candidate != Authority && Candidate->PlayerState
						&& Candidate->PlayerState->GetPlayerId() == Viewer->PlayerState->GetPlayerId())
					{
						OtherServerController = Candidate;
						break;
					}
				}
			}
			OriginalControlRotation = Local->GetControlRotation();
			OriginalServerRotation = Authority->GetControlRotation();
			Owner.OriginalView = Local->GetViewTarget();
			Observer.OriginalView = Viewer->GetViewTarget();
			if (Options.bTapCompare)
			{
				PreviousTapMaxFps = GEngine->GetMaxFPS();
				GEngine->SetMaxFPS(60.f);
				OverlayOffWorld.Reset();
				TapTimeline = TEXT("Owner and observer connected");
				TapCard.Reset();
			}
			if (bVideo) { BeginVideoPresentation(*Local, *Viewer); }
			else { ClearVideoPresentation(false); }
			Owner.SuspendOriginal(LocalPawn);
			Observer.SuspendOriginal(OwnerOnObserver);
			Server.SuspendOriginal(AuthorityPawn);
			if (Options.bTapCompare)
			{
				UE_LOG(LogSprintTrialConsole, Display, TEXT("TapCompare start foot %s | parked owner %s at %s | parked observer %s at %s"),
					*StartFoot.ToString(), *AuthorityPawn->GetName(), *AuthorityPawn->GetActorLocation().ToString(),
					*ViewerOnServer->GetName(), *ViewerOnServer->GetActorLocation().ToString());
				Owner.ObserverAvatar.SuspendOriginal(ViewerOnOwner);
				Observer.ObserverAvatar.SuspendOriginal(ViewerPawn);
				Server.ObserverAvatar.SuspendOriginal(ViewerOnServer);
			}
			SetNetwork(FPacketSimulationSettings());
			Stage = ETrialStage::NextCell;
			Deadline = FPlatformTime::Seconds();
			Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FTrialLauncher::Tick));
			PreTick = FWorldDelegates::OnWorldPreActorTick.AddRaw(this, &FTrialLauncher::OnWorldTick);
			PIEEnded = FEditorDelegates::PrePIEEnded.AddRaw(this, &FTrialLauncher::OnPIEEnded);
		}

		void Cancel(UWorld* World)
		{
			if (Stage != ETrialStage::Idle && World && (World == Owner.World.Get() || World == Observer.World.Get()))
			{
				Stop(TEXT("Cancelled from a PIE client."), true);
			}
		}

	private:
		bool ResolveVideoStart(const APlayerController& Controller, const ACharacter& Pawn)
		{
			UWorld* World = Controller.GetWorld();
			if (UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) != TEXT("/Game/Research/StateSync/Maps/Lv_Jang"))
			{
				Announce(TEXT("Open /Game/Research/StateSync/Maps/Lv_Jang before running SprintTrial.Video."));
				return false;
			}
			const auto* Start = Cast<APlayerStart>(Controller.StartSpot.Get());
			if (!Start || Start->IsA<APlayerStartPIE>())
			{
				Announce(TEXT("The owning controller has no level Player Start. In PIE, spawn at Default Player Start."));
				return false;
			}
			const double HalfHeight = Pawn.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector Origin = Start->GetActorLocation();
			FCollisionQueryParams Query(SCENE_QUERY_STAT(SprintVideoStart), false, &Pawn);
			Query.AddIgnoredActor(Start);
			FHitResult Ground;
			if (!World->LineTraceSingleByChannel(Ground, Origin, Origin - FVector(0, 0, 3. * HalfHeight), ECC_Pawn, Query)
				|| !Pawn.GetCharacterMovement()->IsWalkable(Ground))
			{
				Announce(FString::Printf(TEXT("No walkable floor below Player Start %s."), *Start->GetName()));
				return false;
			}
			StartFoot = Ground.ImpactPoint;
			Heading = FRotator(0, Start->GetActorRotation().Yaw, 0);
			VideoStartName = Start->GetName();
			return true;
		}

		void BeginVideoPresentation(APlayerController& Local, APlayerController& Viewer)
		{
			ClearVideoPresentation(false);
			VideoOwner = &Local;
			VideoObserver = &Viewer;
			VideoHeader = Options.Variant;
			VideoConditions.Reset();
			VideoProgress = TEXT("Preparing");
			VideoCount = 0;
			VideoHud = AHUD::OnHUDPostRender.AddRaw(this, &FTrialLauncher::DrawVideoHud);
			VideoWorldTick = FWorldDelegates::OnWorldPostActorTick.AddRaw(this, &FTrialLauncher::DrawVideoWorld);
			VideoPIEEnded = FEditorDelegates::PrePIEEnded.AddLambda([this](bool) { ClearVideoPresentation(true); });
		}

		void ClearVideoPresentation(bool bResetOverlay)
		{
			AHUD::OnHUDPostRender.Remove(VideoHud);
			FWorldDelegates::OnWorldPostActorTick.Remove(VideoWorldTick);
			FEditorDelegates::PrePIEEnded.Remove(VideoPIEEnded);
			VideoOwner.Reset();
			VideoObserver.Reset();
			if (bResetOverlay) { OverlayOffWorld.Reset(); }
		}

		void DrawVideoHud(AHUD* Hud, UCanvas* Canvas) const
		{
			const bool bOwner = Hud->GetOwningPlayerController() == VideoOwner.Get();
			if (!Canvas || !VideoOwner.IsValid() || OverlayOffWorld == VideoOwner->GetWorld()
				|| (!bOwner && Hud->GetOwningPlayerController() != VideoObserver.Get()))
			{
				return;
			}
			const auto Draw = [Canvas](const FString& Label, double X, double Y, const FLinearColor& Color)
			{
				Canvas->K2_DrawText(GEngine->GetMediumFont(), Label, FVector2D(X, Y), FVector2D(.9, .9),
					Color, 0.f, FLinearColor::Black, FVector2D::UnitVector, false, false, true, FLinearColor::Black);
			};
			Draw(bOwner ? TEXT("Autonomous Proxy | owner") : TEXT("Simulated Proxy | observer"), 16, 48, FLinearColor::White);
			Draw(VideoHeader, 16, 69, FLinearColor::White);
			Draw(VideoConditions, 16, 90, FLinearColor::White);
			Draw(VideoProgress, 16, 111, FLinearColor::White);
			if (Options.bTapCompare)
			{
				Draw(TapTimeline, 16, 153, FLinearColor::Yellow);
				if (!bOwner && Observer.Subject.IsValid())
				{
					Draw(FString::Printf(TEXT("Observer update gap %.1f ms | reverse mesh %.2f cm"),
						Observer.Subject->GetObserverUpdateGapMs(), Observer.Subject->GetObserverReverseCm()), 16, 174, FLinearColor(FColor::Cyan));
				}
				Draw(TEXT("Green server | Cyan capsule | Yellow mesh | Pink: owner before -> correction target"), 16, 197, FLinearColor::White);
				double Y = 220.;
				if (!TapCard.IsEmpty())
				{
					TArray<FString> Fields;
					TapCard.ParseIntoArray(Fields, TEXT(" | "), true);
					for (const FString& Field : Fields)
					{
						Draw(Field, 16, Y, FLinearColor::White);
						Y += 21.;
					}
				}
				if (Stage == ETrialStage::Idle)
				{
					Draw(TEXT("Results: Saved/Tasks/"), 16, Y, FLinearColor::White);
					Draw(FPaths::GetCleanFilename(BatchDirectory), 16, Y + 21., FLinearColor::White);
				}
				Draw(VideoInputStart.IsSet() ? FString::Printf(TEXT("Owner corrections [0,8s): %d"), CurrentVideoCount())
					: FString(TEXT("Owner corrections [0,8s): pending")), 16, 132, FLinearColor::White);
				return;
			}
			Draw(FString::Printf(TEXT("Owner corrections received: %d"), CurrentVideoCount()), 16, 132, FLinearColor::White);
			Draw(TEXT("Green: server"), 16, 165, FLinearColor::Green);
			Draw(TEXT("Cyan: client capsule"), 16, 186, FLinearColor(FColor::Cyan));
			Draw(TEXT("Yellow: client mesh"), 16, 207, FLinearColor::Yellow);
			if (bOwner) { Draw(TEXT("Magenta: before correction -> after replay"), 16, 228, FLinearColor(FColor::Magenta)); }
		}

		void DrawVideoWorld(UWorld* World, ELevelTick, float) const
		{
			if (Options.bTapCompare && World == Observer.World && Observer.Subject.IsValid()
				&& (Stage == ETrialStage::Running || Stage == ETrialStage::Drain))
			{
				Observer.Subject->SampleObserverMesh(Forward);
				if (Observer.Capture.IsValid())
				{
					Observer.Capture->Record(*Observer.Subject, TEXT("ObserverMeshSample"), 0.f, 0,
						Observer.Subject->GetTrialMeshCenter(), Observer.Subject->GetObserverReverseCm(),
						INDEX_NONE, Observer.Subject->GetObserverUpdateGapMs() / 1000.);
				}
			}
			if (!Options.bVideo || Stage == ETrialStage::Idle || OverlayOffWorld == Owner.World.Get() || !Server.Subject.IsValid()) { return; }
			const bool bOwner = World == Owner.World.Get();
			const ASprintTrialCharacter* Subject = bOwner ? Owner.Subject.Get() : Observer.Subject.Get();
			if (Subject && Subject->GetWorld() == World)
			{
				const auto* CorrectionOwner = (bOwner || Options.bTapCompare) ? Owner.Subject.Get() : nullptr;
				SprintTrialVideo::DrawPositions(*Subject, *Server.Subject.Get(), CorrectionOwner);
			}
		}

		int32 CurrentVideoCount() const
		{
			const auto* Subject = Options.bVideo && Stage != ETrialStage::Idle ? Owner.Subject.Get() : nullptr;
			return Subject ? CastChecked<USprintObservedMovement>(Subject->GetCharacterMovement())->GetVideoCorrectionCount() : VideoCount;
		}

		bool PrepareBatch()
		{
			BatchId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
			if (Options.bTapCompare)
			{
				BatchDirectory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tasks"),
					FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT("-TapCompare-") + BatchId.Left(8)));
				BatchReadme = FString::Printf(TEXT("# TapCompare (PIE-Dedicated)\n\nPurpose: compare one 100 ms sprint tap across four links and three movement encodings.\n")
					TEXT("Command: %s\nCreated (UTC): %s\n\nRead plan.csv for order, attempts.csv for outcomes and comparison.csv for paired measurements. ")
					TEXT("Each attempt contains a manifest, summary and role recordings. Retain the folder to reproduce the analysis.\n"),
					*Command, *FDateTime::UtcNow().ToIso8601());
				Cells.SetNum(TapPlan.Num());
				return IFileManager::Get().MakeDirectory(*BatchDirectory, true) && SaveBatch(TEXT("Preparing"))
					&& SprintTapReport::BeginBatch(BatchDirectory, TapPlan);
			}
			BatchDirectory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tasks"),
				FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"))
				+ (Options.bVideo ? TEXT("-SprintVideo-") : TEXT("-SprintMatrix-")) + Options.Variant + TEXT("-") + BatchId.Left(8)));
			for (int32 Jitter : JitterSettings)
			{
				for (int32 Loss : LossSettings)
				{
					if (Options.Scenario == TEXT("TapSweep"))
					{
						for (int32 TapMs : {50, 100, 200, 0}) { Cells.Add({Jitter, Loss, TapMs}); }
					}
					else { Cells.Add({Jitter, Loss}); }
				}
			}
			BatchReadme = FString::Printf(TEXT("# Sprint state transition matrix\n\nCommand: %s\nCreated (UTC): %s\n\n")
				TEXT("Purpose: compare sprint transitions across nine network conditions. TapSweep runs four fresh attempts per network condition.\n")
				TEXT("batch.csv indexes planned and attempted conditions. Each condition folder contains a manifest, raw role CSVs, and a summary.\n")
				TEXT("Keep the manifests and raw CSVs with the comparison report.\n"),
				*Command, *FDateTime::UtcNow().ToIso8601());
			if (Options.bVideo)
			{
				BatchReadme += TEXT("Video runs use the Lv_Jang Player Start and a 10-second walk, sprint, walk and stop sequence.\n")
					TEXT("Use OwnerCorrections in each summary.csv and OwnerCorrection rows in owner/events.csv to verify the video HUD.\n");
			}
			if (Options.bProfile)
			{
				BatchReadme += TEXT("profile.utrace opens in Unreal Insights. profile_status.csv indexes extraction status.\n")
					TEXT("Cell profile.csv contains phase and total costs, rpc_bits.csv lists RPC ranges, and frames.csv records owner frames.\n")
					TEXT("Role timing.csv files contain movement timing. owner/packed.csv and server/packed.csv contain move and response serialization.")
					TEXT(" The RPC CSV links matched records by direction and PackedSerial. Retain the trace and complete batch with reports.\n");
			}
			return IFileManager::Get().MakeDirectory(*BatchDirectory, true) && SaveBatch(TEXT("Preparing"));
		}

		bool SaveBatch(const FString& Status) const
		{
			if (Options.bTapCompare)
			{
				return FFileHelper::SaveStringToFile(BatchReadme + TEXT("\nOutcome: ") + Status + TEXT("\n"),
					*FPaths::Combine(BatchDirectory, TEXT("README.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			}
			FString Csv = TEXT("Cell,JitterMs,LossPerDirection,Outcome,Detail,TrialFolder\n");
			for (int32 Index = 0; Index < Cells.Num(); ++Index)
			{
				const FMatrixCell& Cell = Cells[Index];
				Csv += FString::Printf(TEXT("%d,%d,%d,%s,%s,%s\n"), Index + 1, Cell.Jitter, Cell.Loss,
					*Cell.Outcome, *FSharpRecordingFiles::Csv(Cell.Detail),
					*FSharpRecordingFiles::Csv(Cell.Outcome == TEXT("Pending") ? FString() : Cell.Name()));
			}
			return FFileHelper::SaveStringToFile(BatchReadme + TEXT("\nOutcome: ") + Status + TEXT("\n"),
				*FPaths::Combine(BatchDirectory, TEXT("README.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
				&& FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(BatchDirectory, TEXT("batch.csv")),
					FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}

		bool StartCell(FString& Error)
		{
			bProfileSaved = false;
			NextEdge = 0;
			PlannedEdges.Reset();
			TrialId = FGuid::NewGuid();
			if (Options.bVideo)
			{
				VideoInputStart.Reset();
				VideoCount = 0;
				VideoProgress = TEXT("Preparing");
			}
			if (Options.bProfile) { Profile.ResetCell(TrialId); }
			Manifest.Reset();
			Owner.bOpened = Observer.bOpened = Server.bOpened = false;
			if (!Cells.IsEmpty())
			{
				FMatrixCell& Cell = Cells[CellIndex];
				Cell.Outcome = TEXT("Running");
				if (Options.bTapCompare)
				{
					const auto& Plan = TapPlan[CellIndex];
					Options.Block = Plan.Block;
					Options.Network = Plan.Profile;
					Options.Variant = Plan.Variant;
					Cell.AttemptId = TrialId.ToString(EGuidFormats::Digits);
					PlannedEdges = SprintTrialInput::TapEdges(100);
					TapTimeline = TEXT("Owner input: press pending | release pending");
					TapCard.Reset();
					TapPress.Reset();
					TapRelease.Reset();
					VideoHeader = FString::Printf(TEXT("%s | B%d | %d/%d | %s"), *BatchId.Left(8), Options.Block,
						CellIndex + 1, Cells.Num(), *Options.Variant);
					const auto Link = SprintTapCompare::Network(Plan.Profile);
					Options.Emulation = FIntVector(Link.PktLagMin, Link.PktLagMax, Link.PktLoss);
					VideoConditions = FString::Printf(TEXT("%s | up %d-%d ms J%d loss %d%% | down %d ms loss %d%%"),
						*Plan.Profile, Link.PktLagMin, Link.PktLagMax, Link.PktJitter, Link.PktLoss, Link.PktIncomingLagMin, Link.PktIncomingLoss);
				}
				else
				{
					Options.Network = Cell.Name();
					Options.Emulation = FIntVector(BaseLagMs, BaseLagMs + Cell.Jitter, Cell.Loss);
					if (Cell.TapMs != INDEX_NONE) { PlannedEdges = SprintTrialInput::TapEdges(Cell.TapMs); }
				}
				SaveBatch(TEXT("Running"));
				if (Options.bVideo && !Options.bTapCompare)
				{
					VideoHeader = FString::Printf(TEXT("%s | %d/%d"), *Options.Variant, CellIndex + 1, Cells.Num());
					VideoConditions = FString::Printf(TEXT("Jitter %d ms | Loss %d%%"), Cell.Jitter, Cell.Loss);
				}
				else if (!Options.bTapCompare)
				{
					Announce(FString::Printf(TEXT("%s %d/%d | %s"), *Options.Variant, CellIndex + 1, Cells.Num(), *Options.Network));
				}
			}
			Stage = ETrialStage::Replicating;
			Deadline = FPlatformTime::Seconds() + 15.;
			if (!PrepareOutput())
			{
				Error = FString::Printf(TEXT("Could not prepare trial output in %s."), *Directory);
				return false;
			}
			if (!OpenRoles())
			{
				Error = FString::Printf(TEXT("Could not open role recordings (server=%d owner=%d observer=%d) in %s."),
					Server.bOpened, Owner.bOpened, Observer.bOpened, *Directory);
				return false;
			}
			return Spawn(Error);
		}

		bool PrepareOutput()
		{
			const FString RunId = TrialId.ToString(EGuidFormats::Digits);
			const FString Map = UWorld::RemovePIEPrefix(Server.World->GetOutermost()->GetName());
			Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tasks"),
				FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT("-SprintPIE-") + Options.Variant + TEXT("-") + RunId.Left(8)));
			if (Options.bTapCompare)
			{
				Directory = FPaths::Combine(BatchDirectory, FString::Printf(TEXT("B%d"), Options.Block), Options.Network, Options.Variant, RunId);
			}
			else if (!Cells.IsEmpty()) { Directory = FPaths::Combine(BatchDirectory, Options.Network); }
			Readme = FString::Printf(TEXT("# Sprint PIE trial\n\nCommand: %s\nCreated (UTC): %s\n")
				TEXT("Purpose: compare same-move position errors in the open PIE level.\n\n")
				TEXT("- manifest.json describes the experiment, level, and starting pose.\n")
				TEXT("- server/, owner/ and observer/ contain movement events and connection counters.\n")
				TEXT("- summary.csv contains the measured result or failure.\n")
				TEXT("\nKeep the manifest and raw CSVs with the report.\n"),
				*Command, *FDateTime::UtcNow().ToIso8601());
			if (!IFileManager::Get().MakeDirectory(*Directory, true) || !SaveReadme(TEXT("Preparing"))) { return false; }
			if (Options.bTapCompare && !SprintTapReport::Attempt(BatchDirectory, TapPlan[CellIndex], RunId, Directory, TEXT("Running"), FString()))
			{
				bTapOutputFailed = true;
				return false;
			}
			Manifest = MakeShared<FJsonObject>();
			Manifest->SetStringField(TEXT("RunId"), RunId);
			Manifest->SetStringField(TEXT("Command"), Command);
			const auto* ObserverCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("rb.SprintTrials"));
			const int32 RequestedObserverMode = ObserverCVar ? ObserverCVar->GetInt() : 0;
			const int32 ObserverMode = ObserverSmoothingResearchScope::IsA(Owner.World.Get()) && (RequestedObserverMode == 1 || RequestedObserverMode == 2) ? RequestedObserverMode : 0;
			Manifest->SetNumberField(TEXT("ObserverResearchMode"), ObserverMode);
			if (Options.bTapCompare)
			{
				Manifest->SetStringField(TEXT("Environment"), TEXT("PIE-Dedicated"));
				Manifest->SetStringField(TEXT("TrialId"), RunId);
				Manifest->SetStringField(TEXT("BatchId"), BatchId);
				Manifest->SetStringField(TEXT("Profile"), Options.Network);
				Manifest->SetNumberField(TEXT("ExecutionOrder"), TapPlan[CellIndex].Order);
				Manifest->SetNumberField(TEXT("TapMs"), 100);
				Manifest->SetNumberField(TEXT("TargetFps"), 60);
				Manifest->SetNumberField(TEXT("LargeCorrectionCm"), SprintTapCompare::LargeCm);
				Manifest->SetBoolField(TEXT("PacketCapture"), false);
				Manifest->SetNumberField(TEXT("AppliedMaxFps"), GEngine->GetMaxFPS());
				const auto* NetSettings = GetDefault<AGameNetworkManager>();
				Manifest->SetNumberField(TEXT("MaxPositionErrorSquared"), NetSettings->MAXPOSITIONERRORSQUARED);
				Manifest->SetNumberField(TEXT("ClientErrorUpdateRateLimit"), NetSettings->ClientErrorUpdateRateLimit);
			}
			else if (!Cells.IsEmpty())
			{
				Manifest->SetStringField(TEXT("MatrixId"), BatchId);
				Manifest->SetNumberField(TEXT("Cell"), CellIndex + 1);
				Manifest->SetNumberField(TEXT("PktJitterMs"), Cells[CellIndex].Jitter);
				Manifest->SetNumberField(TEXT("IncomingFixedLagMs"), BaseLagMs);
				Manifest->SetNumberField(TEXT("TapMs"), Cells[CellIndex].TapMs);
			}
			Manifest->SetStringField(TEXT("StartedUtc"), FDateTime::UtcNow().ToIso8601());
			const FString EngineVersion = FEngineVersion::Current().ToString();
			const FString TrialBuild = ANSI_TO_TCHAR(__DATE__ " " __TIME__);
			Manifest->SetStringField(TEXT("EngineVersion"), EngineVersion);
			Manifest->SetStringField(TEXT("TrialBuild"), TrialBuild);
			Manifest->SetStringField(TEXT("Map"), Map);
			Manifest->SetStringField(TEXT("StartFootLocation"), StartFoot.ToString());
			if (Options.bVideo && !Options.bTapCompare)
			{
				Manifest->SetStringField(TEXT("PlayerStart"), VideoStartName);
				Manifest->SetNumberField(TEXT("VideoDurationSeconds"), SprintTrialVideo::Duration);
			}
			Manifest->SetNumberField(TEXT("HeadingDegrees"), Heading.Yaw);
			Manifest->SetStringField(TEXT("Variant"), Options.Variant);
			Manifest->SetStringField(TEXT("Network"), Options.Network);
			Manifest->SetStringField(TEXT("Scenario"), Options.Scenario);
			Manifest->SetStringField(TEXT("Instrumentation"), TEXT("ServerCheck"));
			Manifest->SetNumberField(TEXT("Block"), Options.Block);
			Manifest->SetNumberField(TEXT("OwnerLagMinMs"), Options.Emulation.X);
			Manifest->SetNumberField(TEXT("OwnerLagMaxMs"), Options.Emulation.Y);
			if (!Options.bTapCompare) { Manifest->SetNumberField(TEXT("OwnerLossPercentPerDirection"), Options.Emulation.Z); }
			FString Condition = FString::Printf(TEXT("%s|%s|%s|%g|%g|%s|%s|%d,%d,%d|%.3f,%.3f,%.3f|%.3f"), *Map,
				*Options.Scenario, *Options.Network, USprintTrialPolicy::WalkSpeed, USprintTrialPolicy::RunSpeed,
				*EngineVersion, *TrialBuild, Options.Emulation.X, Options.Emulation.Y, Options.Emulation.Z,
				StartFoot.X, StartFoot.Y, StartFoot.Z, Heading.Yaw);
			if (ObserverMode != 0) { Condition += FString::Printf(TEXT("|ObserverResearch=%d"), ObserverMode); }
			Manifest->SetStringField(TEXT("ConditionHash"), FString::Printf(TEXT("%08x"), FCrc::StrCrc32(*Condition)));
			if (Options.bProfile)
			{
				const FString WalkingCondition = Condition.Replace(*FString::Printf(TEXT("|%s|"), *Options.Scenario), TEXT("|InitialWalk|"));
				Manifest->SetStringField(TEXT("ProfileWalkCondition"), FString::Printf(TEXT("%08x"), FCrc::StrCrc32(*WalkingCondition)));
				Profile.DescribeEnvironment(*Owner.World, *Manifest);
			}
			return SaveManifest(TEXT("Preparing"));
		}

		bool OpenRoles()
		{
			const bool bRecordMoves = Options.bProfile || Options.bTapCompare;
			Server.bOpened = Server.Capture->Open(Directory, TEXT("server"), TrialId, bRecordMoves);
			Owner.bOpened = Owner.Capture->Open(Directory, TEXT("owner"), TrialId, bRecordMoves);
			Observer.bOpened = Observer.Capture->Open(Directory, TEXT("observer"), TrialId, bRecordMoves);
			return Server.bOpened && Owner.bOpened && Observer.bOpened;
		}

		bool Spawn(FString& Error)
		{
			UClass* Class = Options.Variant == TEXT("SeparateRpc") ? ASprintRpcCharacter::StaticClass() : ASprintMoveDataCharacter::StaticClass();
			if (Options.Variant == TEXT("CmcWalk")) { Class = ASprintCmcWalkCharacter::StaticClass(); }
			if (Options.Variant == TEXT("MoveDataBit")) { Class = ASprintMoveDataBitCharacter::StaticClass(); }
			FVector Location = StartFoot;
			const auto* Capsule = Class->GetDefaultObject<ASprintTrialCharacter>()->GetCapsuleComponent();
			Location.Z += Capsule->GetScaledCapsuleHalfHeight();
			// Keep the trial capsule clear of the traced floor while its first walking tick settles it.
			if (Options.bVideo && !Options.bTapCompare) { Location.Z += UCharacterMovementComponent::MIN_FLOOR_DIST; }
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
			auto* Subject = Server.World->SpawnActor<ASprintTrialCharacter>(Class, Location, Heading, Parameters);
			if (!Subject)
			{
				TArray<FOverlapResult> Overlaps;
				FCollisionQueryParams Query(SCENE_QUERY_STAT(SprintTrialSpawn));
				FCollisionResponseParams Response;
				Capsule->InitSweepCollisionParams(Query, Response);
				Server.World->OverlapMultiByChannel(Overlaps, Location, Heading.Quaternion(), Capsule->GetCollisionObjectType(),
					Capsule->GetCollisionShape(), Query, Response);
				TArray<FString> Blockers;
				for (const FOverlapResult& Overlap : Overlaps)
				{
					if (Overlap.bBlockingHit) { Blockers.AddUnique(GetPathNameSafe(Overlap.GetComponent())); }
				}
				Error = FString::Printf(TEXT("Server could not spawn %s at capsule center %s (foot %s). Blocking overlaps: %s."),
					*Class->GetName(), *Location.ToString(), *StartFoot.ToString(),
					Blockers.IsEmpty() ? TEXT("none found") : *FString::Join(Blockers, TEXT(", ")));
				return false;
			}
			Server.Subject = Subject;
			Subject->TrialId = TrialId;
			if (!Subject->InitializePresentation(*Server.Original.Get()))
			{
				Error = FString::Printf(TEXT("Server spawned %s but could not copy mesh and animation from %s."),
					*Subject->GetName(), *Server.Original->GetName());
				return false;
			}
			Forward = Heading.Vector();
			Right = FRotationMatrix(Heading).GetScaledAxis(EAxis::Y);
			return true;
		}

		void SetNetwork(const FPacketSimulationSettings& OwnerSettings)
		{
			Owner.Driver->SetPacketSimulationSettings(OwnerSettings);
			Server.Driver->SetPacketSimulationSettings(FPacketSimulationSettings());
			Observer.Driver->SetPacketSimulationSettings(FPacketSimulationSettings());
			bNetworkChanged = true;
		}

		ASprintTrialCharacter* FindReplica(const FParticipant& Role) const
		{
			for (TActorIterator<ASprintTrialCharacter> It(Role.World.Get()); It; ++It)
			{
				if (It->TrialId == TrialId) { return *It; }
			}
			return nullptr;
		}

		bool ApplyTrialNetwork()
		{
			if (Options.bTapCompare)
			{
				const auto OwnerLink = SprintTapCompare::Network(Options.Network);
				bool bMatches = true;
				for (const auto* Role : {&Owner, &Server, &Observer})
				{
					auto Actual = MakeShared<FJsonObject>();
					bMatches &= SprintTapCompare::ApplyNetwork(*Role->Driver, Role == &Owner ? OwnerLink : FPacketSimulationSettings(), *Actual);
					const TCHAR* Key = Role == &Owner ? TEXT("OwnerLink") : Role == &Server ? TEXT("ServerLink") : TEXT("ObserverLink");
					Manifest->SetObjectField(Key, Actual);
				}
				bNetworkChanged = true;
				return bMatches;
			}
			FPacketSimulationSettings Impaired;
			Impaired.PktLagMin = Impaired.PktIncomingLagMin = Options.Emulation.X;
			Impaired.PktLagMax = Impaired.PktIncomingLagMax = Options.Emulation.Y;
			Impaired.PktLoss = Impaired.PktIncomingLoss = Options.Emulation.Z;
			if (!Cells.IsEmpty())
			{
				Impaired = SprintTrialInput::OwnerEmulation(Cells[CellIndex].Jitter, Cells[CellIndex].Loss);
			}
			SetNetwork(Impaired);
			if (Options.bVideo)
			{
				const auto& Applied = Owner.Driver->PacketSimulationSettings;
				Manifest->SetNumberField(TEXT("OwnerLagMinMs"), Applied.PktLagMin);
				Manifest->SetNumberField(TEXT("OwnerLagMaxMs"), Applied.PktLagMax);
				Manifest->SetNumberField(TEXT("PktJitterMs"), Applied.PktJitter);
				Manifest->SetNumberField(TEXT("IncomingFixedLagMs"), Applied.PktIncomingLagMin);
				Manifest->SetNumberField(TEXT("OwnerIncomingLagMaxMs"), Applied.PktIncomingLagMax);
				Manifest->SetNumberField(TEXT("OwnerLossPercentPerDirection"), Applied.PktLoss);
				Manifest->SetNumberField(TEXT("OwnerIncomingLossPercent"), Applied.PktIncomingLoss);
			}
			return true;
		}

		void OnPIEEnded(bool bSimulating)
		{
			if (Stage != ETrialStage::Idle) { Stop(TEXT("PIE ended before the trial completed."), true); }
		}

		bool Tick(float DeltaSeconds)
		{
			if (!Owner.World.IsValid() || !Observer.World.IsValid() || !Server.World.IsValid() || !OwnerController.IsValid()
				|| !ObserverController.IsValid() || !ServerController.IsValid() || !Server.Original.IsValid()
				|| !Owner.Capture.IsValid() || !Server.Capture.IsValid() || !Observer.Capture.IsValid()
				|| !Owner.Driver.IsValid() || !Observer.Driver.IsValid() || !Server.Driver.IsValid())
			{
				Stop(TEXT("A PIE participant disconnected."));
				return false;
			}
			const double Now = FPlatformTime::Seconds();
			if (Stage == ETrialStage::NextCell)
			{
				if (Now < Deadline) { return true; }
				FString Error;
				if (!StartCell(Error))
				{
					if (Options.bTapCompare) { Stop(Error); return false; }
					return EndTick(false, Error);
				}
				return true;
			}
			if (Stage == ETrialStage::CellFailed) { return EndTick(false, PendingFailure); }
			if (!Server.Subject.IsValid()) { return EndTick(false, TEXT("The server trial character disappeared.")); }
			if (Stage == ETrialStage::Replicating)
			{
				Owner.Subject = FindReplica(Owner);
				Observer.Subject = FindReplica(Observer);
				if (Owner.Subject.IsValid() && Owner.Subject->HasTrialPresentation()
					&& Observer.Subject.IsValid() && Observer.Subject->HasTrialPresentation())
				{
					// Resolve the trial pawn on both clients before sending the possession RPC.
					if (!Cells.IsEmpty()) { Owner.Subject->TrialCamera = Camera; }
					ServerController->Possess(Server.Subject.Get());
					if (ServerController->GetPawn() != Server.Subject.Get()) { return EndTick(false, TEXT("Could not possess the trial character.")); }
					bTookPossession = true;
					Stage = ETrialStage::Connecting;
					Deadline = Now + 15.;
				}
				else if (Now >= Deadline) { return EndTick(false, TEXT("Trial pawn or its mesh and animation settings did not replicate to both clients.")); }
				return true;
			}
			if (Stage == ETrialStage::Connecting)
			{
				const auto* Local = Owner.Subject.Get();
				const auto* Remote = Observer.Subject.Get();
				const bool bLocalReady = Local && Local->GetLocalRole() == ROLE_AutonomousProxy
					&& OwnerController->AcknowledgedPawn == Local;
				const float LocalTime = bLocalReady
					? Local->GetCharacterMovement()->GetPredictionData_Client_Character()->CurrentTimeStamp : 0.f;
				const float ServerTime = Server.Subject->GetCharacterMovement()->GetPredictionData_Server_Character()->CurrentClientTimeStamp;
				if (bLocalReady && Remote && Remote->GetLocalRole() == ROLE_SimulatedProxy
					&& ServerController->AcknowledgedPawn == Server.Subject.Get()
					&& Local->GetCharacterMovement()->IsMovingOnGround() && Server.Subject->GetCharacterMovement()->IsMovingOnGround()
					&& (!Options.bTapCompare || (Local->GetVelocity().IsNearlyZero(1.f) && Server.Subject->GetVelocity().IsNearlyZero(1.f)))
					&& LocalTime > 0.f && ServerTime > 0.f)
				{
					OwnerController->SetViewTarget(Owner.Subject.Get());
					if (Cells.IsEmpty()) { ObserverController->SetViewTarget(Observer.Subject.Get()); }
					if (Options.bVideo)
					{
						FString Error;
						if (Options.bTapCompare && !SprintTapCompare::IsCourseClear(*Server.Subject, Forward, Error)) { Stop(Error); return false; }
						if (!VideoCamera.IsValid())
						{
							VideoCamera = SprintTrialVideo::PlaceCamera(*ObserverController.Get(), *Remote, Forward, Error, Options.bTapCompare);
							if (!VideoCamera.IsValid()) { Stop(Error); return false; }
						}
						ObserverController->SetViewTarget(VideoCamera.Get());
						Manifest->SetStringField(TEXT("ObserverCameraLocation"), VideoCamera->GetActorLocation().ToString());
						Manifest->SetStringField(TEXT("ObserverCameraRotation"), VideoCamera->GetActorRotation().ToString());
					}
					if (!ApplyTrialNetwork()) { return EndTick(false, TEXT("Link settings readback differs from the plan.")); }
					Stage = ETrialStage::Warmup;
					Deadline = Now + (Options.bTapCompare ? SprintTapCompare::WarmupSeconds : 1.);
				}
				else if (Now >= Deadline)
				{
					return EndTick(false, FString::Printf(TEXT("Trial movement not ready (roles S/O/R %d/%d/%d, ack S/O %d/%d, modes S/O %d/%d, timestamps S/O %.3f/%.3f)."),
						static_cast<int32>(Server.Subject->GetLocalRole()), Local ? static_cast<int32>(Local->GetLocalRole()) : -1,
						Remote ? static_cast<int32>(Remote->GetLocalRole()) : -1,
						ServerController->AcknowledgedPawn == Server.Subject.Get(), Local && OwnerController->AcknowledgedPawn == Local,
						static_cast<int32>(Server.Subject->GetCharacterMovement()->MovementMode),
						Local ? static_cast<int32>(Local->GetCharacterMovement()->MovementMode) : -1, ServerTime, LocalTime));
				}
			}
			else if (Stage == ETrialStage::Warmup && Now >= Deadline)
			{
				for (const FParticipant* Role : {&Server, &Owner, &Observer})
				{
					if (!Role->Subject.IsValid() || !Role->Capture.IsValid())
					{
						return EndTick(false, TEXT("A PIE replica disappeared before capture."));
					}
					if (!Options.bVideo) { Role->Capture->Start(); }
				}
				OwnerNetStart = NetworkTotals(ServerController.Get());
				ObserverNetStart = NetworkTotals(OtherServerController.Get());
				NetworkStart = Now;
				Elapsed = 0.f;
				LastMoveTime = -1.f;
				Epoch = 0;
				PreviousPhase = INDEX_NONE;
				if (Options.bProfile) { Profile.BindEndpoints(*Owner.Driver, *Owner.Subject, *Server.Driver, *Server.Subject); }
				Stage = ETrialStage::Running;
			}
			else if (Stage == ETrialStage::Drain && Now >= Deadline)
			{
				if (Options.bTapCompare) { return EndTick(true, FString()); }
				if (!PlannedEdges.IsEmpty())
				{
					if (!bProfileSaved)
					{
						if (!Profile.SaveCell(Directory, Now, *Manifest)) { return EndTick(false, TEXT("Could not save profile boundaries.")); }
						bProfileSaved = true;
					if (!SaveNetworkSnapshot()) { return EndTick(false, TEXT("Could not save fixed-window connection counters.")); }
					}
					if (!Owner.Subject.IsValid()) { return EndTick(false, TEXT("Owner pawn disappeared during diagnostic drain.")); }
					const auto* Policy = Server.Subject->GetSprintPolicy();
					const bool bReleaseSeen = Policy->Variant != ESprintTrialVariant::SeparateRpc
						|| Policy->GetTransition() == Owner.Subject->GetSprintPolicy()->GetTransition();
					const bool bWalking = !CastChecked<USprintObservedMovement>(Server.Subject->GetCharacterMovement())->IsLastAppliedSprint();
					if ((!bReleaseSeen || !bWalking) && Now < LastReleaseAt + 10.) { return true; }
					Manifest->SetBoolField(TEXT("ReleaseObservedAfterDrain"), bReleaseSeen && bWalking);
				}
				return EndTick(true, FString());
			}
			return true;
		}

		void OnWorldTick(UWorld* World, ELevelTick TickType, float DeltaTime)
		{
			if (Stage != ETrialStage::Running && Stage != ETrialStage::Drain) { return; }
			if (World == Observer.World && Observer.Subject.IsValid() && Observer.Capture.IsValid())
			{
				Observer.Capture->Record(*Observer.Subject, TEXT("RemoteSample"));
			}
			if (World != Owner.World) { return; }
			const double RealNow = Options.bProfile ? FPlatformTime::Seconds() : 0.;
			if (Stage == ETrialStage::Drain)
			{
				if (Options.bTapCompare && VideoInputStart.IsSet())
				{
					VideoProgress = FString::Printf(TEXT("Tail | %.1f / %.0f s"), FPlatformTime::Seconds() - VideoInputStart.GetValue(),
						SprintTapCompare::TotalSeconds);
				}
				if (Options.bProfile && !bProfileSaved) { Profile.RecordFrame(4, RealNow, DeltaTime); }
				return;
			}
			auto* Subject = Owner.Subject.Get();
			if (!Subject || !Owner.Capture.IsValid() || !OwnerController.IsValid() || OwnerController->GetPawn() != Subject)
			{
				FailCell(TEXT("Owner lost possession of the trial character."));
				return;
			}
			if (Options.bVideo)
			{
				const double Now = FPlatformTime::Seconds();
				if (!VideoInputStart.IsSet())
				{
					if (!Server.Capture.IsValid() || !Observer.Capture.IsValid())
					{
						FailCell(TEXT("A video capture participant disappeared."));
						return;
					}
					VideoInputStart = Now;
					for (const FParticipant* Role : {&Server, &Owner, &Observer})
					{
						if (Options.bTapCompare)
						{
							Role->Capture->EnableTapFrames(*Role->Subject);
							Role->Capture->EnablePreventionDiagnostics();
						}
						Role->Capture->Start();
					}
					CastChecked<USprintObservedMovement>(Subject->GetCharacterMovement())->BeginVideoMeasurement(
						Now, Now + (Options.bTapCompare ? SprintTapCompare::MainSeconds : SprintTrialVideo::Duration), Options.bTapCompare);
					Manifest->SetNumberField(TEXT("OwnerInputStartPlatformSeconds"), Now);
					if (Options.bTapCompare)
					{
						Manifest->SetNumberField(TEXT("PrimaryWindowStart"), Now);
						Manifest->SetNumberField(TEXT("PrimaryWindowEnd"), Now + SprintTapCompare::MainSeconds);
						Manifest->SetNumberField(TEXT("TailWindowEnd"), Now + SprintTapCompare::TotalSeconds);
					}
				}
				Elapsed = Now - VideoInputStart.GetValue();
			}
			const int32 Phase = Options.bVideo && !Options.bTapCompare ? SprintTrialVideo::PhaseAt(Elapsed) : FMath::Min(4, FMath::FloorToInt(Elapsed / 2.f));
			if (Options.bProfile)
			{
				if (PreviousPhase != Phase) { Profile.MarkPhase(Phase, RealNow); }
				Profile.RecordFrame(Phase, RealNow, DeltaTime);
			}
			const float MoveTime = Subject->GetCharacterMovement()->GetPredictionData_Client_Character()->CurrentTimeStamp;
			if (MoveTime < LastMoveTime) { ++Epoch; }
			LastMoveTime = MoveTime;
			if (Elapsed >= (Options.bTapCompare ? SprintTapCompare::MainSeconds : Options.bVideo ? SprintTrialVideo::Duration : 8.f))
			{
				if (Options.bVideo) { VideoProgress = TEXT("Saving condition"); }
				Subject->TrialPhase = INDEX_NONE;
				if (auto* Policy = Subject->GetSprintPolicy()) { Policy->Request(false); }
				Stage = ETrialStage::Drain;
				Deadline = Options.bTapCompare ? VideoInputStart.GetValue() + SprintTapCompare::TotalSeconds : FPlatformTime::Seconds() + 1.;
				return;
			}
			if (DeltaTime > .125f)
			{
				FailCell(TEXT("Owner frame exceeded 125 ms."));
				return;
			}
			if (!Subject->GetCharacterMovement()->IsMovingOnGround())
			{
				FailCell(TEXT("The trial character left the floor."));
				return;
			}
			Subject->TrialPhase = Phase;
			auto* Policy = Subject->GetSprintPolicy();
			const float TransitionTime = Elapsed - 2.f;
			bool bRun = Policy && Phase == 1;
			if (bRun && Options.Scenario == TEXT("Toggle")) { bRun = FMath::FloorToInt(TransitionTime / .25f) % 2 == 0; }
			if (bRun && Options.Scenario == TEXT("Tap"))
			{
				if (PreviousPhase != Phase) { TapStart = Elapsed; }
				bRun = Elapsed - TapStart < .1f;
			}
			if (!PlannedEdges.IsEmpty())
			{
				while (PlannedEdges.IsValidIndex(NextEdge) && Elapsed >= PlannedEdges[NextEdge].Seconds)
				{
					const auto& Edge = PlannedEdges[NextEdge++];
					Owner.Capture->Record(*Subject, TEXT("PlannedInput"), MoveTime, Epoch, FVector::ZeroVector,
						NextEdge, Phase, Edge.Seconds, Edge.bPressed);
				}
				bRun = NextEdge && PlannedEdges[NextEdge - 1].bPressed;
			}
			const bool bTransition = Policy && bRun != Policy->IsRequested();
			if (bTransition && !bRun) { LastReleaseAt = RealNow; }
			if (Policy) { Policy->Request(bRun); }
			if (PreviousPhase != Phase || bTransition)
			{
				Owner.Capture->Record(*Subject, TEXT("Input"), MoveTime, Epoch, FVector::ZeroVector, bRun ? 1. : 0., Phase);
			}
			if (Options.bTapCompare && bTransition)
			{
				(bRun ? TapPress : TapRelease) = Elapsed;
				TapTimeline = FString::Printf(TEXT("Owner input | press %s | release %s"),
					TapPress.IsSet() ? *FString::Printf(TEXT("%.3f s"), TapPress.GetValue()) : TEXT("--"),
					TapRelease.IsSet() ? *FString::Printf(TEXT("%.3f s"), TapRelease.GetValue()) : TEXT("--"));
			}
			if (Phase != 3)
			{
				Subject->AddMovementInput(Options.Scenario == TEXT("Turn90") && Elapsed >= 3.f ? Right : Forward);
			}
			if (Options.bTapCompare)
			{
				const TCHAR* Step = Phase == 3 ? TEXT("Stop") : bRun ? TEXT("Sprint") : TEXT("Walk");
				VideoProgress = FString::Printf(TEXT("%s | %.2f / %.0f s"), Step, Elapsed, SprintTapCompare::MainSeconds);
			}
			else if (Options.bVideo)
			{
				VideoProgress = FString::Printf(TEXT("Input: %s | %.1f / %.0f s"), SprintTrialVideo::PhaseName(Phase),
					Elapsed, SprintTrialVideo::Duration);
			}
			else
			{
				const TCHAR* Step = Phase == 3 ? TEXT("Stop") : bRun ? TEXT("Sprint") : TEXT("Walk");
				GEngine->AddOnScreenDebugMessage(0x53505254, .5f, FColor::Cyan,
					FString::Printf(TEXT("Sprint %s | %s | %s | %.1f / 8 s | owner %.0f cm/s"), *Options.Variant, *Options.Network, Step,
						Elapsed, Subject->GetVelocity().Size2D()));
				Elapsed += DeltaTime;
			}
			PreviousPhase = Phase;
		}

		void FailCell(const FString& Message)
		{
			PendingFailure = Message;
			Stage = ETrialStage::CellFailed;
		}

		bool EndTick(bool bSuccess, const FString& Message)
		{
			FinishCell(bSuccess, Message);
			if (bTapOutputFailed)
			{
				CloseBatch(TEXT("TapCompare output could not be written."));
				return false;
			}
			if (!Cells.IsEmpty() && CellIndex + 1 < Cells.Num())
			{
				SetNetwork(FPacketSimulationSettings());
				ReleaseSubject();
				++CellIndex;
				Stage = ETrialStage::NextCell;
				Deadline = FPlatformTime::Seconds() + (Options.bTapCompare ? 3. : .5);
				return true;
			}
			CloseBatch(Cells.IsEmpty() ? FString() : TEXT("All conditions attempted."));
			return false;
		}

		bool SaveNetworkSnapshot()
		{
			const FIntVector4 OwnerCost = NetworkTotals(ServerController.Get()) - OwnerNetStart;
			const FIntVector4 ObserverCost = NetworkTotals(OtherServerController.Get()) - ObserverNetStart;
			const double Seconds = FPlatformTime::Seconds() - NetworkStart;
			const FString Csv = FString::Printf(TEXT("Connection,Seconds,ReceivedBytes,SentBytes,ReceivedPackets,SentPackets\n")
				TEXT("owner,%.6f,%d,%d,%d,%d\nobserver,%.6f,%d,%d,%d,%d\n"),
				Seconds, OwnerCost.X, OwnerCost.Y, OwnerCost.Z, OwnerCost.W,
				Seconds, ObserverCost.X, ObserverCost.Y, ObserverCost.Z, ObserverCost.W);
			return Server.Capture->Signal(TEXT("network.csv"), Csv);
		}

		FString SaveRaw()
		{
			if (!bProfileSaved && !SaveNetworkSnapshot()) { return TEXT("Could not write connection counters."); }
			const auto* PlayerState = ServerController->PlayerState.Get();
			const float Ping = PlayerState ? PlayerState->GetPingInMilliseconds() : -1.f;
			Server.Capture->Record(*Server.Subject, TEXT("OwnerPingMs"), 0.f, 0, FVector::ZeroVector, Ping);
			bool bFilesComplete = true;
			for (const FParticipant* Role : {&Server, &Owner, &Observer})
			{
				bFilesComplete &= Role->Capture->Finish();
			}
			return bFilesComplete ? FString() : TEXT("Could not finish writing the role recordings.");
		}

		void FinishCell(bool bSuccess, FString Message, bool bCancelled = false)
		{
			bool bTapReportAttempted = false;
			if (Options.bVideo)
			{
				VideoCount = CurrentVideoCount();
				if (Manifest && (!Options.bTapCompare || VideoInputStart.IsSet())) { Manifest->SetNumberField(TEXT("VideoOwnerCorrections"), VideoCount); }
			}
			if (Options.bProfile && Manifest && !bProfileSaved && !Profile.SaveCell(Directory, FPlatformTime::Seconds(), *Manifest) && bSuccess)
			{
				bSuccess = false;
				Message = TEXT("Could not save owner frames.");
			}
			if (bSuccess)
			{
				Message = SaveRaw();
				if (Options.bTapCompare && Message.IsEmpty() && !SaveManifest(TEXT("Analyzing")))
				{
					Message = TEXT("Could not persist the measurement window before generating diagnostics.");
					bTapOutputFailed = true;
				}
				if (Message.IsEmpty())
				{
					bTapReportAttempted = Options.bTapCompare;
					bSuccess = Options.bTapCompare ? SprintTapReport::FinishCell(Directory, *Manifest, Message)
						: SprintTrialReport::WriteSummary(Directory, *Manifest, Message);
				}
				else { bSuccess = false; }
			}
			if (!bSuccess)
			{
				for (const FParticipant* Role : {&Server, &Owner, &Observer})
				{
					if (Role->bOpened && Role->Capture.IsValid()) { Role->Capture->Fail(Message); }
				}
				if (Manifest && !bTapReportAttempted) { SprintTrialReport::WriteFailure(Directory, *Manifest, Message); }
			}
			FString Outcome = bSuccess ? TEXT("Completed") : TEXT("Failed");
			if (bCancelled && Options.bTapCompare) { Outcome = TEXT("Cancelled"); }
			if (Options.bVideo) { VideoProgress = Outcome; }
			if (Manifest)
			{
				Manifest->SetStringField(TEXT("FinishedUtc"), FDateTime::UtcNow().ToIso8601());
				Manifest->SetStringField(TEXT("Result"), Message);
				if (Server.Subject.IsValid())
				{
					Manifest->SetStringField(TEXT("MovementClass"), Server.Subject->GetCharacterMovement()->GetClass()->GetName());
				}
				const bool bSavedManifest = SaveManifest(Outcome);
				const bool bSavedReadme = SaveReadme(Outcome + TEXT(" - ") + Message);
				if (Options.bTapCompare && (!bSavedManifest || !bSavedReadme))
				{
					bTapOutputFailed = true;
					Outcome = TEXT("Failed");
					Message = TEXT("Could not persist the final attempt manifest or README.");
				}
				if (Options.bVideo)
				{
					UE_LOG(LogSprintTrialConsole, Display, TEXT("%s | %s | Results: %s"), *Outcome, *Message, *Directory);
					if (!bSuccess) { Announce(Message); }
				}
				else { Announce(FString::Printf(TEXT("%s | %s\nResults: %s"), *Outcome, *Message, *Directory)); }
			}
			if (Options.bTapCompare)
			{
				TapCard = Message;
				VideoProgress = Outcome;
				if (!SprintTapReport::Attempt(BatchDirectory, TapPlan[CellIndex], Cells[CellIndex].AttemptId,
					Directory, Outcome, Message))
				{
					bTapOutputFailed = true;
					Announce(TEXT("Could not write the TapCompare attempt index or paired comparison."));
				}
			}
			if (!Cells.IsEmpty())
			{
				Cells[CellIndex].Outcome = Outcome;
				Cells[CellIndex].Detail = Message;
				if (!SaveBatch(TEXT("Running")) && Options.bTapCompare) { bTapOutputFailed = true; }
			}
		}

		void Stop(const FString& Reason, bool bCancelled = false)
		{
			if (Stage != ETrialStage::NextCell) { FinishCell(false, Reason, bCancelled); }
			CloseBatch(Reason);
		}

		void CloseBatch(const FString& Status)
		{
			Stage = ETrialStage::Idle;
			if (Ticker.IsValid()) { FTSTicker::RemoveTicker(Ticker); Ticker.Reset(); }
			FWorldDelegates::OnWorldPreActorTick.Remove(PreTick);
			PreTick.Reset();
			FEditorDelegates::PrePIEEnded.Remove(PIEEnded);
			PIEEnded.Reset();
			RestorePIE();
			if (PreviousTapMaxFps.IsSet())
			{
				GEngine->SetMaxFPS(PreviousTapMaxFps.GetValue());
				PreviousTapMaxFps.Reset();
			}
			if (Options.bProfile) { Profile.Stop(); }
			if (!Cells.IsEmpty())
			{
				int32 Completed = 0;
				for (const FMatrixCell& Cell : Cells) { Completed += Cell.Outcome == TEXT("Completed"); }
				const FString Summary = FString::Printf(TEXT("%s %d/%d recorded. Results: %s"), *Status, Completed, Cells.Num(), *BatchDirectory);
				if (Options.bVideo)
				{
					VideoProgress = FString::Printf(TEXT("%s | Batch: %d/%d completed"), *VideoProgress, Completed, Cells.Num());
				}
				if (!SaveBatch(Summary)) { Announce(TEXT("Could not finish writing the matrix index.")); }
				Announce(Summary);
				if (Options.bProfile)
				{
					const FString DirectoryToAnalyze = BatchDirectory;
					const double Timeout = FPlatformTime::Seconds() + 5.;
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([DirectoryToAnalyze, Timeout](float)
					{
						if (UE::Trace::IsTracing() && FPlatformTime::Seconds() < Timeout) { return true; }
						if (UE::Trace::IsTracing()) { Announce(TEXT("Trace shutdown still pending. Use SprintTrial.Run ProfileReport when it closes.")); return false; }
						FString Result;
						FSprintTrialProfile::AnalyzeBatch(DirectoryToAnalyze, Result);
						Announce(Result);
						return false;
					}));
				}
			}
		}

		void ReleaseSubject()
		{
			if (ASprintTrialCharacter* Subject = Server.Subject.Get())
			{
				if (ServerController.IsValid() && ServerController->GetPawn() == Subject)
				{
					ServerController->UnPossess();
				}
				Subject->Destroy();
			}
			Server.Subject.Reset();
			Owner.Subject.Reset();
			Observer.Subject.Reset();
		}

		void RestorePIE()
		{
			for (const FParticipant* Role : {&Server, &Owner, &Observer})
			{
				if (bNetworkChanged && Role->Driver.IsValid()) { Role->Driver->SetPacketSimulationSettings(Role->NetworkBefore); }
				Role->RestoreOriginal();
				Role->ObserverAvatar.RestoreOriginal();
			}
			bNetworkChanged = false;
			if (ServerController.IsValid() && Server.Original.IsValid() && bTookPossession &&
				(!ServerController->GetPawn() || ServerController->GetPawn() == Server.Subject.Get()))
			{
				ServerController->Possess(Server.Original.Get());
				ServerController->SetControlRotation(OriginalServerRotation);
			}
			if (OwnerController.IsValid() && bTookPossession)
			{
				OwnerController->SetViewTarget(Owner.OriginalView.IsValid() ? Owner.OriginalView.Get() : Owner.Original.Get());
				OwnerController->SetControlRotation(OriginalControlRotation);
			}
			if (ObserverController.IsValid() && ObserverController->GetViewTarget() == Observer.Subject.Get() && Observer.OriginalView.IsValid())
			{
				ObserverController->SetViewTarget(Observer.OriginalView.Get());
			}
			if (ACameraActor* FixedCamera = VideoCamera.Get())
			{
				if (ObserverController.IsValid() && ObserverController->GetViewTarget() == FixedCamera)
				{
					ObserverController->SetViewTarget(Observer.OriginalView.IsValid() ? Observer.OriginalView.Get() : ObserverController->GetPawn());
				}
				FixedCamera->Destroy();
			}
			VideoCamera.Reset();
			ReleaseSubject();
		}

		bool SaveReadme(const FString& Outcome) const
		{
			return FFileHelper::SaveStringToFile(Readme + TEXT("\nOutcome: ") + Outcome + TEXT("\n"),
				*FPaths::Combine(Directory, TEXT("README.md")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}

		bool SaveManifest(const FString& Outcome) const
		{
			Manifest->SetStringField(TEXT("Outcome"), Outcome);
			FString Json;
			return FJsonSerializer::Serialize(Manifest.ToSharedRef(), TJsonWriterFactory<>::Create(&Json))
				&& FFileHelper::SaveStringToFile(Json, *FPaths::Combine(Directory, TEXT("manifest.json")),
					FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}

		FOptions Options;
		FSprintTrialProfile Profile;
		TArray<FMatrixCell> Cells;
		TArray<SprintTapCompare::FCell> TapPlan;
		TOptional<float> PreviousTapMaxFps, TapPress, TapRelease;
		bool bTapOutputFailed = false;
		FString TapCard, TapTimeline;
		int32 CellIndex = 0;
		FString BatchId, BatchDirectory, BatchReadme, Command, PendingFailure;
		FMinimalViewInfo Camera;
		FVector StartFoot;
		FRotator Heading;
		bool bTookPossession = false;
		ETrialStage Stage = ETrialStage::Idle;
		FParticipant Server, Owner, Observer;
		TWeakObjectPtr<APlayerController> ServerController, OwnerController, ObserverController, OtherServerController;
		FRotator OriginalControlRotation, OriginalServerRotation;
		FVector Forward, Right;
		FIntVector4 OwnerNetStart, ObserverNetStart;
		TSharedPtr<FJsonObject> Manifest;
		FGuid TrialId;
		FString Directory, Readme;
		FTSTicker::FDelegateHandle Ticker;
		FDelegateHandle PreTick, PIEEnded;
		FDelegateHandle VideoHud, VideoWorldTick, VideoPIEEnded;
		TWeakObjectPtr<ACameraActor> VideoCamera;
		TWeakObjectPtr<APlayerController> VideoOwner, VideoObserver;
		TWeakObjectPtr<UWorld> OverlayOffWorld;
		TOptional<double> VideoInputStart;
		FString VideoHeader, VideoConditions, VideoProgress, VideoStartName;
		int32 VideoCount = 0;
		double Deadline = 0., NetworkStart = 0.;
		float Elapsed = 0.f, LastMoveTime = -1.f, TapStart = 0.f;
		int32 Epoch = 0, PreviousPhase = INDEX_NONE;
		bool bNetworkChanged = false;
		bool bProfileSaved = false;
		TArray<FSprintInputEdge> PlannedEdges;
		int32 NextEdge = 0;
		double LastReleaseAt = 0.;
	};

	FTrialLauncher Launcher;
	FAutoConsoleCommandWithWorldAndArgs TapCompareCommand(TEXT("SprintTrial.TapCompare"), TEXT("SprintTrial.TapCompare [1|6]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(&Launcher, &FTrialLauncher::RunTapCompare));
	FAutoConsoleCommandWithWorldAndArgs VideoCommand(TEXT("SprintTrial.Video"), VideoUsage,
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(&Launcher, &FTrialLauncher::RunVideo));
	FAutoConsoleCommandWithWorldAndArgs VideoOverlayCommand(TEXT("SprintTrial.VideoOverlay"), TEXT("SprintTrial.VideoOverlay on | off"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(&Launcher, &FTrialLauncher::ToggleVideoOverlay));
	FAutoConsoleCommandWithWorldAndArgs RunCommand(TEXT("SprintTrial.Run"), Usage,
		FConsoleCommandWithWorldAndArgsDelegate::CreateRaw(&Launcher, &FTrialLauncher::Run));
	FAutoConsoleCommandWithWorldAndArgs RpcCommand(TEXT("SprintTrial.SeparateRpc"), TEXT("SprintTrial.SeparateRpc [Block] [Profile [Toggle|Hold|Tap|TapSweep]]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			Launcher.Start(Args, World, TEXT("SeparateRpc"));
		}));
	FAutoConsoleCommandWithWorldAndArgs MoveDataCommand(TEXT("SprintTrial.MoveData"), TEXT("SprintTrial.MoveData [Block] [Profile [Toggle|Hold|Tap|TapSweep]]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			Launcher.Start(Args, World, TEXT("MoveData"));
		}));
	FAutoConsoleCommandWithWorldAndArgs MoveDataBitCommand(TEXT("SprintTrial.MoveDataBit"), TEXT("SprintTrial.MoveDataBit [Block] [Profile [Toggle|Hold|Tap|TapSweep]]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			TArray<FString> ProfileArgs = Args;
			if (ProfileArgs.IsEmpty() || (ProfileArgs.Num() == 1 && ProfileArgs[0] != TEXT("Profile")))
			{
				ProfileArgs.Add(TEXT("Profile"));
			}
			Launcher.Start(ProfileArgs, World, TEXT("MoveDataBit"));
		}));
	FAutoConsoleCommandWithWorld CloseCommand(TEXT("SprintTrial.Close"), TEXT("Cancel the active PIE sprint trial."),
		FConsoleCommandWithWorldDelegate::CreateRaw(&Launcher, &FTrialLauncher::Cancel));
}

#endif
