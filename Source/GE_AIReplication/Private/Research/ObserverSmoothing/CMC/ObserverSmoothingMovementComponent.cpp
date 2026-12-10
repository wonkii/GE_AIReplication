#include "ObserverSmoothingMovementComponent.h"
#include "Research/ObserverSmoothing/Core/ObserverJitter.h"
#include "Research/ObserverSmoothing/Experiments/ObserverSmoothingRecordingSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

void UObserverSmoothingMovementComponent::UpdateJitter()
{
	const UWorld* World = GetWorld();
	if (!World || !CharacterOwner) { return; }
	const double Arrival = World->GetRealTimeSeconds();
	const float ServerStamp = CharacterOwner->GetReplicatedServerLastTransformUpdateTimeStamp();
	if (ObserverJitter::Update(Arrival, ServerStamp, JitterMaxGap, LastArrival, LastServerStamp, Jitter, LastGap))
	{
		StateBuffer.Reset(); bHasClockOffset = false; ClockOffset = 0.0;
	}
}

void UObserverSmoothingMovementComponent::ResetObserverResearchState()
{
	LastArrival = -1.0; LastServerStamp = -1.f; Jitter = 0.f; LastGap = 0.f;
	StateBuffer.Reset(); bHasClockOffset = false; ClockOffset = 0.0;
	bRateLimitedLastFrame = false;
	GhostOffset = FVector::ZeroVector; bGhostValid = false;
}

float UObserverSmoothingMovementComponent::ComputeSmoothTime() const
{
	const float T0 = NetworkSimulatedSmoothLocationTime;
	if (!bAdaptiveSmoothing || !bAdaptiveTime) { return T0; }
	return FMath::Clamp(T0 + JitterGain * FMath::Max(0.f, Jitter - JitterDeadZone), T0, FMath::Max(T0, MaxSmoothTime));
}

bool UObserverSmoothingMovementComponent::GetGhostLocation(FVector& OutLocation) const
{
	if (!bGhostValid || !UpdatedComponent) { return false; }
	OutLocation = UpdatedComponent->GetComponentLocation() + GhostOffset;
	return true;
}

void UObserverSmoothingMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bObserverResearchEnabled && bGhostValid && DeltaTime > 0.f)
	{
		// Same decay as the engine's Exponential SmoothClientPosition_Interpolate (faster when stopped).
		const float T = Velocity.IsZero() ? 0.05f * GhostSmoothTime : GhostSmoothTime;
		GhostOffset = DeltaTime < T ? GhostOffset * (1.f - DeltaTime / T) : FVector::ZeroVector;
	}
}

float UObserverSmoothingMovementComponent::ComputeBufferDelay() const
{
	if (!bBufferAdaptive) { return BufferDelay; }
	return FMath::Clamp(BufferBaseDelay + BufferJitterGain * Jitter, BufferBaseDelay, FMath::Max(BufferBaseDelay, MaxBufferDelay));
}

void UObserverSmoothingMovementComponent::PushBufferedState(const FVector& Location)
{
	const UWorld* World = GetWorld();
	if (!World || !CharacterOwner) { return; }
	const double Stamp = CharacterOwner->GetReplicatedServerLastTransformUpdateTimeStamp();
	if (Stamp <= 0.0) { return; }
	if (StateBuffer.Num() > 0)
	{
		if (Stamp <= StateBuffer.Last().ServerTime) { return; } // duplicate or reordered state
		if (FVector::Dist(Location, StateBuffer.Last().Location) > NetworkNoSmoothUpdateDistance) { StateBuffer.Reset(); } // teleport
	}
	// Clock mapping: the fastest arrival sets the offset; release it slowly so clock drift cannot pin it.
	// The stamp is the moving client's move time, which stops while it stands still: after a pause the offset
	// jumps by the pause length. Re-sync (and drop the old states) instead of drawing far ahead of the buffer.
	const double Sample = World->GetRealTimeSeconds() - Stamp;
	if (bHasClockOffset && Sample - ClockOffset > JitterMaxGap) { StateBuffer.Reset(); bHasClockOffset = false; }
	if (!bHasClockOffset || Sample < ClockOffset) { ClockOffset = Sample; bHasClockOffset = true; }
	else { ClockOffset += (Sample - ClockOffset) * 0.002; }
	StateBuffer.Add({ Stamp, Location });
	if (StateBuffer.Num() > 64) { StateBuffer.RemoveAt(0, StateBuffer.Num() - 64); }
}

bool UObserverSmoothingMovementComponent::ComputeBufferedLocation(FVector& OutLocation) const
{
	const UWorld* World = GetWorld();
	if (!World || !bHasClockOffset || StateBuffer.Num() < 2) { return false; }
	const double RenderTime = World->GetRealTimeSeconds() - ClockOffset - ComputeBufferDelay();
	int32 Index = 0;
	while (Index < StateBuffer.Num() && StateBuffer[Index].ServerTime < RenderTime) { ++Index; }
	if (Index == 0) { OutLocation = StateBuffer[0].Location; return true; }
	if (Index == StateBuffer.Num())
	{
		// Starved: continue the last segment for at most 0.1 s, then hold.
		const FBufferedState& A = StateBuffer[Index - 2];
		const FBufferedState& B = StateBuffer[Index - 1];
		const double Span = FMath::Max(B.ServerTime - A.ServerTime, 0.001);
		const double Ahead = FMath::Min(RenderTime - B.ServerTime, 0.1);
		OutLocation = B.Location + (B.Location - A.Location) * static_cast<float>(Ahead / Span);
		return true;
	}
	const FBufferedState& A = StateBuffer[Index - 1];
	const FBufferedState& B = StateBuffer[Index];
	const double Alpha = (RenderTime - A.ServerTime) / FMath::Max(B.ServerTime - A.ServerTime, 0.001);
	OutLocation = FMath::Lerp(A.Location, B.Location, static_cast<float>(FMath::Clamp(Alpha, 0.0, 1.0)));
	return true;
}

FString UObserverSmoothingMovementComponent::TuningLabel(float Gain, float MaxTime)
{
	const UObserverSmoothingMovementComponent* Defaults = GetDefault<UObserverSmoothingMovementComponent>();
	FString Label;
	if (!FMath::IsNearlyEqual(MaxTime, Defaults->MaxSmoothTime, 0.001f)) { Label += FString::Printf(TEXT("-m%.2f"), MaxTime); }
	if (!FMath::IsNearlyEqual(Gain, Defaults->JitterGain, 0.01f)) { Label += FString::Printf(TEXT("-g%.1f"), Gain); }
	return Label;
}

void UObserverSmoothingMovementComponent::SmoothCorrection(const FVector& OldLocation, const FQuat& OldRotation,
	const FVector& NewLocation, const FQuat& NewRotation)
{
	const bool bSimulated = bObserverResearchEnabled && CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy;
	if (bSimulated)
	{
		UpdateJitter();
		PushBufferedState(NewLocation);
		// Ghost: the engine's Exponential offset update for the same correction (no nav-walking special case).
		const FVector NewToOld = OldLocation - NewLocation;
		const float Dist = NewToOld.Size();
		if (Dist > NetworkNoSmoothUpdateDistance) { GhostOffset = FVector::ZeroVector; }
		else if (Dist > NetworkMaxSmoothUpdateDistance) { GhostOffset += NewToOld.GetSafeNormal() * NetworkMaxSmoothUpdateDistance; }
		else { GhostOffset += NewToOld; }
		bGhostValid = true;
		if (NetworkSmoothingMode == ENetworkSmoothingMode::Exponential)
		{
			// M2: Exponential smoothing reads the cached time every frame; set it per correction.
			if (FNetworkPredictionData_Client_Character* Data = GetPredictionData_Client_Character()) { Data->SmoothNetUpdateTime = ComputeSmoothTime(); }
		}
		if (UObserverSmoothingRecordingSubsystem* Recorder = GetWorld() ? GetWorld()->GetSubsystem<UObserverSmoothingRecordingSubsystem>() : nullptr)
		{
			// Values before Super: the correction the client is about to absorb and the smoothing it will use.
			Recorder->RecordCorrection(*CharacterOwner, OldLocation, NewLocation, Velocity.Size(),
				CharacterOwner->GetReplicatedServerLastTransformUpdateTimeStamp(), Jitter, LastGap);
		}
	}
	Super::SmoothCorrection(OldLocation, OldRotation, NewLocation, NewRotation);
}

void UObserverSmoothingMovementComponent::SmoothClientPosition(float DeltaSeconds)
{
	bRateLimitedLastFrame = false;
	if (!bObserverResearchEnabled) { Super::SmoothClientPosition(DeltaSeconds); return; }
	FNetworkPredictionData_Client_Character* Data = bAdaptiveSmoothing && bRateLimit
		&& NetworkSmoothingMode == ENetworkSmoothingMode::Exponential
		&& CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy && HasPredictionData_Client()
		? GetPredictionData_Client_Character() : nullptr;
	const FVector Before = Data ? Data->MeshTranslationOffset : FVector::ZeroVector;

	Super::SmoothClientPosition(DeltaSeconds);

	// M4: replace the mesh offset with the buffered (delayed, interpolated) server path.
	if (bInterpBuffer && NetworkSmoothingMode == ENetworkSmoothingMode::Exponential && CharacterOwner
		&& CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy && HasPredictionData_Client() && UpdatedComponent)
	{
		FVector Desired;
		if (ComputeBufferedLocation(Desired))
		{
			GetPredictionData_Client_Character()->MeshTranslationOffset = Desired - UpdatedComponent->GetComponentLocation();
			bNetworkSmoothingComplete = false; // keep being called every frame
			SmoothClientPosition_UpdateVisuals();
		}
		return;
	}

	if (!Data || DeltaSeconds <= 0.f || Before.Size() > RateLimitMaxOffset) { return; }
	// M3: limit how fast the shown mesh closes the gap, so a large late correction is spread instead of snapped.
	const FVector Step = Data->MeshTranslationOffset - Before;
	const float MaxStep = MaxCatchUpSpeed * DeltaSeconds;
	if (Step.Size() <= MaxStep) { return; }
	Data->MeshTranslationOffset = Before + Step.GetSafeNormal() * MaxStep;
	bRateLimitedLastFrame = true;
	// Super may have marked smoothing complete when its own offset reached zero; keep smoothing until ours does.
	bNetworkSmoothingComplete = false;
	SmoothClientPosition_UpdateVisuals();
}
