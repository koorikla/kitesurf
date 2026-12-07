#pragma once

#include "CoreMinimal.h"
#include "Career/CareerTypes.h"
#include "School/LessonEvaluator.h"
#include "School/LessonTelemetry.h"
#include "Tricks/JumpRecord.h"

/** Tunables of the per-run aggregates. Estimates (docs/story.md section 3). */
struct KITESURF_API FCareerRunSettings
{
	/** Jumps lower than this neither count as tricks nor join a line (cm): FBestThreeSettings::MinJumpHeightCm's metre. */
	float MinJumpHeightCm = 100.0f;
	/** A line goes on when the next jump takes off within this long of the last landing (s). */
	float LineMaxGapSeconds = 8.0f;
	/** Line score: the sum of the jumps' scores x (1 + this per jump after the first). */
	float LineBonusPerJump = 0.1f;
	/** A grab counts as a different grab when held at least this long (s): the trick scoring's GrabMinHoldSeconds. */
	float GrabMinHoldSeconds = 0.3f;
	/** A megaloop landed counts as this many loops ("megaloops counting double"). */
	int32 MegaloopCount = 2;
};

/**
 * The per-run aggregates of the career's goals (docs/story.md section 3): count, sum, peak,
 * distinct and line over the jump records the trick tracker produces, plus peak speed and net
 * upwind ground from telemetry samples and loops on the water from the kite's loop records. Pure:
 * no UObject, no world; fed by FCareerGoalTracker (and tested like the lesson evaluators).
 *
 * A crashed jump counts in Jumps and Crashes and nowhere else, and ends the line.
 */
struct KITESURF_API FCareerRunStats
{
	FCareerRunStats() = default;
	explicit FCareerRunStats(const FCareerRunSettings& InSettings) : Settings(InSettings) {}

	/** Forgets the run; the settings stay. */
	void Reset();

	/** Counts a finished jump, landed or crashed. */
	void AddJump(const FJumpRecord& Record);
	/** Counts a kite loop flown on the water (UKiteLoopTracker's record); only completed loops count. */
	void AddWaterLoop(const FKiteLoopRecord& Loop);
	/** Reads speed and upwind position from a telemetry sample; the first sample is where the run started. */
	void AddSample(const FLessonSample& Sample);

	/**
	 * The line the next jump would join, or 0 jumps when the last one has lapsed: NowSeconds (board
	 * simulation time) is more than LineMaxGapSeconds past the last landing. For the HUD (CR3).
	 */
	int32 GetLiveLineLength(float NowSeconds) const;

	FCareerRunSettings Settings;

	// --- Count ---
	/** Finished jumps, landed or crashed. */
	int32 Jumps = 0;
	int32 LandedJumps = 0;
	int32 Crashes = 0;
	/** Completed kite loops on the water. */
	int32 WaterLoops = 0;
	/** Kite loops completed in landed jumps, a megaloop counting Settings.MegaloopCount. */
	int32 AirLoops = 0;

	// --- Sum ---
	/** Apex heights of the landed jumps (m). */
	float HeightSumM = 0.0f;
	float AirtimeSumSeconds = 0.0f;

	// --- Peak ---
	float PeakHeightM = 0.0f;
	float PeakAirtimeSeconds = 0.0f;
	float PeakDistanceM = 0.0f;
	/** The best FTrickScore::Total of a landed jump. */
	float PeakClipScore = 0.0f;
	/** Highest speed over the water (kn). */
	float PeakSpeedKnots = 0.0f;

	// --- Distinct ---
	/** Family keys of the landed jumps of MinJumpHeightCm or more, first landed first. */
	TArray<FString> TrickFamilies;
	/** Grabs held GrabMinHoldSeconds or more in landed jumps, as hand x 256 + zone, first landed first. */
	TArray<int32> Grabs;

	// --- Line ---
	/** The longest line (jumps) and the best line score of the run. */
	int32 BestLineLength = 0;
	float BestLineScore = 0.0f;
	/** The line in progress: its jumps, its score so far and when its last jump landed. */
	int32 LineLength = 0;
	float LineScore = 0.0f;
	float LineLastLandingSeconds = 0.0f;

	// --- Telemetry ---
	bool bHasSample = false;
	/** FLessonSample::UpwindM at the first and the newest sample (m). */
	float StartUpwindM = 0.0f;
	float LatestUpwindM = 0.0f;
	/** Net ground made upwind since the run started (m); negative when downwind of the start. */
	float GetUpwindNetM() const { return bHasSample ? LatestUpwindM - StartUpwindM : 0.0f; }
	/** Distance ridden planing since the run started or the last fall or crashed jump (m), and the longest such stretch. */
	float CleanRideM = 0.0f;
	float BestCleanRideM = 0.0f;
	float LastSampleSeconds = 0.0f;

	/** The run's best-three total, set by whoever runs the FBestThreeSession (CR2's director). */
	float SessionScore = 0.0f;

	// --- Course (CR7), copied from the run's FCareerCourseRun by FCareerGoalTracker::SetCourse ---
	bool bOnCourse = false;
	int32 CourseMarksPassed = 0;
	bool bCourseFinished = false;
	float CourseSeconds = 0.0f;
	int32 JumpsOver = 0;

private:
	float LineRawScore = 0.0f;
};

/** Where one goal stands in the current run. */
struct KITESURF_API FCareerGoalState
{
	FName GoalId;
	/** Met in this run (a goal banked in an earlier run starts a run unmet here; the save knows it is banked). */
	bool bMet = false;
	/** The goal's number so far: the aggregate's value, an objective's count when it needs more than one event, else its newest value. */
	float Value = 0.0f;
	/** What Value has to reach (0 for an objective with no single number). */
	float Target = 0.0f;
	/** 0..1 towards the goal. */
	float Progress = 0.0f;
	/** LessonEval's progress for Objective goals. */
	FLessonProgress Objective;
};

namespace CareerGoals
{
	/**
	 * An aggregate goal against a run: the value its type reads from Stats and whether it reaches
	 * the target (above the rival record's value when the goal names one from Data; a goal naming a
	 * record Data does not have is never met). JumpCount, JumpSum and JumpPeak are counted by the
	 * tracker as jumps arrive, so here they and Objective goals read as 0 and unmet. A goal whose
	 * feature is not built is never met.
	 */
	KITESURF_API bool EvaluateAggregate(const FCareerGoal& Goal, const FCareerRunStats& Stats, const FCareerData& Data, float& OutValue, float& OutTarget);

	/** The goal's type reads jump records one by one through its objective: Objective with a jump metric, JumpCount, JumpSum, JumpPeak. */
	KITESURF_API bool IsJumpDriven(const FCareerGoal& Goal);
}

/**
 * Tracks a session's goals over one run (docs/story.md section 3). Pure: no UObject, no world.
 * CR2's session director owns one, feeds it the trick tracker's records, the kite's water loops,
 * the telemetry and the best-three total, and banks what TakeNewlyMet returns through
 * UCareerSubsystem::BankGoal. A goal is met the moment its test passes; jump goals are judged only
 * at a landing that is not a crash.
 */
class KITESURF_API FCareerGoalTracker
{
public:
	FCareerGoalTracker() = default;
	explicit FCareerGoalTracker(const FCareerRunSettings& InSettings) : Stats(InSettings) {}

	/**
	 * Starts a run of a session: every goal unmet, the aggregates cleared. Telemetry is the ride's
	 * buffer as it stands (held and ride objectives ignore what came before its newest sample).
	 * Data is where rival records are looked up; it must outlive the run.
	 */
	void Begin(const FCareerSessionDef& Session, const FLessonTelemetry& Telemetry, const FCareerData& Data);
	/** Begin with the game's catalogue. */
	void Begin(const FCareerSessionDef& Session, const FLessonTelemetry& Telemetry);

	/**
	 * A finished jump. A crash resets in-a-row objectives and ends the line; a landing is judged by
	 * every jump goal (rotation and grab facts come from the record's own signature).
	 */
	void AddJump(const FJumpRecord& Record, const FLessonTelemetry& Telemetry);
	/** A kite loop flown on the water. */
	void AddWaterLoop(const FKiteLoopRecord& Loop);
	/** Once per new telemetry sample: speed, upwind ground, and the held and ride objectives. */
	void Update(const FLessonTelemetry& Telemetry);
	/** The run's best-three total as it stands. */
	void SetSessionScore(float Total);
	/** The run's course as it stands (CR7): marks passed, the course time, jumps over obstacles. */
	void SetCourse(const class FCareerCourseRun& Course);

	/** The goals met since the last call, in the session's order. Each goal is returned once per run. */
	TArray<FName> TakeNewlyMet();

	bool IsActive() const { return bActive; }
	const FCareerRunStats& GetStats() const { return Stats; }
	const TArray<FCareerGoalState>& GetStates() const { return States; }
	/** Null for a goal the session does not have. */
	const FCareerGoalState* FindState(FName GoalId) const;
	bool IsMet(FName GoalId) const;

private:
	void EvaluateAggregates();
	void MarkMet(int32 Index);

	FCareerRunStats Stats;
	FCareerSessionDef Session;
	const FCareerData* Data = nullptr;
	TArray<FCareerGoalState> States;
	TArray<FName> NewlyMet;
	bool bActive = false;
};
