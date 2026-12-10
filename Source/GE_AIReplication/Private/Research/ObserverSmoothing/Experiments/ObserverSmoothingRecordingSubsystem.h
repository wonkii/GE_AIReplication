#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Research/SharpMovement/Measurement/SharpRecordingFiles.h"
#include "ObserverSmoothingRecordingSubsystem.generated.h"

class ACharacter;
class ACameraActor;
class UCharacterMovementComponent;
class UObserverSmoothingMovementComponent;
class APawn;
class AActor;
class UPoseableMeshComponent;

/**
 * Per-world recorder for the rubber-banding mitigation (B) experiments. One instance per server/client world,
 * so it works the same in separate processes and in single-process PIE.
 *
 * Console variables (set the same values in every process, e.g. -ExecCmds="rb.RunId R1, rb.Condition L200, rb.Record 1"):
 *   rb.Record 0|1, rb.RunId, rb.Condition, rb.ClientId (optional),
 *   rb.Smooth.Mode -1|0|1|2|3|4 (keep|Disabled|Linear|Exponential|Adaptive|Buffer), rb.Smooth.LocationTime (<=0 keeps; T0 for Adaptive),
 *   rb.Ada.UseTime 0|1, rb.Ada.UseRate 0|1, rb.Ada.Gain/DeadZone/MaxTime/CatchUpSpeed/MaxOffset (<0 keeps the component value),
 *   rb.Buf.Adaptive 0|1, rb.Buf.Delay/Gain/Base (mode 4 interpolation buffer).
 * Separate-process automation (Scripts/Experiments/C_ObserverSmoothing/RunObserverSmoothingProcess.ps1):
 *   rb.AutoScript <loops>  moving client: start the input script 3 s after recording starts with 2+ players
 *   rb.AutoQuit 1          moving client exits when its script is done; server/viewer exit when a peer leaves
 * Extra conditions and video:
 *   rb.MoveSpeed <cm/s>    MaxWalkSpeed of every character in this process (<=0 restores)
 *   rb.Hitch.Ms / rb.Hitch.Prob   viewer client: busy-wait this long with this chance per frame (CPU spike)
 *   rb.Ghost.Draw 1        viewer: green = capsule (hitbox), red = default-Exp ghost from the same corrections
 *   rb.Ghost.Draw 2        video: red see-through ghost body (M_ObserverGhost, else a red skeleton) over the real mesh,
 *                          per-frame afterimage dots, pop highlights, speed above the heads, pop counters
 *   rb.ViewCam 1, rb.ViewLabel 1   viewer: smooth follow camera on the moving player, on-screen variant/jitter
 *   rb.ViewCam 3           fixed-direction camera, only slides (rb.View.Yaw/Pitch/Dist/Follow)
 *   rb.Ghost.Side <cm>     0 = ghost on top of the real mesh; > 0 = ghost walks beside it (parallel comparison)
 *   rb.ViewCam 2           side camera, perpendicular to the walking direction (raised when rb.Ghost.Side > 0)
 *   rb.View.Trail <s>      afterimage length (default 0.5), rb.View.Gap 1 = line mesh -> hitbox with its length
 *   rb.View.Reset          clear the pop counters
 * Output: Saved/Experiments/ObserverSmoothing/<RunId>/<Condition>/
 *   server_samples.csv, client_<Id>_samples.csv, client_<Id>_corrections.csv, <role>_script.csv, <role>_meta.json
 * Time columns: HostTime = FPlatformTime::Seconds() (shared by processes on one PC), ServerTime = (estimated) server world time.
 */
UCLASS()
class GE_AIREPLICATION_API UObserverSmoothingRecordingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	/** rb.View.Reset: clear the video overlay's pop counters. */
	void ResetViewCountersPublic() { ResetViewCounters(); }
	void EndBatchRecording(const FString& Reason) { StopRecording(Reason); RestoreAllSmoothing(); }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	void RecordCorrection(const ACharacter& Character, const FVector& OldLocation, const FVector& NewLocation, float Speed, float ServerStateTime,
		float Jitter, float ArrivalGap);
	void RecordScriptEvent(const APawn& Pawn, const FString& Event, int32 Loop, int32 StepIndex, FName StepName);
	bool IsRecording() const { return bRecording; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FCorrectionState { int32 Count = 0; float LastDistance = 0.f; };
	FSharpRecordingFiles Files;
	TMap<int32, FCorrectionState> Corrections; // by PlayerId
	FString RunId, Condition, RoleTag;
	/** RunId/Condition that failed to open or write; not retried until the labels change. */
	FString BlockedKey;
	double FlushTime = 0;
	bool bRecording = false;
	// Separate-process automation (rb.AutoScript, rb.AutoQuit)
	double RecordingStartTime = 0;
	double PeerLeftTime = -1;
	int32 PeakPlayers = 0;
	bool bAutoStarted = false;
	bool bQuitRequested = false;
	void TickAutomation();
	// Presentation / extra conditions (rb.MoveSpeed, rb.Hitch.*, rb.Ghost.Draw, rb.ViewCam, rb.ViewLabel)
	TWeakObjectPtr<ACharacter> WatchedProxy;
	TWeakObjectPtr<ACameraActor> ViewCamera;
	FVector CamFocus = FVector::ZeroVector;
	TMap<TWeakObjectPtr<UCharacterMovementComponent>, float> OriginalSpeeds;
	ACharacter* FindWatchedProxy();
	void TickPresentation(float DeltaTime);
	// rb.Ghost.Draw 2 (video overlay)
	struct FViewFrame { double Time; FVector Mesh, Ghost; bool bMeshPop, bGhostPop; };
	TArray<FViewFrame> ViewFrames;
	TWeakObjectPtr<AActor> GhostActor;
	TWeakObjectPtr<UPoseableMeshComponent> GhostBody;
	bool bGhostBodyTried = false;
	FVector PrevMesh = FVector::ZeroVector, PrevGhost = FVector::ZeroVector, CamHeading = FVector::ForwardVector;
	bool bHasPrev = false, bMeshInPop = false, bGhostInPop = false;
	int32 MeshPopEvents = 0, GhostPopEvents = 0, MeshPopFrames = 0, GhostPopFrames = 0;
	double MeshPopFlash = -1.0, GhostPopFlash = -1.0, LastWidgetSweep = -10.0;
	float MeshSpeedShown = 0.f, GhostSpeedShown = 0.f;
	void DrawVideoOverlay(ACharacter& Watched, const class UObserverSmoothingMovementComponent& Rubber, float DeltaTime);
	void ResetViewCounters();
	void UpdateViewHeading(const ACharacter& Watched, float DeltaTime);
	static FVector FixedLaneDir();

	void StartRecording();
	void StopRecording(const FString& Reason);
	struct FOriginalSmoothing
	{
		ENetworkSmoothingMode Mode;
		float Time, CachedTime, Gain, DeadZone, MaxTime, CatchUp, MaxOffset, BufDelay, BufGain, BufBase;
		bool bEnabled, bAdaptive, bTime, bRate, bBuffer, bBufAdaptive, bTimestamp;
	};
	TMap<TWeakObjectPtr<UObserverSmoothingMovementComponent>, FOriginalSmoothing> OriginalSmoothing;
	void SaveSmoothing(UObserverSmoothingMovementComponent& Movement);
	void RestoreSmoothing(UObserverSmoothingMovementComponent& Movement, const FOriginalSmoothing& Original);
	void RestoreAllSmoothing();
	void ApplySmoothingOverrides();
	void ApplySprintTrialSmoothing();
	void SampleCharacters(float DeltaTime);
	void WriteMeta(const FString& Outcome) const;
	bool IsServer() const;
	FString ClientId() const;
	double ServerTime() const;
};
