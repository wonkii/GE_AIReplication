#include "SprintTrialReport.h"
#include "SprintTapReport.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Research/SharpMovement/Measurement/SharpRecordingFiles.h"
#include "Research/StateSync/Movement/SprintTrialCharacter.h"
#include "GameFramework/GameNetworkManager.h"

namespace
{
	struct FTrialEvent
	{
		FString Name;
		double WorldSeconds = 0.;
		FString Time;
		int32 Epoch = 0;
		int32 Phase = INDEX_NONE;
		FVector Position;
		FVector Other;
		double Speed = 0.;
		double MaxSpeed = 0.;
		double MeshOffset = 0.;
		double Value = 0.;
		double PlatformSeconds = -1., Delta = 0., AppliedCap = -1.;
		int32 Intent = -1, Mode = -1, ModeBefore = -1, PeerMode = -1, Forced = -1, RawRow = 0, Packet = -1;

		double Cap() const { return AppliedCap >= 0. ? AppliedCap : MaxSpeed; }
		double End() const { return FCString::Atod(*Time); }
		double Begin() const { return End() - Delta; }
	};

	TArray<FTrialEvent> LoadEvents(const FString& Path)
	{
		TArray<FString> Lines;
		TArray<FTrialEvent> Events;
		if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
		{
			return Events;
		}
		for (int32 Index = 1; Index < Lines.Num(); ++Index)
		{
			TArray<FString> Columns;
			Lines[Index].ParseIntoArray(Columns, TEXT(","), false);
			if (Columns.Num() < 15)
			{
				return {};
			}
			auto Number = [&Columns](int32 Column) { return FCString::Atod(*Columns[Column]); };
			Events.Add({Columns[0], Number(1), Columns[2], FCString::Atoi(*Columns[3]), FCString::Atoi(*Columns[4]),
				FVector(Number(5), Number(6), Number(7)), FVector(Number(8), Number(9), Number(10)),
				Number(11), Number(12), Number(13), Number(14)});
			auto& Event = Events.Last();
			Event.RawRow = Index + 1;
			if (Columns.Num() >= 23)
			{
				Event.PlatformSeconds = Number(15);
				Event.Delta = Number(16);
				Event.Intent = Number(17);
				Event.Mode = Number(18);
				Event.ModeBefore = Number(19);
				Event.PeerMode = Number(20);
				Event.Forced = Number(21);
				Event.AppliedCap = Number(22);
			}
			if (Columns.Num() >= 24) { Event.Packet = Number(23); }
		}
		return Events;
	}

	FString Percentile(TArray<double> Values, double Fraction = .95)
	{
		if (Values.IsEmpty())
		{
			return FString();
		}
		Values.Sort();
		return FString::Printf(TEXT("%.9g"), Values[FMath::CeilToInt(Values.Num() * Fraction) - 1]);
	}

	struct FTransitionWindow
	{
		const FTrialEvent* FirstMove;
		bool bPress;
		int32 OwnerMoves = 0;
		int32 MatchedMoves = 0;
	};

	struct FTransitionStats
	{
		TArray<double> Errors;
		int32 Moves = 0;
		int32 Matched = 0;
		int32 CapMismatches = 0;
		int32 Transitions = 0;
		int32 MissingTransitions = 0;
	};

	FString MoveKey(const FTrialEvent& Event)
	{
		return FString::Printf(TEXT("%d|%s"), Event.Epoch, *Event.Time);
	}

	struct FSummary
	{
		TArray<FString> Fields;
		TArray<FString> Values;
		FSummary() = default;

		void Add(const TCHAR* Field, const FString& Value)
		{
			Fields.Add(Field);
			Values.Add(FSharpRecordingFiles::Csv(Value));
		}

		void Add(const TCHAR* Field, double Value) { Add(Field, FString::Printf(TEXT("%.9g"), Value)); }

		explicit FSummary(const FJsonObject& Manifest)
		{
			for (const TCHAR* Field : {TEXT("RunId"), TEXT("Variant"), TEXT("Scenario"), TEXT("Network"), TEXT("ConditionHash"), TEXT("Instrumentation")})
			{
				Add(Field, Manifest.GetStringField(Field));
			}
			Add(TEXT("Block"), Manifest.GetNumberField(TEXT("Block")));
			if (Manifest.HasField(TEXT("MatrixId")))
			{
				Add(TEXT("MatrixId"), Manifest.GetStringField(TEXT("MatrixId")));
				Add(TEXT("PktJitterMs"), Manifest.GetNumberField(TEXT("PktJitterMs")));
				Add(TEXT("LossPerDirection"), Manifest.GetNumberField(TEXT("OwnerLossPercentPerDirection")));
			}
		}

		bool Save(const FString& Directory) const
		{
			const FString Csv = FString::Join(Fields, TEXT(",")) + TEXT("\n") + FString::Join(Values, TEXT(",")) + TEXT("\n");
			return FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(Directory, TEXT("summary.csv")),
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	};
}

namespace
{
	struct FAppliedWindow
	{
		const FTrialEvent* Press;
		const FTrialEvent* Release = nullptr;
		const FTrialEvent* LastSprint = nullptr;
		double Distance = 0.;
		int32 Moves = 0;
	};

	bool DiagnosticCsv(const FString& Root, const TCHAR* Name, const FString& Csv)
	{
		return FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(Root, Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	FString DiagnosticNumber(double Value) { return FString::Printf(TEXT("%.9g"), Value); }

	TArray<FAppliedWindow> AppliedWindows(const TArray<FTrialEvent>& Events, const TCHAR* Name, bool bOwner)
	{
		TArray<FAppliedWindow> Windows;
		bool bActive = false;
		for (const auto& Event : Events)
		{
			if (Event.Name != Name) { continue; }
			if (bActive && Windows.Last().Press->Epoch != Event.Epoch) { bActive = false; }
			const bool bSprint = bOwner ? (Event.Intent >= 0 ? Event.Intent != 0 : Event.Value != 0.)
				: FMath::IsNearlyEqual(Event.Cap(), double(USprintTrialPolicy::RunSpeed));
			if (bSprint && !bActive) { Windows.Add({&Event}); }
			if (bSprint)
			{
				Windows.Last().LastSprint = &Event;
				++Windows.Last().Moves;
				if (!bOwner) { Windows.Last().Distance += Event.Value; }
			}
			else if (bActive) { Windows.Last().Release = &Event; }
			bActive = bSprint;
		}
		return Windows;
	}

	double WindowOverlap(const FAppliedWindow& A, const FAppliedWindow& B)
	{
		if (A.Press->Epoch != B.Press->Epoch) { return 0.; }
		const double EndA = A.Release ? A.Release->Begin() : A.LastSprint->End();
		const double EndB = B.Release ? B.Release->Begin() : B.LastSprint->End();
		return FMath::Max(0., FMath::Min(EndA, EndB) - FMath::Max(A.Press->Begin(), B.Press->Begin()));
	}

	const FTrialEvent* FindSerial(const TArray<FTrialEvent>& Rows, const TCHAR* Name, int32 Serial)
	{
		return Rows.FindByPredicate([&](const FTrialEvent& Event) { return Event.Name == Name && Event.Value == Serial; });
	}

	FString InputDiagnostics(const TArray<FTrialEvent>& Owner, const TArray<FTrialEvent>& Server)
	{
		FString Csv = TEXT("TrialTap,PlannedPressRow,PlannedReleaseRow,PlannedHeldMs,OwnerPressRow,OwnerReleaseRow,ServerFirstMoveRow,ServerReleaseMoveRow,")
			TEXT("OwnerHeldMs,StartErrorMs,ReleaseErrorMs,DurationErrorMs,ServerSprintDistanceCm,ServerSprintMoves,OverlapMs,Outcome,")
			TEXT("RpcPressSentRow,RpcReleaseSentRow,RpcPressReceivedRow,RpcReleaseReceivedRow,RpcPressAcceptedRow,RpcReleaseAcceptedRow,RpcServerIntervalMs,")
			TEXT("RpcPressToHandlerMs,RpcReleaseToHandlerMs,ServerAppliedHeldMs,OpenWindowLowerBoundMs,OverrunMs,OverrunLowerBoundMs\n");
		const bool bNew = Owner.ContainsByPredicate([](const auto& Event) { return Event.Name == TEXT("OwnerAppliedMove"); });
		const auto Wanted = AppliedWindows(Owner, bNew ? TEXT("OwnerAppliedMove") : TEXT("OwnerMove"), true);
		const auto Actual = AppliedWindows(Server, TEXT("ServerAppliedMove"), false);
		TArray<const FTrialEvent*> Planned;
		for (const auto& Event : Owner)
		{
			if (Event.Name == TEXT("PlannedInput")) { Planned.Add(&Event); }
		}
		int32 NextWanted = 0;
		const int32 NumTaps = Planned.IsEmpty() ? Wanted.Num() : Planned.Num() / 2;
		for (int32 Index = 0; Index < NumTaps; ++Index)
		{
			const FTrialEvent* PlanPress = Planned.IsEmpty() ? nullptr : Planned[Index * 2];
			const FTrialEvent* PlanRelease = PlanPress ? Planned[Index * 2 + 1] : nullptr;
			const FAppliedWindow* Expected = Wanted.IsValidIndex(NextWanted) ? &Wanted[NextWanted] : nullptr;
			if (Expected && PlanRelease && (Expected->Press->PlatformSeconds < PlanPress->PlatformSeconds
				|| Expected->Press->PlatformSeconds < 0. || Expected->Press->PlatformSeconds >= PlanRelease->PlatformSeconds))
			{
				Expected = nullptr;
			}
			if (Expected) { ++NextWanted; }
			const auto* Start = Expected ? Expected->Press : nullptr;
			const auto* End = Expected ? Expected->Release : nullptr;
			const auto* Following = Wanted.IsValidIndex(NextWanted) ? Wanted[NextWanted].Press : nullptr;
			const FAppliedWindow* Matched = nullptr;
			int32 Overlapping = 0;
			bool bMerged = false;
			double BestOverlap = 0.;
			if (Expected)
			{
				for (const auto& Window : Actual)
				{
					if (Window.Press->Epoch != Start->Epoch) { continue; }
					const double Overlap = WindowOverlap(*Expected, Window);
					if (Overlap > UE_SMALL_NUMBER)
					{
						++Overlapping;
						if (Overlap > BestOverlap) { BestOverlap = Overlap; Matched = &Window; }
						bMerged |= Wanted.ContainsByPredicate([&](const FAppliedWindow& Other)
							{ return &Other != Expected && WindowOverlap(Other, Window) > UE_SMALL_NUMBER; });
					}
					else if (!Matched && End && Window.Press->Begin() >= End->Begin()
						&& (!Following || Following->Epoch != Start->Epoch || Window.Press->Begin() < Following->Begin()))
					{
						Matched = &Window;
					}
				}
			}
			const auto* ActualStart = Matched ? Matched->Press : nullptr;
			const auto* ActualEnd = Matched ? Matched->Release : nullptr;
			const bool bStartComparable = Start && ActualStart && Start->Epoch == ActualStart->Epoch && Start->Delta > 0. && ActualStart->Delta > 0.;
			const bool bEndComparable = End && ActualEnd && End->Epoch == ActualEnd->Epoch && End->Delta > 0. && ActualEnd->Delta > 0.;
			const bool bOwnerComplete = Start && End && End->Epoch == Start->Epoch;
			const bool bServerComplete = ActualStart && ActualEnd && ActualStart->Epoch == ActualEnd->Epoch;
			const TCHAR* Outcome = !Start ? TEXT("NoSavedPress") : !ActualStart ? TEXT("NoServerSprint") :
				bMerged ? TEXT("Merged") : !ActualEnd ? TEXT("ReleaseUnobserved") : Overlapping > 1 ? TEXT("Split") :
				Overlapping == 0 ? TEXT("Delayed") : TEXT("Overlap");
			const int32 PressIndex = Start && bNew ? Owner.FindLastByPredicate([&](const auto& Event)
				{ return Event.Name == TEXT("SprintRpcSent") && Event.Intent == 1 && Event.RawRow < Start->RawRow; }) : INDEX_NONE;
			const auto* PressSent = Owner.IsValidIndex(PressIndex) ? &Owner[PressIndex] : nullptr;
			const int32 Serial = PressSent ? int32(PressSent->Value) : bNew ? INDEX_NONE : Index * 2 + 1;
			const auto* ReleaseSent = Serial >= 0 ? FindSerial(Owner, TEXT("SprintRpcSent"), Serial + 1) : nullptr;
			const auto* PressReceived = FindSerial(Server, TEXT("SprintRpcReceived"), Serial);
			const auto* ReleaseReceived = FindSerial(Server, TEXT("SprintRpcReceived"), Serial + 1);
			const auto* PressAccepted = FindSerial(Server, TEXT("SprintRpc"), Serial);
			const auto* ReleaseAccepted = FindSerial(Server, TEXT("SprintRpc"), Serial + 1);
			const auto Row = [](const FTrialEvent* Event) { return Event ? LexToString(Event->RawRow) : FString(); };
			const auto Ms = [](bool bValid, double Sec) { return bValid ? DiagnosticNumber(Sec * 1000.) : FString(); };
			const auto Begin = [](const FTrialEvent* Event) { return Event ? Event->Begin() : 0.; };
			const double Held = Begin(End) - Begin(Start);
			const double ServerHeld = Begin(ActualEnd) - Begin(ActualStart);
			const auto HandlerDelay = [&](const FTrialEvent* A, const FTrialEvent* B)
			{
				return A && B && A->PlatformSeconds >= 0. && B->PlatformSeconds >= A->PlatformSeconds
					? Ms(true, B->PlatformSeconds - A->PlatformSeconds) : FString();
			};
			const int32 LastServerIndex = ActualStart && !ActualEnd ? Server.FindLastByPredicate([&](const auto& Event)
				{ return Event.Name == TEXT("ServerAppliedMove") && Event.Epoch == ActualStart->Epoch; }) : INDEX_NONE;
			const FTrialEvent* LastServerMove = Server.IsValidIndex(LastServerIndex) ? &Server[LastServerIndex] : nullptr;
			Csv += FString::Join(TArray<FString>{
				LexToString(Index + 1), Row(PlanPress), Row(PlanRelease), PlanPress ? Ms(true, PlanRelease->Delta - PlanPress->Delta) : FString(),
				Row(Start), Row(End), Row(ActualStart), Row(ActualEnd), Ms(bOwnerComplete && bNew, Held),
				Ms(bStartComparable, Begin(ActualStart) - Begin(Start)), Ms(bEndComparable, Begin(ActualEnd) - Begin(End)),
				Ms(bStartComparable && bEndComparable && bOwnerComplete && bServerComplete, ServerHeld - Held),
				Matched ? DiagnosticNumber(Matched->Distance) : FString(), Matched ? LexToString(Matched->Moves) : FString(),
				Ms(bStartComparable && bEndComparable && bOwnerComplete && bServerComplete,
					FMath::Max(0., FMath::Min(Begin(End), Begin(ActualEnd)) - FMath::Max(Begin(Start), Begin(ActualStart)))),
				Outcome, Row(PressSent), Row(ReleaseSent), Row(PressReceived), Row(ReleaseReceived), Row(PressAccepted), Row(ReleaseAccepted),
				PressAccepted && ReleaseAccepted ? Ms(true, ReleaseAccepted->WorldSeconds - PressAccepted->WorldSeconds) : FString(),
				HandlerDelay(PressSent, PressReceived), HandlerDelay(ReleaseSent, ReleaseReceived), Ms(bServerComplete && bStartComparable, ServerHeld),
				Ms(LastServerMove != nullptr, LastServerMove ? LastServerMove->End() - Begin(ActualStart) : 0.),
				Ms(bEndComparable, FMath::Max(0., Begin(ActualEnd) - Begin(End))),
				Ms(LastServerMove && End && LastServerMove->Epoch == End->Epoch && End->Delta > 0.,
					LastServerMove ? FMath::Max(0., LastServerMove->End() - Begin(End)) : 0.)
			}, TEXT(",")) + TEXT("\n");
		}
		return Csv;
	}

	FString RpcAttempts(const FString& Source, const FString& Output, const TArray<FTrialEvent>& Owner)
	{
		const TCHAR* Header = TEXT("TraceRawRow,PacketSequence,PacketStatus,Bits,OwnerSendRawRow,TransitionSerial,Evidence\n");
		FString Csv = Header;
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *FPaths::Combine(Output, TEXT("rpc_bits.csv"))))
		{
			FFileHelper::LoadFileToStringArray(Lines, *FPaths::Combine(Source, TEXT("rpc_bits.csv")));
		}
		TMap<int32, TArray<const FTrialEvent*>> Sends;
		for (const auto& Event : Owner)
		{
			if (Event.Name == TEXT("SprintRpcSent") && Event.Packet >= 0) { Sends.FindOrAdd(Event.Packet).Add(&Event); }
		}
		for (int32 Index = 1; Index < Lines.Num(); ++Index)
		{
			TArray<FString> Columns;
			Lines[Index].ParseIntoArray(Columns, TEXT(","), false);
			if (Columns.Num() < 12 || Columns[10] != TEXT("State")) { continue; }
			const auto* Candidates = Sends.Find(FCString::Atoi(*Columns[2]));
			const auto* Match = Candidates && Candidates->Num() == 1 ? (*Candidates)[0] : nullptr;
			Csv += FString::Join(TArray<FString>{LexToString(Index + 1), Columns[2], Columns[3], Columns[8],
				Match ? LexToString(Match->RawRow) : FString(), Match ? DiagnosticNumber(Match->Value) : FString(),
				Match ? TEXT("PacketHint") : TEXT("Unattributed")}, TEXT(",")) + TEXT("\n");
		}
		return Csv;
	}
}

bool SprintTrialReport::WriteDiagnostics(const FString& Source, const FString& Output, const FJsonObject* LiveManifest)
{
	const auto Owner = LoadEvents(FPaths::Combine(Source, TEXT("owner/events.csv")));
	const auto Server = LoadEvents(FPaths::Combine(Source, TEXT("server/events.csv")));
	double CostStart = -1., CostEnd = -1.;
	FString Text;
	TSharedPtr<FJsonObject> SavedManifest;
	if (!LiveManifest && FFileHelper::LoadFileToString(Text, *FPaths::Combine(Source, TEXT("manifest.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), SavedManifest))
	{
		LiveManifest = SavedManifest.Get();
	}
	bool bTapWindow = false;
	if (LiveManifest)
	{
		const TArray<TSharedPtr<FJsonValue>>* Times = nullptr;
		FString Scenario;
		if (LiveManifest->TryGetStringField(TEXT("Scenario"), Scenario) && Scenario == TEXT("TapCompare")
			&& LiveManifest->TryGetNumberField(TEXT("OwnerInputStartPlatformSeconds"), CostStart))
		{
			bTapWindow = true;
			CostEnd = CostStart + SprintTapCompare::MainSeconds;
		}
		else if (LiveManifest->TryGetArrayField(TEXT("ProfileWindows"), Times) && Times->Num() >= 2)
		{
			CostStart = (*Times)[0]->AsNumber();
			CostEnd = Times->Last()->AsNumber();
		}
	}
	TMap<FString, const FTrialEvent*> OwnerMoves, ServerMoves, Checks, Queued;
	TMap<FString, int32> EpisodeByMove;
	TSet<FString> Direct;
	FString Timeline = TEXT("Epoch,MoveTime,OwnerRawRow,ServerRawRow,CheckRawRow,OwnerIntent,ServerIntent,OwnerCap,ServerCap,OwnerMode,ServerMode,")
		TEXT("IntentMismatch,CapMismatch,MovementModeMismatch,PositionErrorCm,PositionThresholdExceeded,CheckReturnedError,ForceObserved,Episode,InCostWindow\n");
	FString Corrections = TEXT("Epoch,MoveTime,OwnerCorrectionRow,ServerCheckRow,Episode,FirstMismatchRow,Evidence,ReconciliationCm,InCostWindow,ServerResponseQueuedRow,ForceObserved,ReconciliationRawRow\n");
	for (const auto& Event : Owner)
	{
		const FString Key = MoveKey(Event);
		if (Event.Name == TEXT("OwnerMove") && !OwnerMoves.Contains(Key)) { OwnerMoves.Add(Key, &Event); }
		if (Event.Name == TEXT("OwnerAppliedMove")) { OwnerMoves.Add(Key, &Event); }
	}
	for (const auto& Event : Server)
	{
		if (Event.Name == TEXT("ServerAppliedMove")) { ServerMoves.Add(MoveKey(Event), &Event); }
		if (Event.Name == TEXT("ServerCheck")) { Checks.Add(MoveKey(Event), &Event); }
		if (Event.Name == TEXT("ServerResponseQueued")) { Queued.Add(MoveKey(Event), &Event); }
	}
	const auto Row = [](const FTrialEvent* E) { return E ? LexToString(E->RawRow) : FString(); };
	const auto Flag = [](bool bKnown, bool bValue) { return bKnown ? LexToString(int32(bValue)) : FString(); };
	const auto OptionalInt = [](int32 Value) { return Value >= 0 ? LexToString(Value) : FString(); };
	const auto InCostWindow = [&](const FTrialEvent& Event)
	{
		return Flag(CostStart >= 0. && Event.PlatformSeconds >= 0.,
			Event.PlatformSeconds >= CostStart && Event.PlatformSeconds < CostEnd);
	};
	TMap<int32, int32> FirstMismatchRows;
	int32 Episode = 0, ActiveEpisode = 0, PreviousEpoch = INDEX_NONE;
	int32 Matched = 0, Mismatched = 0, CorrectionCount = 0, Linked = 0;
	TSet<FString> Seen;
	const auto* NetManager = GetDefault<AGameNetworkManager>();
	for (const auto& Event : Server)
	{
		if (Event.Name != TEXT("ServerAppliedMove") && Event.Name != TEXT("ServerCheck")) { continue; }
		const FString Key = MoveKey(Event);
		if (Seen.Contains(Key)) { continue; }
		Seen.Add(Key);
		const auto* Local = OwnerMoves.FindRef(Key);
		const auto* Applied = ServerMoves.FindRef(Key);
		const auto* Check = Checks.FindRef(Key);
		if (PreviousEpoch != Event.Epoch) { ActiveEpisode = 0; }
		PreviousEpoch = Event.Epoch;
		const bool bCapMismatch = Local && Applied && !FMath::IsNearlyEqual(Local->Cap(), Applied->Cap());
		const int32 OwnerMode = Local ? Local->Mode : -1;
		const int32 ServerMode = Applied ? Applied->Mode : -1;
		const int32 OwnerIntent = Local ? (Local->Intent >= 0 ? Local->Intent : int32(Local->Value != 0.)) : -1;
		const int32 ServerIntent = Applied ? Applied->Intent : -1;
		const bool bModeKnown = Check && Check->PeerMode >= 0 && Check->Mode >= 0;
		const bool bModeMismatch = bModeKnown && Check->PeerMode != Check->Mode;
		const bool bThreshold = Check && NetManager->ExceedsAllowablePositionError(Check->Position - Check->Other);
		Matched += Local && Applied;
		Mismatched += bCapMismatch;
		if (bCapMismatch)
		{
			Direct.Add(Key);
			if (!ActiveEpisode) { ActiveEpisode = ++Episode; FirstMismatchRows.Add(Episode, Event.RawRow); }
		}
		if (ActiveEpisode) { EpisodeByMove.Add(Key, ActiveEpisode); }
		Timeline += FString::Join(TArray<FString>{LexToString(Event.Epoch), Event.Time, Row(Local), Row(Applied), Row(Check), OptionalInt(OwnerIntent),
			OptionalInt(ServerIntent), Local ? DiagnosticNumber(Local->Cap()) : FString(), Applied ? DiagnosticNumber(Applied->Cap()) : FString(),
			OptionalInt(OwnerMode), OptionalInt(ServerMode), Flag(OwnerIntent >= 0 && ServerIntent >= 0, OwnerIntent != ServerIntent),
			Flag(Local && Applied, bCapMismatch), Flag(bModeKnown, bModeMismatch),
			Check ? DiagnosticNumber(FVector::Dist(Check->Position, Check->Other)) : FString(),
			Flag(Check != nullptr, bThreshold), Flag(Check != nullptr, Check && Check->Value != 0.),
			OptionalInt(Check ? Check->Forced : -1), ActiveEpisode ? LexToString(ActiveEpisode) : FString(),
			InCostWindow(Check ? *Check : Event)}, TEXT(",")) + TEXT("\n");
		if (!bCapMismatch && Local && Applied && Check && !bModeMismatch && !bThreshold && Check->Value == 0.)
		{
			ActiveEpisode = 0;
		}
	}
	for (const auto& Entry : OwnerMoves)
	{
		if (Seen.Contains(Entry.Key)) { continue; }
		const auto& Event = *Entry.Value;
		TArray<FString> Columns;
		Columns.SetNum(19);
		Columns[0] = LexToString(Event.Epoch);
		Columns[1] = Event.Time;
		Columns[2] = Row(&Event);
		Columns[5] = OptionalInt(Event.Intent >= 0 ? Event.Intent : int32(Event.Value != 0.));
		Columns[7] = DiagnosticNumber(Event.Cap());
		Columns[9] = OptionalInt(Event.Mode);
		Columns.Last() = InCostWindow(Event);
		Timeline += FString::Join(Columns, TEXT(",")) + TEXT("\n");
	}
	TMap<FString, const FTrialEvent*> Reconciliation;
	for (const auto& Event : Owner)
	{
		if (Event.Name == TEXT("OwnerReplay") || Event.Name == TEXT("OwnerReconciled")) { Reconciliation.Add(MoveKey(Event), &Event); }
	}
	TSet<FString> ReconciledCorrections;
	for (const auto& Event : Owner)
	{
		if (Event.Name != TEXT("OwnerCorrection")) { continue; }
		++CorrectionCount;
		const FString Key = MoveKey(Event);
		const auto* Check = Checks.FindRef(Key);
		const auto* Response = Queued.FindRef(Key);
		const int32 Id = EpisodeByMove.FindRef(Key);
		Linked += Id != 0;
		const auto* Replay = ReconciledCorrections.Contains(Key) ? nullptr : Reconciliation.FindRef(Key);
		if (Replay) { ReconciledCorrections.Add(Key); }
		const TCHAR* Evidence = Direct.Contains(Key) ? TEXT("DirectCapMismatch") : Id ? TEXT("EarlierCapMismatch") :
			Response && Response->Forced == 1 ? TEXT("ForcedUpdateObserved") :
			Check && Check->Value != 0. ? TEXT("ServerErrorObserved") : TEXT("InsufficientEvidence");
		Corrections += FString::Join(TArray<FString>{LexToString(Event.Epoch), Event.Time, Row(&Event), Row(Check), OptionalInt(Id ? Id : -1),
			OptionalInt(Id ? FirstMismatchRows.FindRef(Id) : -1), Evidence,
			Replay ? DiagnosticNumber(FVector::Dist(Replay->Position, Replay->Other)) : FString(),
			InCostWindow(Event), Row(Response), OptionalInt(Response ? Response->Forced : -1), Row(Replay)}, TEXT(",")) + TEXT("\n");
	}
	int32 AckQueued = 0, CorrectionQueued = 0;
	for (const auto& Event : Server)
	{
		if (Event.Name != TEXT("ServerResponseQueued")) { continue; }
		if (Event.Value != 0.) { ++AckQueued; } else { ++CorrectionQueued; }
	}
	FString Loads = TEXT("OwnerEvents,ServerEvents,OwnerMoveKeys,ServerAppliedMoveKeys,MatchedMoves,CapMismatchMoves,OwnerCorrections,")
		TEXT("CorrectionsLinkedToCapMismatch,AcksQueued,CorrectionsQueued\n");
	Loads += FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%d,%d,%s,%s\n"), Owner.Num(), Server.Num(), OwnerMoves.Num(), ServerMoves.Num(),
		Matched, Mismatched, CorrectionCount, Linked, *(Queued.IsEmpty() ? FString() : LexToString(AckQueued)),
		*(Queued.IsEmpty() ? FString() : LexToString(CorrectionQueued)));
	FString InputCsv;
	if (bTapWindow)
	{
		const auto InObservation = [&](const FTrialEvent& Event)
		{
			return Event.PlatformSeconds >= CostStart && Event.PlatformSeconds < CostStart + SprintTapCompare::TotalSeconds;
		};
		InputCsv = InputDiagnostics(Owner.FilterByPredicate(InObservation), Server.FilterByPredicate(InObservation));
	}
	else { InputCsv = InputDiagnostics(Owner, Server); }
	return DiagnosticCsv(Output, TEXT("move_timeline.csv"), Timeline)
		&& DiagnosticCsv(Output, TEXT("correction_episodes.csv"), Corrections)
		&& DiagnosticCsv(Output, TEXT("input_windows.csv"), InputCsv)
		&& DiagnosticCsv(Output, TEXT("rpc_attempts.csv"), RpcAttempts(Source, Output, Owner))
		&& DiagnosticCsv(Output, TEXT("diagnostic_coverage.csv"), Loads);
}

bool SprintTrialReport::WriteSummary(const FString& Directory, const FJsonObject& Manifest, FString& Message)
{
	const auto Owner = LoadEvents(FPaths::Combine(Directory, TEXT("owner/events.csv")));
	const auto Server = LoadEvents(FPaths::Combine(Directory, TEXT("server/events.csv")));
	const auto Observer = LoadEvents(FPaths::Combine(Directory, TEXT("observer/events.csv")));
	const bool bMatrix = Manifest.HasField(TEXT("MatrixId"));
	const bool bCmcWalk = Manifest.GetStringField(TEXT("Variant")) == TEXT("CmcWalk");
	FSummary Summary(Manifest);
	Summary.Add(TEXT("Outcome"), FString(TEXT("Completed")));

	TMap<FString, const FTrialEvent*> PredictedMoves;
	TMap<FString, int32> WindowByMove;
	TArray<FTransitionWindow> Windows;
	TArray<TPair<const FTrialEvent*, const FTrialEvent*>> OwnerSprintWindows;
	FTransitionStats TransitionStats, PressStats, ReleaseStats;
	bool bPreviousIntent = false;
	TMap<int32, FVector2D> MoveRanges;
	TArray<const FTrialEvent*> Transitions;
	TArray<double> OwnerSprintSpeeds;
	TOptional<FVector> PreviousSprintPosition;
	double OwnerDistance = 0.;
	bool bOwnerSprintCap = false;
	bool bOwnerWalk = false;
	double Start = -1., End = 0.;
	for (const auto& Event : Owner)
	{
		if (Event.Name == TEXT("Input") && (Event.Phase == 1 || Event.Phase == 2))
		{
			Transitions.Add(&Event);
		}
		else if (Event.Name == TEXT("OwnerMove"))
		{
			const FString Key = MoveKey(Event);
			PredictedMoves.Add(Key, &Event);
			const bool bIntent = Event.Value != 0.;
			if (bIntent != bPreviousIntent)
			{
				Windows.Add({&Event, bIntent});
				if (bIntent) { OwnerSprintWindows.Emplace(&Event, nullptr); }
				else if (!OwnerSprintWindows.IsEmpty()) { OwnerSprintWindows.Last().Value = &Event; }
				bPreviousIntent = bIntent;
			}
			if (!Windows.IsEmpty())
			{
				FTransitionWindow& Window = Windows.Last();
				const double Delta = FCString::Atod(*Event.Time) - FCString::Atod(*Window.FirstMove->Time);
				if (Window.FirstMove->Epoch == Event.Epoch && Delta >= 0. && Delta < .1)
				{
					WindowByMove.Add(Key, Windows.Num() - 1);
					++Window.OwnerMoves;
				}
			}
			const double Time = FCString::Atod(*Event.Time);
			MoveRanges.FindOrAdd(Event.Epoch, FVector2D(Time, Time)).Y = Time;
			if (Start < 0.) { Start = Event.WorldSeconds; }
			End = Event.WorldSeconds;
			bOwnerWalk |= Event.Phase == 0 && Event.Speed > 1. && Event.MaxSpeed == USprintTrialPolicy::WalkSpeed;
			if (!bCmcWalk && Event.Phase == 1)
			{
				bOwnerSprintCap |= Event.MaxSpeed == USprintTrialPolicy::RunSpeed;
				OwnerSprintSpeeds.Add(Event.Speed);
				if (PreviousSprintPosition)
				{
					OwnerDistance += FVector::Dist(PreviousSprintPosition.GetValue(), Event.Position);
				}
				PreviousSprintPosition = Event.Position;
			}
		}
	}

	TArray<double> RemoteIntervals, RemoteOffsets;
	double LastRemote = -1.;
	for (const auto& Event : Observer)
	{
		if (Event.Name == TEXT("RemoteMovement"))
		{
			if (LastRemote >= 0.) { RemoteIntervals.Add((Event.WorldSeconds - LastRemote) * 1000.); }
			LastRemote = Event.WorldSeconds;
		}
		else if (Event.Name == TEXT("RemoteSample"))
		{
			RemoteOffsets.Add(Event.MeshOffset);
		}
	}
	const bool bServerWalk = Server.ContainsByPredicate([](const FTrialEvent& Event)
	{
		return Event.Name == TEXT("ServerCheck") && Event.Speed > 1. && Event.MaxSpeed == USprintTrialPolicy::WalkSpeed;
	});
	const bool bTapSweep = Manifest.GetStringField(TEXT("Scenario")) == TEXT("TapSweep");
	if ((bCmcWalk ? (!bOwnerWalk || !bServerWalk) : (!bTapSweep && !bOwnerSprintCap)) || LastRemote < 0. || Server.IsEmpty())
	{
		Message = TEXT("Expected owner/server movement, observer replication or server capture was missing.");
		return false;
	}
	Summary.Add(TEXT("OwnerSprintPeakCmPerSec"), Percentile(OwnerSprintSpeeds, 1.));
	Summary.Add(TEXT("OwnerSprintDistanceCm"), OwnerDistance);
	Summary.Add(TEXT("ObserverUpdateP95Ms"), Percentile(RemoteIntervals));
	Summary.Add(TEXT("ObserverMeshOffsetP95Cm"), Percentile(RemoteOffsets));

	auto InWindow = [&MoveRanges](const FTrialEvent& Event)
	{
		const auto* Range = MoveRanges.Find(Event.Epoch);
		const double Time = FCString::Atod(*Event.Time);
		return Range && Time >= Range->X && Time <= Range->Y;
	};
	PreviousSprintPosition.Reset();
	TArray<double> Errors, TransitionErrors, SprintErrors, ServerSprintSpeeds;
	double ServerDistance = 0.;
	int32 Matched = 0;
	bool bServerSprintCap = false;
	bool bHasAppliedMoves = false, bPreviousServerSprint = false;
	int32 ServerSprintSegments = 0;
	double ServerAppliedDistance = 0.;
	TSet<int32> ReproducedWindows;
	TSet<FString> MatchedKeys;
	for (const auto& Event : Server)
	{
		if (Event.Name == TEXT("OwnerPingMs") && Event.Value >= 0.)
		{
			Summary.Add(TEXT("OwnerPingMs"), Event.Value);
		}
		if (Event.Name == TEXT("ServerAppliedMove") && InWindow(Event))
		{
			bHasAppliedMoves = true;
			const bool bSprint = FMath::IsNearlyEqual(Event.MaxSpeed, double(USprintTrialPolicy::RunSpeed));
			ServerSprintSegments += bSprint && !bPreviousServerSprint;
			bPreviousServerSprint = bSprint;
			if (bSprint)
			{
				ServerAppliedDistance += Event.Value;
				const double Time = FCString::Atod(*Event.Time);
				for (int32 Index = 0; Index < OwnerSprintWindows.Num(); ++Index)
				{
					const auto& Window = OwnerSprintWindows[Index];
					if (Event.Epoch == Window.Key->Epoch && Time >= FCString::Atod(*Window.Key->Time)
						&& (!Window.Value || Window.Value->Epoch != Event.Epoch || Time < FCString::Atod(*Window.Value->Time)))
					{
						ReproducedWindows.Add(Index);
					}
				}
			}
		}
		if (Event.Name != TEXT("ServerCheck") || !InWindow(Event))
		{
			continue;
		}
		const double Error = FVector::Dist(Event.Position, Event.Other);
		Errors.Add(Error);
		bServerSprintCap |= Event.MaxSpeed == USprintTrialPolicy::RunSpeed;
		const FString Key = MoveKey(Event);
		if (const FTrialEvent* const* Predicted = PredictedMoves.Find(Key); Predicted && !MatchedKeys.Contains(Key))
		{
			MatchedKeys.Add(Key);
			++Matched;
			if (const int32* WindowIndex = WindowByMove.Find(Key))
			{
				FTransitionWindow& Window = Windows[*WindowIndex];
				++Window.MatchedMoves;
				FTransitionStats& Edge = Window.bPress ? PressStats : ReleaseStats;
				for (FTransitionStats* Stats : {&TransitionStats, &Edge})
				{
					Stats->Errors.Add(Error);
					++Stats->Matched;
					Stats->CapMismatches += !FMath::IsNearlyEqual((*Predicted)->MaxSpeed, Event.MaxSpeed);
				}
			}
			if ((*Predicted)->Phase == 1)
			{
				SprintErrors.Add(Error);
				ServerSprintSpeeds.Add(Event.Speed);
				if (PreviousSprintPosition) { ServerDistance += FVector::Dist(PreviousSprintPosition.GetValue(), Event.Position); }
				PreviousSprintPosition = Event.Position;
			}
		}
		for (const FTrialEvent* Transition : Transitions)
		{
			const double Delta = FCString::Atod(*Event.Time) - FCString::Atod(*Transition->Time);
			if (Transition->Epoch == Event.Epoch && Delta > 0. && Delta <= .5)
			{
				TransitionErrors.Add(Error);
				break;
			}
		}
	}
	const bool bReachedSpeed = ServerSprintSpeeds.ContainsByPredicate([](double Speed) { return Speed >= USprintTrialPolicy::RunSpeed - 1.; });
	if (Errors.IsEmpty() || (!bMatrix && (!bServerSprintCap ||
		(Manifest.GetStringField(TEXT("Scenario")) != TEXT("Toggle") && !bReachedSpeed))))
	{
		Message = TEXT("Server samples or sprint speed validation failed.");
		return false;
	}
	int32 Corrections = 0;
	double VideoCorrections = 0.;
	const bool bVideo = Manifest.TryGetNumberField(TEXT("VideoOwnerCorrections"), VideoCorrections);
	TArray<double> ReplayMs, Reconciliation;
	for (const auto& Event : Owner)
	{
		if (Event.Name == TEXT("OwnerCorrection") && (bVideo || InWindow(Event))) { ++Corrections; }
		if (!InWindow(Event)) { continue; }
		if (Event.Name == TEXT("OwnerReplay")) { ReplayMs.Add(Event.Value); }
		if (Event.Name == TEXT("OwnerReplay") || Event.Name == TEXT("OwnerReconciled"))
		{
			Reconciliation.Add(FVector::Dist(Event.Position, Event.Other));
		}
	}
	if (bVideo && Corrections != VideoCorrections)
	{
		Message = TEXT("Video HUD correction count does not match recorded owner correction receipts.");
		return false;
	}
	const FString P95 = Percentile(Errors);
	Summary.Add(TEXT("Samples"), Errors.Num());
	Summary.Add(TEXT("MatchedSamples"), Matched);
	Summary.Add(TEXT("ErrorMedianCm"), Percentile(Errors, .5));
	Summary.Add(TEXT("ErrorP95Cm"), P95);
	Summary.Add(TEXT("ErrorMaxCm"), Percentile(Errors, 1.));
	Summary.Add(TEXT("TransitionP95Cm"), Percentile(TransitionErrors));
	Summary.Add(TEXT("OwnerPredictedMoves"), PredictedMoves.Num());
	Summary.Add(TEXT("UnmatchedOwnerMoves"), PredictedMoves.Num() - Matched);
	Summary.Add(TEXT("UnmatchedServerChecks"), Errors.Num() - Matched);
	Summary.Add(TEXT("ServerAppliedSprintCap"), bServerSprintCap ? 1. : 0.);
	for (const FTransitionWindow& Window : Windows)
	{
		FTransitionStats& Edge = Window.bPress ? PressStats : ReleaseStats;
		for (FTransitionStats* Stats : {&TransitionStats, &Edge})
		{
			Stats->Moves += Window.OwnerMoves;
			++Stats->Transitions;
			Stats->MissingTransitions += Window.MatchedMoves == 0;
		}
	}
	const auto AddTransitionStats = [&Summary](const TCHAR* Prefix, const FTransitionStats& Stats)
	{
		const FString Field(Prefix);
		Summary.Add(*(Field + TEXT("P95Cm")), Percentile(Stats.Errors));
		Summary.Add(*(Field + TEXT("Count")), Stats.Transitions);
		Summary.Add(*(Field + TEXT("UnmatchedCount")), Stats.MissingTransitions);
		Summary.Add(*(Field + TEXT("OwnerMoves")), Stats.Moves);
		Summary.Add(*(Field + TEXT("MatchedMoves")), Stats.Matched);
		Summary.Add(*(Field + TEXT("UnmatchedMoves")), Stats.Moves - Stats.Matched);
		Summary.Add(*(Field + TEXT("CapMismatches")), Stats.CapMismatches);
		Summary.Add(*(Field + TEXT("CapMismatchPct")), Stats.Matched
			? FString::Printf(TEXT("%.9g"), 100. * Stats.CapMismatches / Stats.Matched) : FString());
	};
	AddTransitionStats(TEXT("Transition100"), TransitionStats);
	AddTransitionStats(TEXT("Press100"), PressStats);
	AddTransitionStats(TEXT("Release100"), ReleaseStats);
	Summary.Add(TEXT("SprintP95Cm"), Percentile(SprintErrors));
	Summary.Add(TEXT("ServerSprintPeakCmPerSec"), Percentile(ServerSprintSpeeds, 1.));
	Summary.Add(TEXT("ServerSprintDistanceCm"), ServerDistance);
	if (bHasAppliedMoves)
	{
		Summary.Add(TEXT("OwnerSprintRequests"), OwnerSprintWindows.Num());
		Summary.Add(TEXT("ServerSprintSegments"), ServerSprintSegments);
		Summary.Add(TEXT("ServerAppliedSprintDistanceCm"), ServerAppliedDistance);
		Summary.Add(TEXT("OwnerSprintWindowsReproduced"), ReproducedWindows.Num());
		if (Manifest.GetStringField(TEXT("Scenario")) == TEXT("Tap"))
		{
			Summary.Add(TEXT("TapMissingInAppliedWindow"), OwnerSprintWindows.Num() - ReproducedWindows.Num());
		}
	}
	Summary.Add(TEXT("OwnerCorrections"), Corrections);
	const double CorrectionWindow = bVideo ? Manifest.GetNumberField(TEXT("VideoDurationSeconds")) : End - Start;
	if (CorrectionWindow > 0.) { Summary.Add(TEXT("OwnerCorrectionsPerMinute"), Corrections * 60. / CorrectionWindow); }
	Summary.Add(TEXT("OwnerReplayP95Ms"), Percentile(ReplayMs));
	Summary.Add(TEXT("OwnerReconciliationP95Cm"), Percentile(Reconciliation));
	Message = FString::Printf(TEXT("%d samples | p95 %.3f cm | %d corrections"), Errors.Num(), FCString::Atod(*P95), Corrections);

	TArray<FString> Network;
	if (!FFileHelper::LoadFileToStringArray(Network, *FPaths::Combine(Directory, TEXT("server/network.csv"))) || Network.Num() != 3)
	{
		Message = TEXT("Server network counters are missing.");
		return false;
	}
	for (int32 Index = 1; Index < Network.Num(); ++Index)
	{
		TArray<FString> Fields;
		Network[Index].ParseIntoArray(Fields, TEXT(","), false);
		if (Fields.Num() != 6 || FCString::Atod(*Fields[1]) <= 0.)
		{
			Message = TEXT("Server network counters are invalid.");
			return false;
		}
		const double Rate = (FCString::Atod(*Fields[2]) + FCString::Atod(*Fields[3])) / FCString::Atod(*Fields[1]);
		Summary.Add(Index == 1 ? TEXT("OwnerConnectionBytesPerSec") : TEXT("ObserverConnectionBytesPerSec"), Rate);
	}
	if (!Summary.Save(Directory))
	{
		Message = TEXT("Could not write summary.csv.");
		return false;
	}
	return true;
}

bool SprintTrialReport::WriteFailure(const FString& Directory, const FJsonObject& Manifest, const FString& Reason)
{
	FSummary Summary(Manifest);
	Summary.Add(TEXT("Outcome"), FString(TEXT("Failed")));
	Summary.Add(TEXT("ErrorP95Cm"), FString());
	Summary.Add(TEXT("Failure"), Reason);
	return Summary.Save(Directory);
}

namespace
{
	// OwnerCorrection can occur several times before one replay/reconciliation.
	struct FTapWindowStats
	{
		int32 Receipts = 0, Large = 0, Crossed = 0, Unfinished = 0;
		TArray<double> Distances;
		int32 Checks = 0, Matched = 0, Mismatches = 0;
	};

	int32 TapWindow(double Time, double Start)
	{
		if (Time < Start || Time >= Start + SprintTapCompare::TotalSeconds) { return INDEX_NONE; }
		return Time < Start + SprintTapCompare::MainSeconds ? 0 : 1;
	}

	FString TapNumber(const TOptional<double>& Value)
	{
		return Value.IsSet() ? DiagnosticNumber(*Value) : FString(TEXT("NA"));
	}

	void AddTapStats(FSummary& Summary, const FString& Prefix, const FTapWindowStats& Stats, double Seconds)
	{
		Summary.Add(*(Prefix + TEXT("OwnerCorrections")), Stats.Receipts);
		Summary.Add(*(Prefix + TEXT("GroupSamples")), Stats.Distances.Num());
		Summary.Add(*(Prefix + TEXT("LargeGroups")), Stats.Large);
		Summary.Add(*(Prefix + TEXT("LargeGroupsPerMinute")), Stats.Large * 60. / Seconds);
		Summary.Add(*(Prefix + TEXT("ReconciliationP95Cm")), Stats.Distances.IsEmpty() ? FString(TEXT("NA")) : Percentile(Stats.Distances));
		Summary.Add(*(Prefix + TEXT("CrossBoundaryGroups")), Stats.Crossed);
		Summary.Add(*(Prefix + TEXT("UnfinishedGroups")), Stats.Unfinished);
		Summary.Add(*(Prefix + TEXT("ServerChecks")), Stats.Checks);
		Summary.Add(*(Prefix + TEXT("MatchedChecks")), Stats.Matched);
		Summary.Add(*(Prefix + TEXT("UnmatchedChecks")), Stats.Checks - Stats.Matched);
		Summary.Add(*(Prefix + TEXT("UnmatchedCheckPct")), Stats.Checks
			? DiagnosticNumber(100. * (Stats.Checks - Stats.Matched) / Stats.Checks) : FString(TEXT("NA")));
		Summary.Add(*(Prefix + TEXT("CapMismatches")), Stats.Mismatches);
	}
}

bool SprintTapReport::FinishCell(const FString& Directory, const FJsonObject& Manifest, FString& OutCard)
{
	FSummary Summary;
	for (const TCHAR* Key : {TEXT("RunId"), TEXT("Environment"), TEXT("Network"), TEXT("Variant"), TEXT("ExecutableSha256"), TEXT("TrialBuild")})
	{
		FString Value;
		Manifest.TryGetStringField(Key, Value);
		Summary.Add(Key, Value);
	}
	Summary.Add(TEXT("Block"), Manifest.GetNumberField(TEXT("Block")));
	const auto Fail = [&](const FString& Reason)
	{
		OutCard = Reason;
		Summary.Add(TEXT("Status"), TEXT("Failed"));
		Summary.Add(TEXT("Reason"), Reason);
		if (!Summary.Save(Directory)) { OutCard += TEXT(" (could not write summary.csv)"); }
		return false;
	};
	double Start = 0.;
	if (!Manifest.TryGetNumberField(TEXT("OwnerInputStartPlatformSeconds"), Start) || !FMath::IsFinite(Start) || Start <= 0.)
	{
		return Fail(TEXT("Missing owner input start timestamp."));
	}
	const auto Owner = LoadEvents(FPaths::Combine(Directory, TEXT("owner/events.csv")));
	const auto Server = LoadEvents(FPaths::Combine(Directory, TEXT("server/events.csv")));
	const auto Observer = LoadEvents(FPaths::Combine(Directory, TEXT("observer/events.csv")));
	TArray<FString> Problems;
	for (const TCHAR* Role : {TEXT("owner"), TEXT("server"), TEXT("observer")})
	{
		const auto& Events = FCString::Strcmp(Role, TEXT("owner")) == 0 ? Owner :
			FCString::Strcmp(Role, TEXT("server")) == 0 ? Server : Observer;
		FString Dropped;
		if (FFileHelper::LoadFileToString(Dropped, *FPaths::Combine(Directory, Role, TEXT("profile_dropped.txt"))) && FCString::Atoi(*Dropped) > 0)
		{
			Problems.Add(FString::Printf(TEXT("%s capture dropped events"), Role));
		}
		int32 Frames[2] = {};
		double MaxInterval = 0.;
		for (const auto& Event : Events)
		{
			const int32 Window = TapWindow(Event.PlatformSeconds, Start);
			if (Event.Name != TEXT("TapFrame") || Window == INDEX_NONE || Event.Value <= 0.) { continue; }
			++Frames[Window];
			MaxInterval = FMath::Max(MaxInterval, Event.Value);
		}
		Summary.Add(*(FString(Role) + TEXT("PrimaryFrames")), Frames[0]);
		Summary.Add(*(FString(Role) + TEXT("TailFrames")), Frames[1]);
		Summary.Add(*(FString(Role) + TEXT("MaxFrameMs")), MaxInterval * 1000.);
		if (!Frames[0] || !Frames[1]) { Problems.Add(FString::Printf(TEXT("%s frame evidence missing"), Role)); }
		if (FCString::Strcmp(Role, TEXT("observer")) != 0 && MaxInterval > .125)
		{
			Problems.Add(FString::Printf(TEXT("%s frame exceeded 125 ms"), Role));
		}
	}

	if (!SprintTrialReport::WriteDiagnostics(Directory, Directory, &Manifest)) { return Fail(TEXT("Could not write raw movement diagnostics.")); }
	// Use the same event match (and row references) as the per-tap diagnostic CSV.
	TArray<FString> TapLines, Header, Fields;
	if (!FFileHelper::LoadFileToStringArray(TapLines, *FPaths::Combine(Directory, TEXT("input_windows.csv"))) || TapLines.Num() != 2)
	{
		return Fail(TEXT("Expected one planned tap in input_windows.csv."));
	}
	TapLines[0].ParseIntoArray(Header, TEXT(","), false);
	TapLines[1].ParseIntoArray(Fields, TEXT(","), false);
	const auto Field = [&](const TCHAR* Name) -> FString
	{
		const int32 Index = Header.IndexOfByKey(FString(Name));
		return Fields.IsValidIndex(Index) ? Fields[Index] : FString();
	};
	const auto OptionalField = [&](const TCHAR* Name) -> TOptional<double>
	{
		const FString Value = Field(Name);
		return Value.IsEmpty() ? TOptional<double>() : TOptional<double>(FCString::Atod(*Value));
	};
	const FString Outcome = Field(TEXT("Outcome"));
	const auto Release = OptionalField(TEXT("ReleaseErrorMs"));
	const auto Overlap = OptionalField(TEXT("OverlapMs"));
	const bool bComplete = Outcome == TEXT("Overlap") && Release.IsSet() && Overlap.Get(0.) > 0.;
	if (Field(TEXT("PlannedPressRow")).IsEmpty() || Field(TEXT("PlannedReleaseRow")).IsEmpty()
		|| !FMath::IsNearlyEqual(OptionalField(TEXT("PlannedHeldMs")).Get(0.), 100., .01))
	{
		Problems.Add(TEXT("Planned press/release evidence does not match the 100 ms schedule"));
	}
	Summary.Add(TEXT("PlannedTaps"), 1.);
	Summary.Add(TEXT("TapOutcome"), Outcome);
	Summary.Add(TEXT("TapComplete"), int32(bComplete));
	for (const TCHAR* Name : {TEXT("OwnerHeldMs"), TEXT("ServerAppliedHeldMs"), TEXT("OverlapMs"), TEXT("StartErrorMs"), TEXT("ReleaseErrorMs")})
	{
		Summary.Add(Name, TapNumber(OptionalField(Name)));
	}
	Summary.Add(TEXT("AbsReleaseErrorMs"), Release.IsSet() ? DiagnosticNumber(FMath::Abs(*Release)) : FString(TEXT("NA")));
	Summary.Add(TEXT("ReleaseMissing"), int32(!Release.IsSet()));
	const int32 ServerReleaseIndex = FCString::Atoi(*Field(TEXT("ServerReleaseMoveRow"))) - 2;
	const int32 ReleaseWindow = Server.IsValidIndex(ServerReleaseIndex) ? TapWindow(Server[ServerReleaseIndex].PlatformSeconds, Start) : INDEX_NONE;
	Summary.Add(TEXT("ServerReleaseWindow"), ReleaseWindow == 0 ? TEXT("Primary") : ReleaseWindow == 1 ? TEXT("Tail") : TEXT("Unobserved"));

	FTapWindowStats Stats[2];
	TMap<FString, double> OwnerCaps, ServerCaps;
	for (const auto& Event : Owner)
	{
		if (Event.Name == TEXT("OwnerAppliedMove")) { OwnerCaps.Add(MoveKey(Event), Event.Cap()); }
	}
	for (const auto& Event : Server)
	{
		if (Event.Name == TEXT("ServerAppliedMove")) { ServerCaps.Add(MoveKey(Event), Event.Cap()); }
	}
	for (const auto& Event : Server)
	{
		const int32 Window = TapWindow(Event.PlatformSeconds, Start);
		if (Window == INDEX_NONE || Event.Name != TEXT("ServerCheck")) { continue; }
		auto& Current = Stats[Window];
		++Current.Checks;
		const FString Key = MoveKey(Event);
		const double* Predicted = OwnerCaps.Find(Key);
		const double* Applied = ServerCaps.Find(Key);
		if (Predicted && Applied)
		{
			++Current.Matched;
			Current.Mismatches += !FMath::IsNearlyEqual(*Predicted, *Applied);
		}
	}
	if (!Stats[0].Matched) { Problems.Add(TEXT("No matched owner/server checks in primary window")); }

	FString Groups = TEXT("GroupId,Window,FirstOwnerReceiptRow,LastOwnerReceiptRow,Receipts,OwnerReplayRow,FirstReceiptSeconds,ReplaySeconds,DisplacementCm,Large,CrossedBoundary,Status\n");
	const FTrialEvent* FirstReceipt = nullptr;
	const FTrialEvent* LastReceipt = nullptr;
	int32 Receipts = 0, GroupId = 0;
	const auto EndGroup = [&](const FTrialEvent* Replay)
	{
		if (!FirstReceipt) { return; }
		const int32 Window = TapWindow(FirstReceipt->PlatformSeconds, Start);
		if (Window != INDEX_NONE)
		{
			auto& Current = Stats[Window];
			const bool bMeasured = Replay && Replay->PlatformSeconds < Start + SprintTapCompare::TotalSeconds;
			TOptional<double> Size;
			if (bMeasured)
			{
				Size = FVector::Dist(Replay->Position, Replay->Other);
				Current.Distances.Add(*Size);
				Current.Large += *Size >= SprintTapCompare::LargeCm;
			}
			else { ++Current.Unfinished; }
			const bool bCrossed = Replay && TapWindow(Replay->PlatformSeconds, Start) != Window;
			Current.Crossed += bCrossed;
			Groups += FString::Join(TArray<FString>{LexToString(++GroupId), Window == 0 ? TEXT("Primary") : TEXT("Tail"),
				LexToString(FirstReceipt->RawRow), LexToString(LastReceipt->RawRow), LexToString(Receipts),
				Replay ? LexToString(Replay->RawRow) : FString(), DiagnosticNumber(FirstReceipt->PlatformSeconds - Start),
				Replay ? DiagnosticNumber(Replay->PlatformSeconds - Start) : FString(), TapNumber(Size),
				Size.IsSet() ? LexToString(int32(*Size >= SprintTapCompare::LargeCm)) : FString(TEXT("NA")),
				LexToString(int32(bCrossed)), bMeasured ? TEXT("Measured") : TEXT("Unfinished")}, TEXT(",")) + TEXT("\n");
		}
		FirstReceipt = LastReceipt = nullptr;
		Receipts = 0;
	};
	for (const auto& Event : Owner)
	{
		if (Event.Name == TEXT("OwnerCorrection"))
		{
			const int32 Window = TapWindow(Event.PlatformSeconds, Start);
			if (Window != INDEX_NONE) { ++Stats[Window].Receipts; }
			if (!FirstReceipt) { FirstReceipt = &Event; }
			LastReceipt = &Event;
			++Receipts;
		}
		else if (Event.Name == TEXT("OwnerReplay") || Event.Name == TEXT("OwnerReconciled")) { EndGroup(&Event); }
	}
	EndGroup(nullptr);
	if (!DiagnosticCsv(Directory, TEXT("reconciliation_groups.csv"), Groups)) { return Fail(TEXT("Could not save reconciliation groups.")); }
	AddTapStats(Summary, TEXT("Primary"), Stats[0], SprintTapCompare::MainSeconds);
	AddTapStats(Summary, TEXT("Tail"), Stats[1], SprintTapCompare::TotalSeconds - SprintTapCompare::MainSeconds);
	if (Stats[0].Unfinished) { Problems.Add(TEXT("Primary receipt has no reconciliation within the observation period")); }

	TOptional<double> LastUpdate;
	TOptional<FVector> LastMesh;
	TArray<double> UpdateGaps;
	double ReverseCm = 0.;
	for (const auto& Event : Observer)
	{
		if (TapWindow(Event.PlatformSeconds, Start) != 0) { continue; }
		if (Event.Name == TEXT("RemoteMovement"))
		{
			if (LastUpdate.IsSet()) { UpdateGaps.Add((Event.PlatformSeconds - *LastUpdate) * 1000.); }
			LastUpdate = Event.PlatformSeconds;
		}
		if (Event.Name == TEXT("TapFrame"))
		{
			if (LastMesh.IsSet()) { ReverseCm += FMath::Max(0., -FVector::DotProduct(Event.Other - *LastMesh, SprintTapCompare::Heading().Vector())); }
			LastMesh = Event.Other;
		}
	}
	Summary.Add(TEXT("ObserverUpdateGapSamples"), UpdateGaps.Num());
	Summary.Add(TEXT("ObserverUpdateGapP95Ms"), UpdateGaps.IsEmpty() ? FString(TEXT("NA")) : Percentile(UpdateGaps));
	Summary.Add(TEXT("ObserverReverseMeshCm"), ReverseCm);
	if (!Problems.IsEmpty()) { return Fail(FString::Join(Problems, TEXT("; "))); }
	Summary.Add(TEXT("Status"), TEXT("Completed"));
	if (!Summary.Save(Directory)) { OutCard = TEXT("Could not save cell summary."); return false; }
	OutCard = FString::Printf(TEXT("Tap %s | held owner %s / server %s ms | release %s ms | owner corrections %d | large groups %d | tail %d/%d"),
		*Outcome, *TapNumber(OptionalField(TEXT("OwnerHeldMs"))), *TapNumber(OptionalField(TEXT("ServerAppliedHeldMs"))), *TapNumber(Release),
		Stats[0].Receipts, Stats[0].Large, Stats[1].Receipts, Stats[1].Large);
	return true;
}
