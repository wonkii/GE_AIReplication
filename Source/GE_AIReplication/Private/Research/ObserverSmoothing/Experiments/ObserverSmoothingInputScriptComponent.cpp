#include "ObserverSmoothingInputScriptComponent.h"
#include "ObserverSmoothingRecordingSubsystem.h"
#include "Research/ObserverSmoothing/Core/ObserverSmoothingResearchScope.h"
#include "Research/ObserverSmoothing/CMC/ObserverSmoothingCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogObserverSmoothingScript, Log, All);

namespace
{
	FObserverSmoothingScriptStep RbStep(const TCHAR* Name, EObserverSmoothingStepType Type, float Yaw, float Scale, float Duration)
	{
		FObserverSmoothingScriptStep Result;
		Result.Name = Name; Result.Type = Type; Result.YawDegrees = Yaw; Result.InputScale = Scale; Result.Duration = Duration;
		return Result;
	}

	UObserverSmoothingInputScriptComponent* RbFindLocalScript(UWorld* World)
	{
		if (!ObserverSmoothingResearchScope::IsC(World)) { return nullptr; }
		APlayerController* Controller = World->GetFirstPlayerController();
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		return Pawn && Pawn->IsA<AObserverSmoothingCharacter>() ? Pawn->FindComponentByClass<UObserverSmoothingInputScriptComponent>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs RbStartCommand(TEXT("rb.Script.Start"),
		TEXT("Start the scripted movement on this window's local character. Optional arg: loop count."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UObserverSmoothingInputScriptComponent* Script = RbFindLocalScript(World);
			if (!Script) { UE_LOG(LogObserverSmoothingScript, Warning, TEXT("rb.Script.Start: no local character with InputScript in %s"), *GetNameSafe(World)); return; }
			if (ObserverSmoothingResearchScope::IsBatchActive()) { UE_LOG(LogObserverSmoothingScript, Warning, TEXT("Use rb.Batch.Stop first")); return; }
			Script->StartScript(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0);
		}));

	void RbSetVariable(const TCHAR* Name, const FString& Value)
	{
		// SetByConsole: values typed earlier in the console have that priority, and lower-priority sets are ignored.
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) { Variable->Set(*Value, ECVF_SetByConsole); }
	}

	FAutoConsoleCommandWithWorldAndArgs RbRunCommand(TEXT("rb.Run"),
		TEXT("One-shot B run, typed in the window of the client that should move (Client B).\n")
		TEXT("rb.Run <Condition> [Loops=5] [SmoothMode=-1 keep|0 Disabled|1 Linear|2 Exponential] [SmoothTime=-1 keep] [RunId=auto]\n")
		TEXT("Sets rb.Condition/RunId/Smooth.*, rb.Record 1, starts the script after 0.5 s, rb.Record 0 1 s after it completes."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UObserverSmoothingInputScriptComponent* Script = RbFindLocalScript(World);
			if (!Script || !World) { UE_LOG(LogObserverSmoothingScript, Warning, TEXT("rb.Run: run it in the window of the character that should move")); return; }
			const auto* Record = IConsoleManager::Get().FindConsoleVariable(TEXT("rb.Record"));
			if (ObserverSmoothingResearchScope::IsBatchActive() || Script->IsRunning() || (Record && Record->GetInt() != 0)) { UE_LOG(LogObserverSmoothingScript, Warning, TEXT("rb.Run: script/recording already running")); return; }
			const FString Condition = Args.Num() > 0 ? Args[0] : FString(TEXT("Unlabeled"));
			const int32 Loops = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			const int32 Mode = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : -1;
			const FString Time = Args.Num() > 3 ? Args[3] : FString(TEXT("-1"));
			static const TCHAR* ModeNames[] = { TEXT("Dis"), TEXT("Lin"), TEXT("Exp") };
			const FString RunId = Args.Num() > 4 ? Args[4]
				: FDateTime::Now().ToString(TEXT("%m%d-%H%M%S")) + TEXT("_") + (Mode >= 0 && Mode <= 2 ? ModeNames[Mode] : TEXT("Keep"));
			RbSetVariable(TEXT("rb.Record"), TEXT("0"));
			RbSetVariable(TEXT("rb.Condition"), Condition);
			RbSetVariable(TEXT("rb.RunId"), RunId);
			RbSetVariable(TEXT("rb.Smooth.Mode"), FString::FromInt(Mode));
			RbSetVariable(TEXT("rb.Smooth.LocationTime"), Time);
			RbSetVariable(TEXT("rb.Record"), TEXT("1"));
			UE_LOG(LogObserverSmoothingScript, Log, TEXT("rb.Run: RunId=%s Condition=%s Mode=%d SmoothTime=%s -> starting in 0.5 s"), *RunId, *Condition, Mode, *Time);
			// Give every world (server, other clients) a tick to open its recording before the first step mark.
			TWeakObjectPtr<UObserverSmoothingInputScriptComponent> Weak(Script);
			FTimerHandle Handle;
			World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, Loops]()
			{
				if (UObserverSmoothingInputScriptComponent* Pending = Weak.Get())
				{
					Pending->bStopRecordingOnComplete = true;
					if (!Pending->StartScript(Loops)) { RbSetVariable(TEXT("rb.Record"), TEXT("0")); }
				}
			}), 0.5f, false);
		}));

	FAutoConsoleCommandWithWorldAndArgs RbStopCommand(TEXT("rb.Script.Stop"),
		TEXT("Stop the scripted movement on this window's local character."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (ObserverSmoothingResearchScope::IsBatchActive()) { UE_LOG(LogObserverSmoothingScript, Warning, TEXT("Use rb.Batch.Stop")); return; }
			if (UObserverSmoothingInputScriptComponent* Script = RbFindLocalScript(World)) { Script->StopScript(TEXT("Command")); }
		}));
}

UObserverSmoothingInputScriptComponent::UObserverSmoothingInputScriptComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

TArray<FObserverSmoothingScriptStep> UObserverSmoothingInputScriptComponent::MakeDefaultSteps()
{
	using T = EObserverSmoothingStepType;
	return {
		RbStep(TEXT("Forward"),    T::Move,     0.f,   1.f, 2.0f),
		RbStep(TEXT("Stop"),       T::Move,     0.f,   0.f, 1.0f),
		RbStep(TEXT("TurnRight"),  T::Move,     90.f,  1.f, 1.5f),
		RbStep(TEXT("Reverse"),    T::Move,     270.f, 1.f, 1.5f),
		RbStep(TEXT("Stop"),       T::Move,     0.f,   0.f, 0.5f),
		RbStep(TEXT("Zig"),        T::Move,     45.f,  1.f, 0.4f),
		RbStep(TEXT("Zag"),        T::Move,     315.f, 1.f, 0.4f),
		RbStep(TEXT("Zig"),        T::Move,     45.f,  1.f, 0.4f),
		RbStep(TEXT("Zag"),        T::Move,     315.f, 1.f, 0.4f),
		RbStep(TEXT("Zig"),        T::Move,     45.f,  1.f, 0.4f),
		RbStep(TEXT("Zag"),        T::Move,     315.f, 1.f, 0.4f),
		RbStep(TEXT("JumpForward"),T::JumpMove, 0.f,   1.f, 1.2f),
		RbStep(TEXT("Stop"),       T::Move,     0.f,   0.f, 1.0f),
		RbStep(TEXT("ReturnHome"), T::ReturnHome, 0.f, 1.f, 8.0f),
		RbStep(TEXT("Rest"),       T::Move,     0.f,   0.f, 1.0f),
	};
}

void UObserverSmoothingInputScriptComponent::BeginPlay()
{
	Super::BeginPlay();
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		// Input must be added before the movement component consumes it this frame.
		Character->GetCharacterMovement()->AddTickPrerequisiteComponent(this);
	}
}

bool UObserverSmoothingInputScriptComponent::StartScript(int32 LoopCount)
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (bRunning || !ObserverSmoothingResearchScope::IsC(GetWorld()) || !Pawn || !Pawn->IsLocallyControlled())
	{
		UE_LOG(LogObserverSmoothingScript, Warning, TEXT("InputScript can only run on the locally controlled character (%s)"), *GetNameSafe(GetOwner()));
		return false;
	}
	ActiveSteps = Steps.Num() > 0 ? Steps : MakeDefaultSteps();
	LoopTarget = LoopCount > 0 ? LoopCount : Loops;
	Origin = Pawn->GetActorLocation();
	Loop = 0; StepIndex = 0; bRunning = true;
	SetComponentTickEnabled(true);
	Mark(TEXT("ScriptStart"));
	EnterStep();
	UE_LOG(LogObserverSmoothingScript, Log, TEXT("InputScript started: %d loops x %d steps"), LoopTarget, ActiveSteps.Num());
	return true;
}

void UObserverSmoothingInputScriptComponent::StopScript(FName Reason)
{
	if (!bRunning) { return; }
	LeaveStep();
	bRunning = false;
	SetComponentTickEnabled(false);
	Mark(FString::Printf(TEXT("ScriptStop:%s"), *Reason.ToString()));
	if (bStopRecordingOnComplete && GetWorld())
	{
		bStopRecordingOnComplete = false;
		// Keep recording briefly so the last correction and smoothing settle are captured.
		FTimerHandle Handle;
		GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([]()
		{
			RbSetVariable(TEXT("rb.Record"), TEXT("0"));
			UE_LOG(LogObserverSmoothingScript, Log, TEXT("rb.Run: recording stopped"));
		}), 1.0f, false);
	}
	UE_LOG(LogObserverSmoothingScript, Log, TEXT("InputScript stopped (%s)"), *Reason.ToString());
}

void UObserverSmoothingInputScriptComponent::EnterStep()
{
	StepElapsed = 0.f;
	const FObserverSmoothingScriptStep& Current = ActiveSteps[StepIndex];
	if (Current.Type == EObserverSmoothingStepType::JumpMove)
	{
		if (ACharacter* Character = Cast<ACharacter>(GetOwner())) { Character->Jump(); }
	}
	Mark(TEXT("StepEnter"));
}

void UObserverSmoothingInputScriptComponent::LeaveStep()
{
	if (ActiveSteps.IsValidIndex(StepIndex) && ActiveSteps[StepIndex].Type == EObserverSmoothingStepType::JumpMove)
	{
		if (ACharacter* Character = Cast<ACharacter>(GetOwner())) { Character->StopJumping(); }
	}
}

void UObserverSmoothingInputScriptComponent::Mark(const FString& Event) const
{
	UObserverSmoothingRecordingSubsystem* Recorder = GetWorld() ? GetWorld()->GetSubsystem<UObserverSmoothingRecordingSubsystem>() : nullptr;
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Recorder || !Pawn) { return; }
	const FName StepName = ActiveSteps.IsValidIndex(StepIndex) ? ActiveSteps[StepIndex].Name : NAME_None;
	Recorder->RecordScriptEvent(*Pawn, Event, Loop, StepIndex, StepName);
}

void UObserverSmoothingInputScriptComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!bRunning || !Pawn) { return; }
	if (!Pawn->IsLocallyControlled()) { StopScript(TEXT("LostControl")); return; }

	StepElapsed += DeltaTime;
	const FObserverSmoothingScriptStep& Current = ActiveSteps[StepIndex];
	bool bStepDone = StepElapsed >= Current.Duration;

	if (Current.Type == EObserverSmoothingStepType::ReturnHome)
	{
		const FVector ToHome = FVector(Origin.X - Pawn->GetActorLocation().X, Origin.Y - Pawn->GetActorLocation().Y, 0.f);
		if (ToHome.Size() <= ArriveRadius) { bStepDone = true; }
		else { Pawn->AddMovementInput(ToHome.GetSafeNormal(), Current.InputScale); }
	}
	else if (Current.InputScale > 0.f)
	{
		Pawn->AddMovementInput(FRotator(0.f, Current.YawDegrees, 0.f).Vector(), Current.InputScale);
	}

	if (!bStepDone) { return; }
	LeaveStep();
	if (++StepIndex >= ActiveSteps.Num())
	{
		StepIndex = 0;
		if (++Loop >= LoopTarget) { StepIndex = ActiveSteps.Num() - 1; StopScript(TEXT("Completed")); return; }
	}
	EnterStep();
}
