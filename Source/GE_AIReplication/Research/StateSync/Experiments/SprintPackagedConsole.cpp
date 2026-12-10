#include "CoreMinimal.h"

#if WITH_EDITOR && PLATFORM_WINDOWS

#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"

namespace SprintPackagedConsole
{
	FProcHandle Launcher;

	enum class ELaunchMode { Cost, Prevention, Interactive };

	void RunPackagedSprint(const TArray<FString>& Args, ELaunchMode Mode)
	{
		const bool bPrevention = Mode == ELaunchMode::Prevention;
		const bool bInteractive = Mode == ELaunchMode::Interactive;
		if (Launcher.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("A packaged sprint batch is already running."));
			return;
		}
		int32 Blocks = 1;
		const int32 BlockIndex = bPrevention ? 1 : 3;
		if (Args.IsEmpty() || (bInteractive && Args.Num() != 1) || Args.Num() > BlockIndex + 1 || (Args.IsValidIndex(BlockIndex) &&
			(!LexTryParseString(Blocks, *Args[BlockIndex]) || Blocks < 1 || Blocks > 100)))
		{
			UE_LOG(LogTemp, Warning, TEXT("Usage: %s"), bInteractive ? TEXT("SprintTrial.OpenTapClients <staged-game-exe>") : bPrevention
				? TEXT("SprintTrial.PackagedPrevention <staged-game-exe> [blocks]")
				: TEXT("SprintTrial.Packaged <staged-game-exe> [tshark-exe|-] [link-profiles-csv|-] [blocks]"));
			return;
		}
		const FString Game = FPaths::ConvertRelativePathToFull(Args[0]);
		const FString Script = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), bInteractive
			? TEXT("Scripts/Experiments/A_StateSync/OpenSprintTapClients.ps1") : TEXT("Scripts/Experiments/A_StateSync/RunSprintCostTrial.ps1")));
		if (!FPaths::FileExists(Game) || !FPaths::FileExists(Script))
		{
			UE_LOG(LogTemp, Error, TEXT("The packaged game executable or experiment launcher is missing."));
			return;
		}
		FString Parameters = FString::Printf(TEXT("-NoProfile -NonInteractive -File \"%s\" -PackagedGame \"%s\""), *Script, *Game);
		if (!bInteractive) { Parameters += FString::Printf(TEXT(" -Blocks %d"), Blocks); }
		if (bPrevention) { Parameters += TEXT(" -PackagedPrevention"); }
		else
		{
			if (Args.IsValidIndex(1) && Args[1] != TEXT("-")) { Parameters += FString::Printf(TEXT(" -Tshark \"%s\""), *Args[1]); }
			if (Args.IsValidIndex(2) && Args[2] != TEXT("-")) { Parameters += FString::Printf(TEXT(" -LinkProfiles \"%s\""), *Args[2]); }
		}
		void* ReadPipe = nullptr;
		void* WritePipe = nullptr;
		if (!FPlatformProcess::CreatePipe(ReadPipe, WritePipe))
		{
			UE_LOG(LogTemp, Error, TEXT("Could not create a pipe for the packaged sprint launcher."));
			return;
		}
		Launcher = FPlatformProcess::CreateProc(TEXT("pwsh.exe"), *Parameters, false, true, true, nullptr, 0,
			*FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()), WritePipe, nullptr, WritePipe);
		FPlatformProcess::ClosePipe(nullptr, WritePipe);
		if (!Launcher.IsValid())
		{
			FPlatformProcess::ClosePipe(ReadPipe, nullptr);
			UE_LOG(LogTemp, Error, TEXT("Could not start pwsh.exe. Install PowerShell 7 and make it available on the editor's PATH."));
			return;
		}
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([ReadPipe](float)
		{
			const bool bRunning = FPlatformProcess::IsProcRunning(Launcher);
			const FString Output = FPlatformProcess::ReadPipe(ReadPipe).TrimEnd();
			if (!Output.IsEmpty()) { UE_LOG(LogTemp, Display, TEXT("%s"), *Output); }
			if (bRunning) { return true; }
			int32 ExitCode = -1;
			FPlatformProcess::GetProcReturnCode(Launcher, &ExitCode);
			FPlatformProcess::CloseProc(Launcher);
			Launcher.Reset();
			FPlatformProcess::ClosePipe(ReadPipe, nullptr);
			UE_LOG(LogTemp, Display, TEXT("Packaged sprint launcher exited with code %d. See attempts.csv for trial outcomes."), ExitCode);
			return false;
		}), 0.25f);
	}

	FAutoConsoleCommand PackagedSprintCommand(TEXT("SprintTrial.Packaged"),
		TEXT("Run the packaged sprint prevention and IPv4 packet capture experiment."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunPackagedSprint, ELaunchMode::Cost));

	FAutoConsoleCommand PackagedPreventionCommand(TEXT("SprintTrial.PackagedPrevention"),
		TEXT("Compare walking and mixed sprint inputs with baseline and owner uplink impairment."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunPackagedSprint, ELaunchMode::Prevention));

	FAutoConsoleCommand OpenTapClients(TEXT("SprintTrial.OpenTapClients"),
		TEXT("Open two packaged Lv_Jang windows. Enter SprintTrial.TapCompare in the owner window."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunPackagedSprint, ELaunchMode::Interactive));
}
#endif
