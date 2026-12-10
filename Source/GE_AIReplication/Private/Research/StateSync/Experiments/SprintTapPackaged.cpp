#include "CoreMinimal.h"

#if !WITH_EDITOR && !UE_BUILD_SHIPPING && DO_ENABLE_NET_TEST

#include "SprintTapCompare.h"
#include "Research/StateSync/Telemetry/SprintTapReport.h"
#include "Research/StateSync/Telemetry/SprintTrialCapture.h"
#include "Research/StateSync/Movement/SprintTrialCharacter.h"
#include "Research/StateSync/Movement/SprintTrialInput.h"
#include "SprintTrialStandaloneIO.h"
#include "Research/StateSync/Telemetry/SprintTrialVideo.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/NetConnection.h"
#include "EngineUtils.h"
#include "GameFramework/GameNetworkManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace SprintTapPackaged
{
	using namespace SprintTapCompare;
	using SprintCostStandalone::ReadJson;
	using SprintCostStandalone::WriteAtomic;
	using SprintCostStandalone::WriteJson;

	const TCHAR* const Roles[] = { TEXT("server"), TEXT("owner"), TEXT("observer") };
	bool Exists(const FString& File) { return IFileManager::Get().FileExists(*File); }
	bool ReadText(const FString& File, FString& Out)
	{
		return Exists(File) && FFileHelper::LoadFileToString(Out, *File);
	}
	bool AllRoles(const FString& InDir, const TCHAR* Marker)
	{
		for (const TCHAR* R : Roles)
		{
			if (!Exists(InDir / (FString(R) + Marker))) { return false; }
		}
		return true;
	}
	bool Readme(const FString& Directory, const FString& Text)
	{
		return IFileManager::Get().MakeDirectory(*Directory, true) && WriteAtomic(Directory / TEXT("README.md"), Text);
	}
	void AppendOutcome(const FString& Directory, const FString& Outcome)
	{
		FFileHelper::SaveStringToFile(TEXT("\nOutcome: ") + Outcome + TEXT("\n"), *(Directory / TEXT("README.md")),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	FString Instructions(int32 Blocks)
	{
		return FString::Printf(TEXT("# Packaged 100 ms tap comparison\n\nCreated %s UTC. Command: SprintTrial.TapCompare %d.\n")
			TEXT("Compare the three sprint input policies under four owner link profiles. plan.csv and attempts.csv give the execution order and outcome. ")
			TEXT("comparison.csv compares completed cells. In each attempt, manifest.json records settings, summary.csv aggregates movement and the ")
			TEXT("role directories contain raw movement events. Keep these files together to reproduce the report.\nStatus: preparing.\n"),
			*FDateTime::UtcNow().ToIso8601(), Blocks);
	}
	enum class EStage { Idle, Join, WaitingCell, Preparing, WaitingStart, Measuring, Report, Card, Restored };

	class FSession
	{
	public:
		void Initialize()
		{
			if (!FParse::Value(FCommandLine::Get(), TEXT("SprintTapSession="), Session)
				|| !FParse::Value(FCommandLine::Get(), TEXT("SprintTapRole="), Role)) { return; }
			bOwner = Role == TEXT("owner");
			bServer = Role == TEXT("server");
			TSharedPtr<FJsonObject> Info;
			if ((!bOwner && !bServer && Role != TEXT("observer")) || !ReadJson(Session / TEXT("session.json"), Info)
				|| !Info->TryGetStringField(TEXT("ExecutableSha256"), Hash)) { return; }
			if (auto* Idle = IConsoleManager::Get().FindConsoleVariable(TEXT("t.IdleWhenNotForeground"))) { Idle->Set(0); }
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FSession::Tick), .1f);
			FWorldDelegates::OnWorldPreActorTick.AddRaw(this, &FSession::WorldTick);
		}

		void Begin(const TArray<FString>& Args)
		{
			if (!bOwner || !bOnline) { Message(TEXT("Start TapCompare in the connected owner window opened by SprintTrial.OpenTapClients.")); return; }
			if (Stage != EStage::Idle) { Message(TEXT("A batch is active: ") + Batch); return; }
			if (!LastBatch.IsEmpty() && !AllRoles(FPaths::GetPath(Session) / LastBatch, TEXT(".left")))
			{ Message(TEXT("Waiting for all three roles to finish restoring.")); return; }
			auto* W = GameWorld();
			auto* Local = W ? GetController(*W) : nullptr;
			if (!Local || !Cast<ACharacter>(Local->GetPawn()) || Cast<ASprintTrialCharacter>(Local->GetPawn()))
			{ Message(TEXT("Waiting for the original character to be possessed.")); return; }
			if (Args.Num() > 1 || (Args.Num() == 1 && Args[0] != TEXT("1") && Args[0] != TEXT("6")))
			{ Message(TEXT("Usage: SprintTrial.TapCompare [1|6]")); return; }
			if (!AllRoles(Session, TEXT(".online"))) { Message(TEXT("Waiting for both clients and the listen server.")); return; }
			const int32 Blocks = Args.IsEmpty() ? 6 : FCString::Atoi(*Args[0]);
			const FString Name = FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S")) + TEXT("-TapCompare-")
				+ FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8);
			const FString Root = FPaths::GetPath(Session) / Name;
			auto Request = MakeShared<FJsonObject>();
			Request->SetStringField(TEXT("Batch"), Name);
			Request->SetNumberField(TEXT("Blocks"), Blocks);
			if (!Readme(Root, Instructions(Blocks))) { Message(TEXT("Failed to create the batch directory: ") + Root); return; }
			if (!SprintTapReport::BeginBatch(Root, Plan(Blocks)) || !WriteJson(Session / TEXT("active.json"), Request))
			{
				AppendOutcome(Root, TEXT("Failed to create the execution plan or publish the batch."));
				Message(TEXT("Failed to create the batch: ") + Root); return;
			}
			Join(Name, Blocks);
		}

		void Cancel()
		{
			if (bOwner && Stage != EStage::Idle) { EndBatch(TEXT("Cancelled"), TEXT("Stopped by the owner.")); }
		}

	private:
		void Message(const FString& Text) const
		{
			UE_LOG(LogTemp, Display, TEXT("TapCompare [%s] %s"), *Role, *Text);
			if (!bServer && GEngine) { GEngine->AddOnScreenDebugMessage(8103, 6.f, FColor::Yellow, Text); }
		}
		UWorld* GameWorld() const
		{
			if (!GEngine) { return nullptr; }
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				auto* W = Context.World();
				if (W && W->WorldType == EWorldType::Game && W->GetNetMode() == (bServer ? NM_ListenServer : NM_Client)
					&& W->GetPackage()->GetName() == TEXT("/Game/Research/StateSync/Maps/Lv_Jang")) { return W; }
			}
			return nullptr;
		}
		APlayerController* GetController(UWorld& W) const
		{
			if (!bServer) { return W.GetFirstPlayerController(); }
			for (auto It = W.GetPlayerControllerIterator(); It; ++It)
			{
				auto* PC = It->Get();
				if (PC && PC->ActorHasTag(TEXT("SprintParticipant.owner"))) { return PC; }
			}
			return nullptr;
		}
		void Join(const FString& Name, int32 Blocks)
		{
			Batch = FPaths::GetPath(Session) / Name;
			LastBatch = Name;
			Cells = Plan(Blocks);
			Index = 0; Completed = 0; Stage = EStage::Join; Deadline = FPlatformTime::Seconds() + 40.;
			Message(TEXT("Joining ") + Batch);
		}
		void StartNext()
		{
			Stage = EStage::WaitingCell;
			Deadline = FPlatformTime::Seconds() + 45.;
			if (!bOwner) { return; }
			if (!Cells.IsValidIndex(Index)) { EndBatch(TEXT("Completed"), TEXT("All scheduled cells finished.")); return; }
			Trial = FGuid::NewGuid();
			const FString Id = Trial.ToString(EGuidFormats::Digits);
			const auto& Cell = Cells[Index];
			Dir = DirectoryFor(Id); bReported = false; Manifest.Reset();
			if (!Readme(Dir, Instructions(Cells.Num() / 12))
				|| !SprintTapReport::Attempt(Batch, Cell, Id, Dir, TEXT("Running"), TEXT(""))
				|| !WriteAtomic(CellFile(), Id)) { EndBatch(TEXT("Failed"), TEXT("Could not publish the next attempt.")); }
		}
		FString CellFile() const { return Batch / FString::Printf(TEXT("%03d.cell"), Index + 1); }
		FString DirectoryFor(const FString& Id) const
		{
			const auto& C = Cells[Index];
			return Batch / FString::Printf(TEXT("B%d"), C.Block) / C.Profile / C.Variant / Id;
		}
		void Problem(const FString& Reason)
		{
			WriteAtomic(Batch / (Role + TEXT(".failure")), Reason);
			if (bOwner) { EndBatch(TEXT("Failed"), Reason); }
		}
		void EndBatch(const FString& State, const FString& Reason)
		{
			if (bOwner)
			{
				if (Cells.IsValidIndex(Index) && !Dir.IsEmpty() && !bReported)
				{
					if (Manifest) { Manifest->SetStringField(TEXT("Outcome"), State); WriteJson(Dir / TEXT("manifest.json"), Manifest.ToSharedRef()); }
					SprintTapReport::Attempt(Batch, Cells[Index], Trial.ToString(EGuidFormats::Digits), Dir, State, Reason);
					AppendOutcome(Dir, State + TEXT(" — ") + Reason);
				}
				const FString Result = FString::Printf(TEXT("%s, %d/%d complete. %s"), *State, Completed, Cells.Num(), *Reason);
				AppendOutcome(Batch, Result);
				WriteAtomic(Batch / TEXT("end.txt"), Result);
				Message(Result + TEXT("  ") + Batch);
			}
			RestoreCell(Reason);
			if (Controller.IsValid() && !bServer)
			{
				Controller->SetControlRotation(RotationBefore);
				Controller->SetViewTarget(ViewBefore.IsValid() ? ViewBefore.Get() : Controller->GetPawn());
			}
			if (Original.IsValid() && bSuspended)
			{
				if (bServer)
				{
					Original->bAlwaysRelevant = bRelevantBefore;
					if (Controller.IsValid()) { Controller->Possess(Original.Get()); Controller->SetControlRotation(RotationBefore); }
				}
				Original->SetActorHiddenInGame(bHiddenBefore);
				Original->SetActorEnableCollision(bCollisionBefore);
				Original->GetCharacterMovement()->SetComponentTickEnabled(bTickBefore);
			}
			bSuspended = false;
			WriteAtomic(Batch / (Role + TEXT(".left")), TEXT("Restored"));
			Original.Reset(); Controller.Reset(); ViewBefore.Reset(); Dir.Reset(); Batch.Reset(); Cells.Reset(); Manifest.Reset();
			Stage = EStage::Idle;
		}
		void RestoreCell(const FString& Reason)
		{
			if (Capture.IsValid() && bOpened && !bFlushed) { Capture->Fail(Reason); }
			if (Driver.IsValid() && NetworkBefore.IsSet()) { Driver->SetPacketSimulationSettings(NetworkBefore.GetValue()); }
			if (Camera.IsValid()) { Camera->Destroy(); }
			if (bServer && Subject.IsValid()) { Subject->Destroy(); }
			Capture.Reset(); Subject.Reset(); Camera.Reset(); NetworkBefore.Reset(); Driver.Reset();
			bOpened = false; bFlushed = false; NextEdge = 0; Start = -1.; LastMoveTime = 0.f; Epoch = 0;
			TapPress.Reset(); TapRelease.Reset();
		}
		void Suspend()
		{
			if (!Original.IsValid() || bSuspended || (!bServer && !bOwner)) { return; }
			if (bServer) { Original->bAlwaysRelevant = true; }
			Original->SetActorHiddenInGame(true); Original->SetActorEnableCollision(false);
			Original->GetCharacterMovement()->SetComponentTickEnabled(false);
			bSuspended = true;
		}
		bool Spawn(UWorld& W)
		{
			const FString& Variant = Cells[Index].Variant;
			auto* Class = Variant == TEXT("SeparateRpc") ? ASprintRpcCharacter::StaticClass()
				: Variant == TEXT("MoveData") ? ASprintMoveDataCharacter::StaticClass() : ASprintMoveDataBitCharacter::StaticClass();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
			const double HalfHeight = Class->GetDefaultObject<ASprintTrialCharacter>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Subject = W.SpawnActor<ASprintTrialCharacter>(Class, StartFoot() + FVector(0,0,HalfHeight), Heading(), Params);
			if (!Subject.IsValid() || !Subject->InitializePresentation(*Original)) { return false; }
			Subject->TrialId = Trial; Subject->bAlwaysRelevant = true;
			Controller->Possess(Subject.Get()); Controller->SetControlRotation(Heading());
			return Controller->GetPawn() == Subject.Get();
		}
		void Prepare(UWorld& W)
		{
			if (!Controller.IsValid() || !Original.IsValid()) { Problem(TEXT("Original participant disappeared.")); return; }
			if (bServer && !Subject.IsValid())
			{
				if (!Spawn(W)) { Problem(TEXT("Cannot spawn the test character at the fixed start.")); return; }
			}
			if (!Subject.IsValid())
			{
				for (TActorIterator<ASprintTrialCharacter> It(&W); It; ++It) { if (It->TrialId == Trial) { Subject = *It; break; } }
			}
			if (!Subject.IsValid() || !Subject->HasTrialPresentation() || !Subject->GetCharacterMovement()->IsMovingOnGround()
				|| Subject->GetVelocity().SizeSquared2D() > 1.) { return; }
			if (bServer || bOwner)
			{
				if (Controller->GetPawn() != Subject.Get() || Controller->AcknowledgedPawn != Subject.Get()) { return; }
				if ((bOwner && Subject->GetLocalRole() != ROLE_AutonomousProxy)
					|| (bServer && Subject->GetCharacterMovement()->GetPredictionData_Server_Character()->CurrentClientTimeStamp <= 0.f)) { return; }
			}
			else if (Subject->GetLocalRole() != ROLE_SimulatedProxy) { return; }
			FString Error;
			if (bServer && !IsCourseClear(*Subject, Heading().Vector(), Error)) { Problem(Error); return; }
			if (!bOwner && !bServer)
			{
				Camera = SprintTrialVideo::PlaceCamera(*Controller, *Subject, Heading().Vector(), Error, true);
				if (!Camera.IsValid()) { Problem(Error); return; }
				Controller->SetViewTarget(Camera.Get());
			}
			if (bOwner) { Subject->TrialCamera = FollowCamera; Controller->SetViewTarget(Subject.Get()); }
			Driver = W.GetNetDriver(); Capture = USprintTrialCapture::Find(&W);
			if (!Driver.IsValid() || !Capture.IsValid() || Capture->IsRecording() || !Capture->Open(Dir, Role, Trial, true))
			{ Problem(TEXT("Role capture is unavailable.")); return; }
			bOpened = true;
			Capture->EnableTapFrames(*Subject);
			Capture->EnablePreventionDiagnostics();
			auto Actual = MakeShared<FJsonObject>();
			NetworkBefore.Emplace(Driver->PacketSimulationSettings);
			const auto Settings = bOwner ? Network(Cells[Index].Profile) : FPacketSimulationSettings();
			if (!ApplyNetwork(*Driver, Settings, *Actual) || !WriteJson(Dir / (Role + TEXT(".ready")), Actual))
			{ Problem(TEXT("Link readback or role readiness failed.")); return; }
			Stage = EStage::WaitingStart;
		}

		bool Tick(float)
		{
			const double Now = FPlatformTime::Seconds();
			FString Signal;
			if (Exists(Session / TEXT("shutdown.txt")))
			{
				if (Stage != EStage::Idle) { EndBatch(TEXT("Failed"), TEXT("A session process exited.")); }
				FPlatformMisc::RequestExit(false);
				return false;
			}
			auto* W = GameWorld();
			if (Stage == EStage::Idle)
			{
				if (W && !bOnline && (bServer || (GetController(*W) && GetController(*W)->GetPawn())))
				{
					bOnline = WriteAtomic(Session / (Role + TEXT(".online")), TEXT("Ready"));
					Message(bOwner ? TEXT("Command ready: SprintTrial.TapCompare [1|6]") : TEXT("Waiting for owner command."));
				}
				if (!bOwner && bOnline)
				{
					TSharedPtr<FJsonObject> Request;
					if (Exists(Session / TEXT("active.json")) && ReadJson(Session / TEXT("active.json"), Request))
					{
						const FString Name = Request->GetStringField(TEXT("Batch"));
						const int32 Blocks = Request->GetIntegerField(TEXT("Blocks"));
						if (Name != LastBatch && FPaths::GetCleanFilename(Name) == Name && Name.Contains(TEXT("-TapCompare-"))
							&& (Blocks == 1 || Blocks == 6)) { Join(Name, Blocks); }
					}
				}
				return true;
			}
			if (ReadText(Batch / TEXT("end.txt"), Signal)) { Message(Signal + TEXT("  ") + Batch); EndBatch(TEXT("Ended"), Signal); return true; }
			if (bOwner)
			{
				for (const TCHAR* R : Roles)
				{
					if (ReadText(Batch / (FString(R) + TEXT(".failure")), Signal))
					{ EndBatch(TEXT("Failed"), FString(R) + TEXT(": ") + Signal); return true; }
				}
			}
			if (Exists(Batch / (Role + TEXT(".failure")))) { return true; }
			if (!W || Now > Deadline) { Problem(W ? TEXT("Timed out waiting for a participant.") : TEXT("Lv_Jang connection closed.")); return true; }
			if (Stage == EStage::Join)
			{
				if (!Controller.IsValid())
				{
					auto* PC = GetController(*W);
					const auto* Packed = IConsoleManager::Get().FindConsoleVariable(TEXT("p.NetUsePackedMovementRPCs"));
					if (!Packed || Packed->GetInt() != 1) { Problem(TEXT("Packed movement RPCs are required.")); return true; }
					if (!PC || !Cast<ACharacter>(PC->GetPawn()) || !W->GetNetDriver() || (bOwner && !PC->PlayerCameraManager)) { return true; }
					if (bServer && !PC->GetNetConnection()) { return true; }
					Controller = PC; Original = CastChecked<ACharacter>(PC->GetPawn());
					ViewBefore = PC->GetViewTarget(); RotationBefore = PC->GetControlRotation();
					bHiddenBefore = Original->IsHidden(); bCollisionBefore = Original->GetActorEnableCollision();
					bTickBefore = Original->GetCharacterMovement()->IsComponentTickEnabled(); bRelevantBefore = Original->bAlwaysRelevant;
					if (bOwner)
					{
						FollowCamera = PC->PlayerCameraManager->GetCameraCacheView();
						FollowCamera.Location -= Original->GetActorLocation();
					}
					if (!WriteAtomic(Batch / (Role + TEXT(".joined")), TEXT("Ready"))) { Problem(TEXT("Could not join the batch.")); return true; }
				}
				if (AllRoles(Batch, TEXT(".joined"))) { Suspend(); StartNext(); }
				return true;
			}
			if (Stage == EStage::WaitingCell)
			{
				if (!Cells.IsValidIndex(Index) || !ReadText(CellFile(), Signal)) { return true; }
				if (!FGuid::ParseExact(Signal, EGuidFormats::Digits, Trial)) { Problem(TEXT("Invalid cell identity.")); return true; }
				Dir = DirectoryFor(Signal); Manifest = MakeShared<FJsonObject>(); bReported = false; Card.Reset();
				const auto& C = Cells[Index];
				AppliedOwnerLink = Network(C.Profile);
				Manifest->SetStringField(TEXT("RunId"), Signal); Manifest->SetStringField(TEXT("Environment"), TEXT("Packaged-Listen"));
				Manifest->SetStringField(TEXT("Map"), W->GetPackage()->GetName()); Manifest->SetStringField(TEXT("Variant"), C.Variant);
				Manifest->SetStringField(TEXT("Network"), C.Profile); Manifest->SetNumberField(TEXT("Block"), C.Block);
				Manifest->SetNumberField(TEXT("ExecutionOrder"), C.Order); Manifest->SetStringField(TEXT("ExecutableSha256"), Hash);
				Manifest->SetStringField(TEXT("EngineVersion"), FEngineVersion::Current().ToString());
				Manifest->SetStringField(TEXT("TrialBuild"), ANSI_TO_TCHAR(__DATE__ " " __TIME__));
				Manifest->SetStringField(TEXT("Scenario"), TEXT("TapCompare")); Manifest->SetStringField(TEXT("StartFootLocation"), StartFoot().ToString());
				Manifest->SetNumberField(TEXT("HeadingDegrees"), Heading().Yaw); Manifest->SetNumberField(TEXT("TargetFPS"), 60);
				Manifest->SetNumberField(TEXT("TapMs"), 100); Manifest->SetNumberField(TEXT("MainSeconds"), MainSeconds);
				Manifest->SetNumberField(TEXT("TailSeconds"), TotalSeconds - MainSeconds); Manifest->SetNumberField(TEXT("LargeCorrectionCm"), LargeCm);
				Manifest->SetNumberField(TEXT("MaxPositionErrorSquared"), GetDefault<AGameNetworkManager>()->MAXPOSITIONERRORSQUARED);
				Manifest->SetBoolField(TEXT("PacketCapture"), false);
				Stage = EStage::Preparing;
			}
			if (Stage == EStage::Preparing) { Prepare(*W); return true; }
			if (Stage == EStage::WaitingStart)
			{
				const FString File = Dir / TEXT("start.txt");
				if (bOwner && !Exists(File) && AllRoles(Dir, TEXT(".ready")))
				{
					for (const TCHAR* R : Roles)
					{
						TSharedPtr<FJsonObject> Actual;
						if (!ReadJson(Dir / (FString(R) + TEXT(".ready")), Actual)) { Problem(TEXT("Cannot read effective role settings.")); return true; }
						Manifest->SetObjectField(FString(R) + TEXT("Link"), Actual);
					}
					if (!WriteAtomic(File, FString::Printf(TEXT("%.9f"), Now + WarmupSeconds))) { Problem(TEXT("Cannot schedule start.")); return true; }
				}
				if (ReadText(File, Signal))
				{
					Start = FCString::Atod(*Signal);
					if (Start - Now < .25) { Problem(TEXT("Shared start reached too late.")); return true; }
					Manifest->SetNumberField(TEXT("OwnerInputStartPlatformSeconds"), Start);
					Manifest->SetArrayField(TEXT("ProfileWindows"), {MakeShared<FJsonValueNumber>(Start), MakeShared<FJsonValueNumber>(Start + MainSeconds)});
					if (bOwner && !WriteJson(Dir / TEXT("manifest.json"), Manifest.ToSharedRef())) { Problem(TEXT("Cannot write trial manifest.")); return true; }
					if (bOwner) { CastChecked<USprintObservedMovement>(Subject->GetCharacterMovement())->BeginVideoMeasurement(Start, Start + MainSeconds, true); }
					Capture->Start();
					Stage = EStage::Measuring; Deadline = Start + TotalSeconds + 20.;
				}
				return true;
			}
			if (Stage == EStage::Measuring && Now >= Start + TotalSeconds)
			{
				if (!Capture.IsValid() || !Capture->Finish()) { Problem(TEXT("Could not flush role records.")); return true; }
				bFlushed = true;
				if (!WriteAtomic(Dir / (Role + TEXT(".saved")), TEXT("Done"))) { Problem(TEXT("Could not mark role saved.")); return true; }
				Stage = EStage::Report;
			}
			if (Stage == EStage::Report)
			{
				if (bOwner && AllRoles(Dir, TEXT(".saved")))
				{
					FString Result;
					const bool bValid = SprintTapReport::FinishCell(Dir, *Manifest, Result);
					const FString Status = bValid ? TEXT("Completed") : TEXT("Failed");
					Manifest->SetStringField(TEXT("Outcome"), Status);
					if (!WriteJson(Dir / TEXT("manifest.json"), Manifest.ToSharedRef()) ||
						!SprintTapReport::Attempt(Batch, Cells[Index], Trial.ToString(EGuidFormats::Digits), Dir, Status, bValid ? FString() : Result)
						|| !WriteAtomic(Dir / TEXT("card.txt"), Status + TEXT("  ") + Result))
					{ Problem(TEXT("Cannot finalize the cell.")); return true; }
					AppendOutcome(Dir, Status + TEXT(" — ") + Result);
					bReported = true;
					if (bValid) { ++Completed; }
				}
				if (ReadText(Dir / TEXT("card.txt"), Card)) { Stage = EStage::Card; CardUntil = Now + 2.; Message(Card); }
			}
			if (Stage == EStage::Card && Now >= CardUntil)
			{
				RestoreCell(TEXT("Completed"));
				if (!WriteAtomic(Dir / (Role + TEXT(".restored")), TEXT("Done"))) { Problem(TEXT("Could not mark role restored.")); return true; }
				Stage = EStage::Restored;
			}
			if (Stage == EStage::Restored && AllRoles(Dir, TEXT(".restored")))
			{
				Dir.Reset(); ++Index; StartNext();
			}
			return true;
		}

		void WorldTick(UWorld* W, ELevelTick, float)
		{
			if (!bOnline || !W || W != GameWorld()) { return; }
			if (Stage == EStage::Measuring && (!Subject.IsValid() || !Controller.IsValid() || !Capture.IsValid()))
			{ if (!Exists(Batch / (Role + TEXT(".failure")))) { Problem(TEXT("Lost the trial actor or controller.")); } return; }
			const double Elapsed = Start > 0. ? FPlatformTime::Seconds() - Start : -1.;
			if (Stage == EStage::Measuring && Elapsed >= 0. && Elapsed < TotalSeconds)
			{
				if (bOwner)
				{
					auto* Movement = Subject->GetCharacterMovement();
					if (!Movement->IsMovingOnGround()) { Problem(TEXT("Owner left the trial floor.")); return; }
					const float MoveTime = Movement->GetPredictionData_Client_Character()->CurrentTimeStamp;
					if (MoveTime < LastMoveTime) { ++Epoch; }
					LastMoveTime = MoveTime;
					const int32 PreviousPhase = Subject->TrialPhase;
					Subject->TrialPhase = Elapsed < MainSeconds ? FMath::FloorToInt(Elapsed / 2.) : INDEX_NONE;
					while (Edges.IsValidIndex(NextEdge) && Elapsed >= Edges[NextEdge].Seconds)
					{
						const auto& Edge = Edges[NextEdge++];
						Capture->Record(*Subject, TEXT("PlannedInput"), MoveTime, Epoch, FVector::ZeroVector, NextEdge,
							Subject->TrialPhase, Edge.Seconds, Edge.bPressed);
					}
					const bool bRun = NextEdge && Edges[NextEdge - 1].bPressed;
					auto* Policy = Subject->GetSprintPolicy();
					const bool bTransition = bRun != Policy->IsRequested();
					Policy->Request(bRun);
					if (PreviousPhase != Subject->TrialPhase || bTransition)
					{
						Capture->Record(*Subject, TEXT("Input"), MoveTime, Epoch, FVector::ZeroVector, bRun ? 1. : 0., Subject->TrialPhase);
					}
					if (bTransition) { (bRun ? TapPress : TapRelease) = Elapsed; }
					if (Elapsed < ForwardSeconds) { Subject->AddMovementInput(Heading().Vector()); }
				}
				if (!bOwner && !bServer) { Subject->SampleObserverMesh(Heading().Vector()); Capture->Record(*Subject, TEXT("RemoteSample")); }
				if (!bServer) { SprintTrialVideo::DrawLocalPositions(*Subject, bOwner ? Subject.Get() : nullptr); }
			}
			if (bServer || !GEngine) { return; }
			FString Display;
			if (Stage == EStage::Idle) { Display = bOwner ? TEXT("Owner | Ready: SprintTrial.TapCompare [1|6]") : TEXT("Observer | Waiting for the owner"); }
			else if (Cells.IsValidIndex(Index))
			{
				const auto& C = Cells[Index];
				Display = FString::Printf(TEXT("%s | %s | block %d | cell %d/%d | %s | %s\n"), *Role, *FPaths::GetCleanFilename(Batch),
					C.Block, C.Order, Cells.Num(), *C.Variant, *C.Profile);
				if (Stage == EStage::Card || Stage == EStage::Restored) { Display += Card; }
				else if (Stage == EStage::Measuring && Subject.IsValid())
				{
					const auto& N = AppliedOwnerLink;
					Display += FString::Printf(TEXT("Up %d..%d ms J%d L%d%% | Down %d ms L%d%% | %.2fs | %s\n"),
						N.PktLagMin,N.PktLagMax,N.PktJitter,N.PktLoss,N.PktIncomingLagMin,N.PktIncomingLoss,Elapsed,
						Elapsed < 0 ? TEXT("Ready") : Elapsed < 2. ? TEXT("Walk") : Elapsed < 2.1 ? TEXT("Tap") :
						Elapsed < ForwardSeconds ? TEXT("Walk") : Elapsed < MainSeconds ? TEXT("Stop") : TEXT("Late response"));
					if (bOwner)
					{
						Display += FString::Printf(TEXT("Owner press %s | release %s | corrections [0,8s): %d"),
							TapPress.IsSet() ? *FString::Printf(TEXT("%.3fs"), TapPress.GetValue()) : TEXT("--"),
							TapRelease.IsSet() ? *FString::Printf(TEXT("%.3fs"), TapRelease.GetValue()) : TEXT("--"),
							CastChecked<USprintObservedMovement>(Subject->GetCharacterMovement())->GetVideoCorrectionCount());
					}
					else
					{
						Display += FString::Printf(TEXT("Owner tap plan: 2.000 -> 2.100s | Remote update gap %.1f ms, reverse mesh %.2f cm"),
							Subject->GetObserverUpdateGapMs(), Subject->GetObserverReverseCm());
					}
				}
				else { Display += TEXT("Preparing"); }
			}
			GEngine->AddOnScreenDebugMessage(8102, .25f, FColor::Cyan, Display);
		}

		FString Session, Role, Hash, Batch, LastBatch, Dir, Card;
		FPacketSimulationSettings AppliedOwnerLink;
		TSharedPtr<FJsonObject> Manifest;
		TArray<FCell> Cells;
		const TArray<FSprintInputEdge> Edges = SprintTrialInput::TapEdges(100);
		EStage Stage = EStage::Idle;
		FGuid Trial;
		int32 Index = 0, Completed = 0, NextEdge = 0, Epoch = 0;
		float LastMoveTime = 0.f;
		double Deadline = 0., Start = -1., CardUntil = 0.;
		bool bServer = false, bOwner = false, bOnline = false, bSuspended = false, bOpened = false, bFlushed = false, bReported = false;
		bool bHiddenBefore = false, bCollisionBefore = false, bTickBefore = false, bRelevantBefore = false;
		TWeakObjectPtr<APlayerController> Controller;
		TWeakObjectPtr<ACharacter> Original;
		TWeakObjectPtr<AActor> ViewBefore;
		FMinimalViewInfo FollowCamera;
		TOptional<double> TapPress, TapRelease;
		TWeakObjectPtr<ACameraActor> Camera;
		TWeakObjectPtr<ASprintTrialCharacter> Subject;
		TWeakObjectPtr<USprintTrialCapture> Capture;
		TWeakObjectPtr<UNetDriver> Driver;
		TOptional<FPacketSimulationSettings> NetworkBefore;
		FRotator RotationBefore = FRotator::ZeroRotator;
	};

	FSession Session;
	const auto Startup = FCoreDelegates::GetOnPostEngineInit().AddRaw(&Session, &FSession::Initialize);
	FAutoConsoleCommand Begin(TEXT("SprintTrial.TapCompare"), TEXT("Run the four-profile tap comparison [1|6 blocks]."),
		FConsoleCommandWithArgsDelegate::CreateRaw(&Session, &FSession::Begin));
	FAutoConsoleCommand Close(TEXT("SprintTrial.Close"), TEXT("Stop and restore the current packaged tap comparison."),
		FConsoleCommandDelegate::CreateRaw(&Session, &FSession::Cancel));
}

#endif
