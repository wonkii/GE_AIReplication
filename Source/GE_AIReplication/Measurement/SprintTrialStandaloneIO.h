#pragma once

#include "CoreMinimal.h"

class FJsonObject;

namespace SprintCostStandalone
{
	bool ReadJson(const FString& Path, TSharedPtr<FJsonObject>& Json);
	bool WriteAtomic(const FString& Path, const FString& Text);
	bool WriteJson(const FString& Path, const TSharedRef<FJsonObject>& Json);
}
