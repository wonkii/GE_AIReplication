#include "SprintTapReport.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"
#include "Research/SharpMovement/Measurement/SharpRecordingFiles.h"

namespace
{
	using FRecord = TMap<FString, FString>;
	const TArray<FString> PlanColumns = {TEXT("Block"), TEXT("Order"), TEXT("Profile"), TEXT("Variant")};
	const TArray<FString> AttemptColumns = {TEXT("Block"), TEXT("Order"), TEXT("Profile"), TEXT("Variant"),
		TEXT("AttemptId"), TEXT("Directory"), TEXT("Status"), TEXT("Reason")};

	bool SaveCsv(const FString& Root, const TCHAR* Name, const FString& Contents)
	{
		const FString Path = FPaths::Combine(Root, Name);
		const FString Temp = Path + TEXT(".tmp");
		return FFileHelper::SaveStringToFile(Contents, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
			&& IFileManager::Get().Move(*Path, *Temp, true);
	}

	bool ReadCsv(const FString& Path, TArray<FRecord>& Out)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) { return false; }
		FCsvParser Parser(MoveTemp(Text));
		const auto& Rows = Parser.GetRows();
		if (Rows.IsEmpty()) { return false; }
		for (int32 Index = 1; Index < Rows.Num(); ++Index)
		{
			const auto& Cells = Rows[Index];
			if (Cells.Num() != Rows[0].Num()) { return false; }
			auto& Record = Out.AddDefaulted_GetRef();
			for (int32 Col = 0; Col < Cells.Num(); ++Col) { Record.Add(Rows[0][Col], Cells[Col]); }
		}
		return true;
	}

	FString CsvRow(const TArray<FString>& Values)
	{
		TArray<FString> Encoded;
		for (const auto& Value : Values) { Encoded.Add(FSharpRecordingFiles::Csv(Value)); }
		return FString::Join(Encoded, TEXT(",")) + TEXT("\n");
	}

	FString CsvTable(const TArray<FString>& Columns, const TArray<FRecord>& Records)
	{
		FString Table = CsvRow(Columns);
		for (const auto& Record : Records)
		{
			TArray<FString> Values;
			for (const auto& Col : Columns) { Values.Add(Record.FindRef(Col)); }
			Table += CsvRow(Values);
		}
		return Table;
	}

	FRecord PlanRecord(const SprintTapCompare::FCell& Cell)
	{
		return {{TEXT("Block"), LexToString(Cell.Block)}, {TEXT("Order"), LexToString(Cell.Order)},
			{TEXT("Profile"), Cell.Profile}, {TEXT("Variant"), Cell.Variant}};
	}

	FString CellKey(const FString& Block, const FString& Profile, const FString& Variant)
	{
		return Block + TEXT("/") + Profile + TEXT("/") + Variant;
	}

	FString Number(double Value) { return FString::Printf(TEXT("%.9g"), Value); }

	TOptional<double> Metric(const FRecord* Row, const TCHAR* Name)
	{
		const FString* Text = Row ? Row->Find(Name) : nullptr;
		if (!Text || Text->IsEmpty() || *Text == TEXT("NA")) { return {}; }
		double NumberValue;
		if (LexTryParseString(NumberValue, **Text) && FMath::IsFinite(NumberValue)) { return NumberValue; }
		return {};
	}

	// Reconstruct from durable, terminal attempts. A retry never contributes twice to a block.
	bool Compare(const FString& Root, const TArray<FRecord>& Plan, const TArray<FRecord>& Attempts)
	{
		TMap<FString, FRecord> Completed;
		for (const auto& Attempt : Attempts)
		{
			if (Attempt.FindRef(TEXT("Status")) != TEXT("Completed")) { continue; }
			const FString Key = CellKey(Attempt.FindRef(TEXT("Block")), Attempt.FindRef(TEXT("Profile")), Attempt.FindRef(TEXT("Variant")));
			if (Completed.Contains(Key)) { continue; }
			TArray<FRecord> Summary;
			const FString Path = FPaths::Combine(Root, Attempt.FindRef(TEXT("Directory")), TEXT("summary.csv"));
			if (!ReadCsv(Path, Summary) || Summary.Num() != 1 || Summary[0].FindRef(TEXT("Status")) != TEXT("Completed")) { return false; }
			Completed.Add(Key, MoveTemp(Summary[0]));
		}
		TArray<FString> Blocks, Profiles, Variants;
		for (const auto& Cell : Plan)
		{
			Blocks.AddUnique(Cell.FindRef(TEXT("Block")));
			Profiles.AddUnique(Cell.FindRef(TEXT("Profile")));
			Variants.AddUnique(Cell.FindRef(TEXT("Variant")));
		}
		FString Csv = TEXT("RowType,ReferenceProfile,CandidateProfile,ReferenceVariant,CandidateVariant,Metric,Block,Reference,Candidate,CandidateMinusReference,ValidPairs,PlannedPairs,MedianDelta,MinDelta,MaxDelta,OutcomeCount,ValidTaps,PlannedTaps,RateOfValidTaps\n");
		const auto Pair = [&](const FString& RefProfile, const FString& TestProfile, const FString& RefVariant, const FString& TestVariant)
		{
			for (const TCHAR* Name : {TEXT("TapComplete"), TEXT("ReleaseMissing"), TEXT("ReleaseErrorMs"), TEXT("AbsReleaseErrorMs"),
				TEXT("PrimaryLargeGroups"), TEXT("PrimaryLargeGroupsPerMinute"), TEXT("PrimaryReconciliationP95Cm"), TEXT("PrimaryGroupSamples")})
			{
				TArray<double> Differences;
				for (const auto& Block : Blocks)
				{
					const auto* Reference = Completed.Find(CellKey(Block, RefProfile, RefVariant));
					const auto* Candidate = Completed.Find(CellKey(Block, TestProfile, TestVariant));
					const bool bSameBuild = Reference && Candidate &&
						Reference->FindRef(TEXT("Environment")) == Candidate->FindRef(TEXT("Environment")) &&
						Reference->FindRef(TEXT("ExecutableSha256")) == Candidate->FindRef(TEXT("ExecutableSha256")) &&
						Reference->FindRef(TEXT("TrialBuild")) == Candidate->FindRef(TEXT("TrialBuild"));
					const auto A = Metric(Reference, Name);
					const auto B = Metric(Candidate, Name);
					const bool bPaired = bSameBuild && A.IsSet() && B.IsSet();
					if (bPaired) { Differences.Add(*B - *A); }
					Csv += CsvRow({TEXT("Block"), RefProfile, TestProfile, RefVariant, TestVariant, Name, Block,
						A.IsSet() ? Number(*A) : FString(TEXT("NA")), B.IsSet() ? Number(*B) : FString(TEXT("NA")),
						bPaired ? Number(Differences.Last()) : FString(TEXT("NA")), LexToString(int32(bPaired)), TEXT("1"), TEXT(""), TEXT(""), TEXT(""),
						TEXT(""), TEXT(""), TEXT(""), TEXT("")});
				}
				Differences.Sort();
				const int32 N = Differences.Num();
				Csv += CsvRow({TEXT("Summary"), RefProfile, TestProfile, RefVariant, TestVariant, Name, TEXT(""), TEXT(""), TEXT(""), TEXT(""),
					LexToString(N), LexToString(Blocks.Num()), N ? Number((Differences[(N - 1) / 2] + Differences[N / 2]) / 2.) : FString(TEXT("NA")),
					N ? Number(Differences[0]) : FString(TEXT("NA")), N ? Number(Differences.Last()) : FString(TEXT("NA")),
					TEXT(""), TEXT(""), TEXT(""), TEXT("")});
			}
		};
		for (const auto& Profile : Profiles)
		{
			for (const auto& Candidate : Variants)
			{
				int32 Valid = 0, Reproduced = 0;
				TMap<FString, int32> Counts;
				for (const auto& Block : Blocks)
				{
					if (const FRecord* Row = Completed.Find(CellKey(Block, Profile, Candidate)))
					{
						++Valid;
						Counts.FindOrAdd(Row->FindRef(TEXT("TapOutcome")))++;
						Reproduced += FCString::Atoi(*Row->FindRef(TEXT("TapComplete")));
					}
				}
				Counts.Add(TEXT("TapComplete"), Reproduced);
				for (const TCHAR* Outcome : {TEXT("TapComplete"), TEXT("Overlap"), TEXT("NoSavedPress"), TEXT("NoServerSprint"),
					TEXT("Delayed"), TEXT("ReleaseUnobserved"), TEXT("Split"), TEXT("Merged")})
				{
					const int32 Count = Counts.FindRef(Outcome);
					Csv += CsvRow({TEXT("TapOutcome"), TEXT(""), Profile, TEXT(""), Candidate, Outcome, TEXT(""), TEXT(""), TEXT(""), TEXT(""),
						TEXT(""), TEXT(""), TEXT(""), TEXT(""), TEXT(""), LexToString(Count), LexToString(Valid), LexToString(Blocks.Num()),
						Valid ? Number(double(Count) / Valid) : FString(TEXT("NA"))});
				}
				if (Candidate != TEXT("SeparateRpc")) { Pair(Profile, Profile, TEXT("SeparateRpc"), Candidate); }
			}
		}
		for (const auto& Variant : Variants)
		{
			Pair(TEXT("Fixed150"), TEXT("Jitter200Loss0"), Variant, Variant);
			Pair(TEXT("Jitter200Loss0"), TEXT("Jitter200Loss10"), Variant, Variant);
		}
		return SaveCsv(Root, TEXT("comparison.csv"), Csv);
	}
}

bool SprintTapReport::BeginBatch(const FString& Root, const TArray<SprintTapCompare::FCell>& Plan)
{
	if (Plan.IsEmpty() || IFileManager::Get().FileExists(*FPaths::Combine(Root, TEXT("attempts.csv")))) { return false; }
	TArray<FRecord> Rows;
	for (const auto& Cell : Plan) { Rows.Add(PlanRecord(Cell)); }
	return SaveCsv(Root, TEXT("plan.csv"), CsvTable(PlanColumns, Rows))
		&& SaveCsv(Root, TEXT("attempts.csv"), CsvRow(AttemptColumns))
		&& Compare(Root, Rows, {});
}

bool SprintTapReport::Attempt(const FString& Root, const SprintTapCompare::FCell& Cell, const FString& AttemptId,
	const FString& Directory, const FString& Status, const FString& Reason)
{
	if (AttemptId.IsEmpty() || !(Status == TEXT("Running") || Status == TEXT("Completed") || Status == TEXT("Failed") || Status == TEXT("Cancelled")))
	{
		return false;
	}
	TArray<FRecord> Attempts, Plan;
	if (!ReadCsv(FPaths::Combine(Root, TEXT("attempts.csv")), Attempts) || !ReadCsv(FPaths::Combine(Root, TEXT("plan.csv")), Plan)) { return false; }
	FRecord Row = PlanRecord(Cell);
	if (!Plan.ContainsByPredicate([&](const FRecord& Planned) { return Planned.OrderIndependentCompareEqual(Row); })) { return false; }
	FString Path = FPaths::ConvertRelativePathToFull(Directory);
	FString Base = FPaths::ConvertRelativePathToFull(Root);
	if (!Base.EndsWith(TEXT("/"))) { Base += TEXT("/"); }
	if (!FPaths::MakePathRelativeTo(Path, *Base)) { return false; }
	Row.Add(TEXT("AttemptId"), AttemptId);
	Row.Add(TEXT("Directory"), Path);
	Row.Add(TEXT("Status"), Status);
	Row.Add(TEXT("Reason"), Reason);
	const int32 Existing = Attempts.IndexOfByPredicate([&](const FRecord& R) { return R.FindRef(TEXT("AttemptId")) == AttemptId; });
	if (Existing == INDEX_NONE) { Attempts.Add(MoveTemp(Row)); }
	else
	{
		const auto& Previous = Attempts[Existing];
		if (Previous.FindRef(TEXT("Order")) != Row.FindRef(TEXT("Order")) || Previous.FindRef(TEXT("Directory")) != Path
			|| (Previous.FindRef(TEXT("Status")) != TEXT("Running") && Previous.FindRef(TEXT("Status")) != Status)) { return false; }
		Attempts[Existing] = MoveTemp(Row);
	}
	return SaveCsv(Root, TEXT("attempts.csv"), CsvTable(AttemptColumns, Attempts))
		&& (Status == TEXT("Running") || Compare(Root, Plan, Attempts));
}
