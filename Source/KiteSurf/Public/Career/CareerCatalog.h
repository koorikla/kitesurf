#pragma once

#include "CoreMinimal.h"
#include "Career/CareerTypes.h"

/**
 * Builders for career data, so the catalogue reads like the session lists of docs/story.md
 * section 3. Every threshold is an estimate, replaced by reference-ride values when a stop is
 * tuned (CR9).
 */
namespace CareerGoals
{
	/** An Objective goal: Count jumps (or ride events) with Metric in [Min, Max]; held metrics hold it for the objective's WindowSeconds. */
	KITESURF_API FCareerGoal Objective(FName Id, const FText& Title, ECareerTier Tier, const FLessonObjective& Objective);
	/** "Jump 3 m", "2.5 s in the air", "Fly 25 m": one landed jump with a jump metric at least Min. */
	KITESURF_API FCareerGoal Jump(FName Id, const FText& Title, ECareerTier Tier, ELessonMetric Metric, float Min, int32 Count = 1);
	/** "Back roll": one landed jump whose trick name contains Text, ignoring case. */
	KITESURF_API FCareerGoal Trick(FName Id, const FText& Title, ECareerTier Tier, const FString& Text);
	/** An aggregate goal with no jump filter: ClipScore, SessionScore, DistinctTricks, DistinctGrabs, LineLength, LineScore, PeakSpeed, UpwindNet, WaterLoops, AirLoops. */
	KITESURF_API FCareerGoal Aggregate(FName Id, const FText& Title, ECareerTier Tier, ECareerGoalType Type, float Target);
	/** JumpCount, JumpSum or JumpPeak of a jump metric over landed jumps with the metric at least MinPerJump. */
	KITESURF_API FCareerGoal JumpAggregate(FName Id, const FText& Title, ECareerTier Tier, ECareerGoalType Type, ELessonMetric Metric, float Target,
		float MinPerJump = -UE_BIG_NUMBER);
	/** "Beat Brock's clip": the run's best-three total above a rival record. */
	KITESURF_API FCareerGoal BeatRival(FName Id, const FText& Title, FName RivalRecordId);
}

/**
 * The career's stops, sessions, goals, rival records, unlocks and sponsor tiers (docs/story.md
 * sections 2, 3 and 5) as C++ data, like LessonCatalog. Mirror Lagoon and Tradewind Channel have
 * their sessions and challenges; the other four stops carry their header, loadout, challenge,
 * record and unlocks but no sessions yet (CR9, one pull request per stop), so they are not playable.
 */
namespace CareerCatalog
{
	inline const FName ShackBay(TEXT("ShackBay"));
	inline const FName MirrorLagoon(TEXT("MirrorLagoon"));
	inline const FName TradewindChannel(TEXT("TradewindChannel"));
	inline const FName PierPoint(TEXT("PierPoint"));
	inline const FName LoopReef(TEXT("LoopReef"));
	inline const FName Stormbreak(TEXT("Stormbreak"));

	/**
	 * The signature challenge as a run of the session director (CR9): a session flagged bChallenge on
	 * the challenge's course and battery, judged on all marks inside the stamp's time. False (Out
	 * untouched) when the stop's challenge is not one the director runs yet (CanRunChallenge).
	 */
	KITESURF_API bool ChallengeSession(const FCareerStopDef& Stop, FCareerSessionDef& Out);
	/** Whether the director runs this stop's challenge: course races today (Beat the ferry; Round Bob once its map exists). */
	KITESURF_API bool CanRunChallenge(const FCareerStopDef& Stop);
	/** "TradewindChannel.Challenge": the id of ChallengeSession's session. Not a catalogue session. */
	KITESURF_API FName ChallengeSessionId(const FCareerStopDef& Stop);

	/** The game's career. Built once. */
	KITESURF_API const FCareerData& Get();

	/**
	 * Problems with career data, empty when it is sound: stop, session, goal, record, unlock and
	 * tier ids set and unique; sessions with three to five goals and a battery; goals with a title
	 * and a test (an objective with a metric, or an aggregate with a target or a known rival record);
	 * trick-name goals with a text; records and unlocks that name stops,
	 * sessions and tiers that exist; tiers rising from 0.
	 */
	KITESURF_API TArray<FString> Validate(const FCareerData& Data);
}
