#include "Career/CareerTracker.h"
#include "Career/CareerCatalog.h"
#include "KiteSurfUnits.h"
#include "School/LessonCatalog.h"
#include "Tricks/TrickRecognition.h"
#include <limits>

// --- FCareerRunStats ---

void FCareerRunStats::Reset()
{
	const FCareerRunSettings Kept = Settings;
	*this = FCareerRunStats(Kept);
}

void FCareerRunStats::AddJump(const FJumpRecord& Record)
{
	++Jumps;
	if (Record.Outcome == EJumpOutcome::Crashed)
	{
		++Crashes;
		CleanRideM = 0.0f;
		// A crash ends the line.
		LineLength = 0;
		LineScore = 0.0f;
		LineRawScore = 0.0f;
		return;
	}
	++LandedJumps;

	const float HeightM = Record.ApexHeightCm / KiteUnits::CmPerM;
	HeightSumM += HeightM;
	AirtimeSumSeconds += Record.AirtimeSeconds;
	PeakHeightM = FMath::Max(PeakHeightM, HeightM);
	PeakAirtimeSeconds = FMath::Max(PeakAirtimeSeconds, Record.AirtimeSeconds);
	PeakDistanceM = FMath::Max(PeakDistanceM, Record.DistanceCm / KiteUnits::CmPerM);
	PeakClipScore = FMath::Max(PeakClipScore, Record.Score.Total);

	// Loops landed: every completed loop once, a megaloop MegaloopCount times.
	AirLoops += Record.CountCompletedLoops();
	for (const FTrickLoop& Loop : TrickRecognition::ClassifyLoops(Record.Loops))
	{
		if (Loop.Kind == ETrickLoopKind::Megaloop)
		{
			AirLoops += FMath::Max(Settings.MegaloopCount, 1) - 1;
		}
	}

	for (const FTrickGrab& Grab : Record.Grabs)
	{
		if (Grab.HoldSeconds >= Settings.GrabMinHoldSeconds)
		{
			Grabs.AddUnique(static_cast<int32>(Grab.Hand) * 256 + static_cast<int32>(Grab.Zone));
		}
	}

	// A hop under the metre is not a trick and neither joins a line nor ends one.
	if (Record.ApexHeightCm < Settings.MinJumpHeightCm)
	{
		return;
	}
	if (!Record.FamilyKey.IsEmpty())
	{
		TrickFamilies.AddUnique(Record.FamilyKey);
	}

	const bool bGoesOn = LineLength > 0 && Record.TakeoffTimeSeconds - LineLastLandingSeconds <= Settings.LineMaxGapSeconds;
	if (!bGoesOn)
	{
		LineLength = 0;
		LineRawScore = 0.0f;
	}
	++LineLength;
	LineRawScore += Record.Score.Total;
	LineScore = LineRawScore * (1.0f + Settings.LineBonusPerJump * (LineLength - 1));
	LineLastLandingSeconds = Record.LandingTimeSeconds;
	BestLineLength = FMath::Max(BestLineLength, LineLength);
	BestLineScore = FMath::Max(BestLineScore, LineScore);
}

void FCareerRunStats::AddWaterLoop(const FKiteLoopRecord& Loop)
{
	if (Loop.bCompleted && !Loop.bKiteCrashed)
	{
		++WaterLoops;
	}
}

void FCareerRunStats::AddSample(const FLessonSample& Sample)
{
	if (!bHasSample)
	{
		bHasSample = true;
		StartUpwindM = Sample.UpwindM;
		LastSampleSeconds = Sample.TimeSeconds;
	}
	const float Dt = FMath::Max(Sample.TimeSeconds - LastSampleSeconds, 0.0f);
	LastSampleSeconds = Sample.TimeSeconds;
	if (Sample.bFallen)
	{
		CleanRideM = 0.0f;
	}
	else if (Sample.BoardState == EBoardState::Planing)
	{
		CleanRideM += Sample.SpeedMS * Dt;
		BestCleanRideM = FMath::Max(BestCleanRideM, CleanRideM);
	}
	LatestUpwindM = Sample.UpwindM;
	PeakSpeedKnots = FMath::Max(PeakSpeedKnots, KiteUnits::CmSToKnots(Sample.SpeedMS * KiteUnits::CmPerM));
}

int32 FCareerRunStats::GetLiveLineLength(float NowSeconds) const
{
	return LineLength > 0 && NowSeconds - LineLastLandingSeconds <= Settings.LineMaxGapSeconds ? LineLength : 0;
}

// --- Goals ---

namespace
{
	const float CareerNoEvent = std::numeric_limits<float>::quiet_NaN();

	bool IsCareerFeatureReady(const FCareerGoal& Goal)
	{
		return Goal.RequiresFeature == ELessonFeature::None || LessonCatalog::IsFeatureBuilt(Goal.RequiresFeature);
	}

	bool IsCareerJumpAggregate(ECareerGoalType Type)
	{
		return Type == ECareerGoalType::JumpCount || Type == ECareerGoalType::JumpSum || Type == ECareerGoalType::JumpPeak;
	}
}

bool CareerGoals::IsJumpDriven(const FCareerGoal& Goal)
{
	return IsCareerJumpAggregate(Goal.Type)
		|| (Goal.Type == ECareerGoalType::Objective && LessonEval::GetMetricSource(Goal.Objective.Metric) == ELessonMetricSource::Jump);
}

bool CareerGoals::EvaluateAggregate(const FCareerGoal& Goal, const FCareerRunStats& Stats, const FCareerData& Data, float& OutValue, float& OutTarget)
{
	OutValue = 0.0f;
	OutTarget = Goal.Target;
	switch (Goal.Type)
	{
	case ECareerGoalType::ClipScore:      OutValue = Stats.PeakClipScore; break;
	case ECareerGoalType::SessionScore:   OutValue = Stats.SessionScore; break;
	case ECareerGoalType::DistinctTricks: OutValue = Stats.TrickFamilies.Num(); break;
	case ECareerGoalType::DistinctGrabs:  OutValue = Stats.Grabs.Num(); break;
	case ECareerGoalType::LineLength:     OutValue = Stats.BestLineLength; break;
	case ECareerGoalType::LineScore:      OutValue = Stats.BestLineScore; break;
	case ECareerGoalType::PeakSpeed:      OutValue = Stats.PeakSpeedKnots; break;
	case ECareerGoalType::UpwindNet:      OutValue = Stats.GetUpwindNetM(); break;
	case ECareerGoalType::RideDistance:   OutValue = Stats.BestCleanRideM; break;
	case ECareerGoalType::WaterLoops:     OutValue = Stats.WaterLoops; break;
	case ECareerGoalType::AirLoops:       OutValue = Stats.AirLoops; break;
	case ECareerGoalType::CourseMarks:    OutValue = Stats.CourseMarksPassed; break;
	case ECareerGoalType::JumpOvers:      OutValue = Stats.JumpsOver; break;
	case ECareerGoalType::CourseTime:
	{
		// Lower is better, and only a finished course has a time.
		OutValue = Stats.CourseSeconds;
		if (!Stats.bCourseFinished || !IsCareerFeatureReady(Goal))
		{
			return false;
		}
		if (!Goal.RivalRecord.IsNone())
		{
			const FCareerRivalRecord* Record = Data.FindRivalRecord(Goal.RivalRecord);
			OutTarget = Record ? Record->Value : 0.0f;
			return Record && OutValue < OutTarget;
		}
		return OutTarget > 0.0f && OutValue <= OutTarget;
	}
	default:
		return false;
	}
	if (!IsCareerFeatureReady(Goal))
	{
		return false;
	}
	if (!Goal.RivalRecord.IsNone())
	{
		// A record is beaten, not matched.
		const FCareerRivalRecord* Record = Data.FindRivalRecord(Goal.RivalRecord);
		if (!Record)
		{
			return false;
		}
		OutTarget = Record->Value;
		return OutValue > OutTarget;
	}
	return OutTarget > 0.0f && OutValue >= OutTarget;
}

// --- FCareerGoalTracker ---

void FCareerGoalTracker::Begin(const FCareerSessionDef& InSession, const FLessonTelemetry& Telemetry)
{
	Begin(InSession, Telemetry, CareerCatalog::Get());
}

void FCareerGoalTracker::Begin(const FCareerSessionDef& InSession, const FLessonTelemetry& Telemetry, const FCareerData& InData)
{
	Session = InSession;
	Data = &InData;
	Stats.Reset();
	NewlyMet.Reset();
	States.Reset();
	const FLessonProgress Start = Telemetry.IsEmpty() ? FLessonProgress() : LessonEval::BeginStep(Telemetry);
	for (const FCareerGoal& Goal : Session.Goals)
	{
		FCareerGoalState& State = States.AddDefaulted_GetRef();
		State.GoalId = Goal.Id;
		State.Objective = Start;
		if (Goal.Type != ECareerGoalType::Objective)
		{
			State.Target = Goal.Target;
		}
		else if (Goal.Objective.Count > 1)
		{
			State.Target = Goal.Objective.Count;
		}
		else if (Goal.Objective.Min > -UE_BIG_NUMBER)
		{
			State.Target = Goal.Objective.Min;
		}
	}
	bActive = true;
	if (!Telemetry.IsEmpty())
	{
		Stats.AddSample(Telemetry.Latest());
	}
	EvaluateAggregates();
	// Nothing is met by starting.
	NewlyMet.Reset();
	for (FCareerGoalState& State : States)
	{
		State.bMet = false;
	}
}

void FCareerGoalTracker::AddJump(const FJumpRecord& Record, const FLessonTelemetry& Telemetry)
{
	if (!bActive)
	{
		return;
	}
	Stats.AddJump(Record);
	const bool bCrashed = Record.Outcome == EJumpOutcome::Crashed;
	const FLessonJumpExtras Extras = bCrashed ? FLessonJumpExtras()
		: LessonEval::ExtrasFromSignature(TrickRecognition::SignatureFromJump(Record), Record.LandingCause);

	for (int32 I = 0; I < States.Num(); ++I)
	{
		const FCareerGoal& Goal = Session.Goals[I];
		FCareerGoalState& State = States[I];
		if (State.bMet || !CareerGoals::IsJumpDriven(Goal) || !IsCareerFeatureReady(Goal))
		{
			continue;
		}
		if (bCrashed)
		{
			// A jump goal is judged only at a landing; a crash breaks a streak.
			if (Goal.Type == ECareerGoalType::Objective && Goal.Objective.bInARow)
			{
				State.Objective.Count = 0;
				State.Value = 0.0f;
				State.Progress = 0.0f;
			}
			continue;
		}

		if (Goal.Type == ECareerGoalType::Objective)
		{
			const FObjectiveResult Result = LessonEval::EvaluateObjective(Goal.Objective, State.Objective, Telemetry, &Record, Extras);
			LessonEval::ApplyResult(State.Objective, Result);
			const int32 Needed = FMath::Max(Goal.Objective.Count, 1);
			if (Needed > 1)
			{
				State.Value = State.Objective.Count;
				State.Progress = FMath::Clamp(State.Value / Needed, 0.0f, 1.0f);
			}
			else
			{
				State.Value = Result.Value;
				State.Progress = Result.bPassed ? 1.0f : 0.0f;
			}
			if (Result.bPassed)
			{
				MarkMet(I);
			}
			continue;
		}

		float Value = 0.0f;
		const bool bQualifies = LessonEval::ReadMeasure(Goal.Objective.PrimaryMeasure(), Telemetry, &Record, Extras, CareerNoEvent, Value)
			&& Value >= Goal.Objective.Min && Value <= Goal.Objective.Max
			&& LessonEval::ConditionsHold(Goal.Objective.Conditions, Telemetry, &Record, Extras, Record.LandingTimeSeconds);
		if (bQualifies)
		{
			switch (Goal.Type)
			{
			case ECareerGoalType::JumpCount: State.Value += 1.0f; break;
			case ECareerGoalType::JumpSum:   State.Value += Value; break;
			default:                         State.Value = FMath::Max(State.Value, Value); break;
			}
		}
		State.Progress = Goal.Target > 0.0f ? FMath::Clamp(State.Value / Goal.Target, 0.0f, 1.0f) : 0.0f;
		if (Goal.Target > 0.0f && State.Value >= Goal.Target)
		{
			MarkMet(I);
		}
	}
	EvaluateAggregates();
}

void FCareerGoalTracker::AddWaterLoop(const FKiteLoopRecord& Loop)
{
	if (bActive)
	{
		Stats.AddWaterLoop(Loop);
		EvaluateAggregates();
	}
}

void FCareerGoalTracker::Update(const FLessonTelemetry& Telemetry)
{
	if (!bActive || Telemetry.IsEmpty())
	{
		return;
	}
	Stats.AddSample(Telemetry.Latest());
	for (int32 I = 0; I < States.Num(); ++I)
	{
		const FCareerGoal& Goal = Session.Goals[I];
		FCareerGoalState& State = States[I];
		if (State.bMet || Goal.Type != ECareerGoalType::Objective || CareerGoals::IsJumpDriven(Goal) || !IsCareerFeatureReady(Goal))
		{
			continue;
		}
		const FObjectiveResult Result = LessonEval::EvaluateObjective(Goal.Objective, State.Objective, Telemetry, nullptr);
		LessonEval::ApplyResult(State.Objective, Result);
		State.Value = Result.Value;
		State.Progress = Result.Progress;
		if (Result.bPassed)
		{
			MarkMet(I);
		}
	}
	EvaluateAggregates();
}

void FCareerGoalTracker::SetSessionScore(float Total)
{
	if (bActive)
	{
		Stats.SessionScore = FMath::Max(Total, 0.0f);
		EvaluateAggregates();
	}
}

void FCareerGoalTracker::SetCourse(const FCareerCourseRun& Course)
{
	if (!bActive)
	{
		return;
	}
	Stats.bOnCourse = true;
	Stats.CourseMarksPassed = Course.GetMarksPassed();
	Stats.bCourseFinished = Course.IsFinished();
	Stats.CourseSeconds = Course.GetCourseSeconds();
	Stats.JumpsOver = Course.GetJumpsOver();
	EvaluateAggregates();
}

TArray<FName> FCareerGoalTracker::TakeNewlyMet()
{
	TArray<FName> Result;
	for (const FCareerGoalState& State : States)
	{
		if (NewlyMet.Contains(State.GoalId))
		{
			Result.Add(State.GoalId);
		}
	}
	NewlyMet.Reset();
	return Result;
}

const FCareerGoalState* FCareerGoalTracker::FindState(FName GoalId) const
{
	return States.FindByPredicate([GoalId](const FCareerGoalState& S) { return S.GoalId == GoalId; });
}

bool FCareerGoalTracker::IsMet(FName GoalId) const
{
	const FCareerGoalState* State = FindState(GoalId);
	return State && State->bMet;
}

void FCareerGoalTracker::EvaluateAggregates()
{
	if (!Data)
	{
		return;
	}
	for (int32 I = 0; I < States.Num(); ++I)
	{
		const FCareerGoal& Goal = Session.Goals[I];
		FCareerGoalState& State = States[I];
		if (State.bMet || Goal.Type == ECareerGoalType::Objective || IsCareerJumpAggregate(Goal.Type))
		{
			continue;
		}
		float Value = 0.0f;
		float Target = 0.0f;
		const bool bMet = CareerGoals::EvaluateAggregate(Goal, Stats, *Data, Value, Target);
		State.Value = Value;
		State.Target = Target;
		State.Progress = Target > 0.0f ? FMath::Clamp(Value / Target, 0.0f, 1.0f) : 0.0f;
		if (bMet)
		{
			MarkMet(I);
		}
	}
}

void FCareerGoalTracker::MarkMet(int32 Index)
{
	FCareerGoalState& State = States[Index];
	if (!State.bMet)
	{
		State.bMet = true;
		State.Progress = 1.0f;
		NewlyMet.AddUnique(State.GoalId);
	}
}
