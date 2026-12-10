#pragma once

#include "CoreMinimal.h"
#include "Research/StateSync/Experiments/SprintTapCompare.h"

class FJsonObject;

namespace SprintTapReport
{
	// The coordinator owns the batch directory and writes its README before this call.
	bool BeginBatch(const FString& Root, const TArray<SprintTapCompare::FCell>& Plan);
	bool Attempt(const FString& Root, const SprintTapCompare::FCell& Cell, const FString& AttemptId,
		const FString& Directory, const FString& Status, const FString& Reason);
	// Call after all three roles have flushed their capture. OutCard also carries technical failure reasons.
	bool FinishCell(const FString& Directory, const FJsonObject& Manifest, FString& OutCard);
}
