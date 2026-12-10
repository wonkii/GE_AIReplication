#pragma once
#include "CoreMinimal.h"
#include "TxAmrCore.h"
#include "TxAmrTypes.generated.h"

UENUM()
enum class ETxAmrStatus : uint8
{
    Idle, AwaitingHistory, NoChange, Queued, Applied, RejectedWindow, RejectedInput,
    RejectedSafety, RejectedModel, Expired, ApplyUnconfirmed
};

// Owner-only diagnostic result. Candidate is never provided by the client.
USTRUCT()
struct FTxAmrResult
{
    GENERATED_BODY()
    UPROPERTY() uint32 Generation=0;
    UPROPERTY() uint32 GapEnd=0;
    UPROPERTY() ETxAmrStatus Status=ETxAmrStatus::Idle;
    UPROPERTY() int32 Missing=0;
    UPROPERTY() int32 Replaced=0;
    UPROPERTY() int32 WindowFrames=0;
    UPROPERTY() int32 UnsimulatedSlots=0;
    UPROPERTY() FVector Before=FVector::ZeroVector;
    UPROPERTY() FVector Candidate=FVector::ZeroVector;
    UPROPERTY() float CorrectionCm=0.f;
    UPROPERTY() float ModelErrorCm=0.f;
    UPROPERTY() float RemainingCm=0.f;
    UPROPERTY() float DeliveredCm=0.f;
    UPROPERTY() int32 RemainingSegments=0;
    UPROPERTY() FVector ServerLossDelta=FVector::ZeroVector;
    UPROPERTY() FVector ServerObservedVelocity=FVector::ZeroVector;
    // Bounded rolling preview, conditional on unchanged current input.
    TArray<FVector> Preview;

    // Diagnostics only. No client-provided target or change to acceptance rules.
    UPROPERTY() FString SafetyReason;
    UPROPERTY() FVector SafetyPoint=FVector::ZeroVector;
};

struct FTxAmrSample
{
    uint32 Sequence=0;
    TxAmr::Intent Input;
};
struct FTxAmrFrame
{
    int32 Frame=0;
    uint32 Sequence=0;
    TxAmr::Intent Input;
    FVector Position=FVector::ZeroVector;
    FVector Velocity=FVector::ZeroVector;
    double Dt=0.;
    bool bSimulated=true;
    bool bWalking=false;
};
