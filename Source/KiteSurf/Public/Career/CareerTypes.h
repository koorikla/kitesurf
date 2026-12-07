#pragma once

#include "CoreMinimal.h"
#include "Career/CareerCourse.h"
#include "KiteGear.h"
#include "RiderCharacter.h"
#include "School/LessonTypes.h"
#include "CareerTypes.generated.h"

/**
 * Career mode data (docs/story.md, "Storm Season", workstream CR1). The career is data, not code,
 * like the kite school's lessons: stops on the road, each with sessions of goals, a signature
 * challenge and a rival record; unlocks and sponsor tiers. CareerCatalog (CareerCatalog.h) holds the
 * data; FCareerRunStats and FCareerGoalTracker (CareerTracker.h) measure a run; CareerRules
 * (CareerRules.h) derives followers, tiers and unlocks from an FCareerSave (CareerSave.h);
 * UCareerSubsystem (CareerSubsystem.h) owns the player's FCareerSave.
 *
 * Every threshold, payout and record in the catalogue is an estimate (docs/story.md section 3).
 */

/** A goal's tier (docs/story.md section 3, "Goals"). */
UENUM(BlueprintType)
enum class ECareerTier : uint8
{
	/** Something a new player does by riding with intent. */
	WarmUp UMETA(DisplayName = "Warm-up"),
	/** Needs the stop's skill, a few tries. */
	Solid  UMETA(DisplayName = "Solid"),
	/** Needs a very good run; includes beating the rival's record. */
	Sick   UMETA(DisplayName = "Sick")
};

/**
 * How a goal is measured (docs/story.md section 3, "Goal types and what measures them"). Objective
 * goals are an FLessonObjective judged by LessonEval, unchanged; the others compare one of the
 * run's aggregates (FCareerRunStats) with FCareerGoal::Target.
 */
UENUM(BlueprintType)
enum class ECareerGoalType : uint8
{
	/**
	 * FCareerGoal::Objective, judged by LessonEval::EvaluateObjective. A jump objective counts landed
	 * jumps that qualify (Count of them, in a row when bInARow: a miss or a crash resets the streak);
	 * a held objective holds a channel in a band; a ride objective counts ride events.
	 */
	Objective,
	/** Count: landed jumps that qualify under the objective (its primary range and conditions), at least Target in one run. */
	JumpCount,
	/** Sum: the objective's primary measure summed over landed jumps that meet its conditions, at least Target ("30 m of height in one battery"). */
	JumpSum,
	/** Peak: the best value of the objective's primary measure over such jumps, at least Target. */
	JumpPeak,
	/** Peak clip score: the best FTrickScore::Total of a landed jump, at least Target ("a 40-point jump"). */
	ClipScore,
	/** The run's best-three total (FBestThreeSession), at least Target, or above the rival record when the goal names one. */
	SessionScore,
	/** Distinct: different family keys among landed jumps of 1 m or more, at least Target ("three different tricks"). */
	DistinctTricks,
	/** Distinct: different grabs (hand and zone, held 0.3 s or more) among landed jumps, at least Target. */
	DistinctGrabs,
	/** Line: the longest line's jump count, at least Target ("a line of three"). */
	LineLength,
	/** Line: the best line score, at least Target. */
	LineScore,
	/** Peak speed over the water in the run (kn), at least Target. */
	PeakSpeed,
	/** Net ground made upwind since the run started (m), at least Target; read at the newest sample. */
	UpwindNet,
	/** Distance ridden planing without a crash (m), at least Target: a fall or a crashed jump starts the count again ("Ride 300 m without a crash"). */
	RideDistance,
	/** Count: kite loops completed on the water in the run, at least Target. */
	WaterLoops,
	/** Count: kite loops landed in jumps in the run, megaloops counting double, at least Target. */
	AirLoops,
	/** Course (CR7): marks of the session's course passed in order (gates and roundings), at least Target ("Gate 3 of 6"). */
	CourseMarks,
	/** Course time (CR7): the session's course finished in at most Target seconds, or under the rival record when the goal names one. */
	CourseTime,
	/** Count (CR7): landed jumps over one of the course's obstacles, at least Target ("Clear the pier"). */
	JumpOvers
};

/** What a signature challenge measures; the director that runs it is CR2, CR7 and CR9's. */
UENUM(BlueprintType)
enum class ECareerChallengeType : uint8
{
	/** No challenge defined yet. */
	None,
	/** A best-three session's total against a score (Mirror Lagoon's jam). */
	BestThree,
	/** A course time (Round Bob, Beat the ferry): lower is better. */
	CourseTime,
	/** The longest jump over an obstacle (m). */
	LongJump,
	/** Kite loops landed in one battery. */
	LoopCount,
	/** The three heats of King of the Storm (CR10). */
	Finale
};

/** What a stop is set up with: the default loadout, always usable in that stop's sessions (docs/story.md section 5, "Gear"). */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerLoadout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float WindKnots = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	EKiteModel Kite = EKiteModel::Loop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float KiteSizeM2 = 9.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	EBoardSize Board = EBoardSize::Medium;
};

/** One goal of a session: one thing, one number. Keyed by Id in the save, never by index. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerGoal
{
	GENERATED_BODY()

	/** Unique over the whole career ("ML1.Jump3"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	/** The one line the player sees ("Jump 3 m"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ECareerTier Tier = ECareerTier::WarmUp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ECareerGoalType Type = ECareerGoalType::Objective;

	/**
	 * Objective goals: the whole test. JumpCount, JumpSum and JumpPeak: which jumps count (its range
	 * and conditions) and, for sum and peak, the measure. Unused by the other types.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FLessonObjective Objective;

	/** Aggregate goals: the number to reach, in the aggregate's unit (a count, m, s, kn, points). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float Target = 0.0f;

	/** SessionScore goals: the rival record to beat (FCareerRivalRecord::Id); the value must be above it, and Target is ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName RivalRecord;

	/** A game feature the goal waits for; a goal whose feature is not built cannot be met yet (LessonCatalog::IsFeatureBuilt). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ELessonFeature RequiresFeature = ELessonFeature::None;
};

/** One session: a battery and a list of three to five goals. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerSessionDef
{
	GENERATED_BODY()

	/** Unique over the whole career ("ML1"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Title;

	/** Buzz's battery: the session's length (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float BatterySeconds = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerGoal> Goals;

	/** The stop's course this session is ridden on (FCareerStopDef::Courses, CR7); None for open water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Course;

	/**
	 * The run is the stop's signature challenge (CareerCatalog::ChallengeSession, CR9), not one of its
	 * sessions: the director banks no goals and records no run; finishing the course records the
	 * challenge (UCareerSubsystem::RecordChallenge), which earns the stamp.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	bool bChallenge = false;
};

/** A stop's signature challenge: the stamp. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerChallengeDef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ECareerChallengeType Type = ECareerChallengeType::None;

	/** The value that earns the stamp: reached or beaten (at most, when bLowerIsBetter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float Target = 0.0f;

	/** Times: a smaller value is the better one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	bool bLowerIsBetter = false;

	/** BestThree challenges: the counting jumps must be at least this many different tricks (the director's rule, CR2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 MinDistinctTricks = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float BatterySeconds = 150.0f;

	/** CourseTime and LongJump challenges: the stop's course they are ridden on (CR7). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Course;

	bool IsSet() const { return Type != ECareerChallengeType::None; }
};

/** A number the rival (Brock) holds: one per stop in its signature metric, and a clip score for the sessions that ask for it. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerRivalRecord
{
	GENERATED_BODY()

	/** Unique ("Brock.MirrorLagoon", "Brock.ML3"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName StopId;

	/** The session whose clip score this is; None for the stop's signature record. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName SessionId;

	/** The record, in the unit of the stop's challenge (points, s, m, a count). 125 % of the reference ride once the stop is tuned (CR9). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float Value = 0.0f;

	/** The second record, after the credits (150 % of the reference ride); 0 for none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float RematchValue = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	bool bLowerIsBetter = false;

	/** What the HUD marker says after the number ("m", "pts"); CR8. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Unit;

	bool IsStopRecord() const { return SessionId.IsNone(); }
};

/** One stop on the road. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerStopDef
{
	GENERATED_BODY()

	/** "ShackBay", "MirrorLagoon", "TradewindChannel", "PierPoint", "LoopReef", "Stormbreak". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Title;

	/** The level it is ridden on ("L_FlatWater"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Map;

	/** The level exists in the game today; a stop on a map that does not is not on the road. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	bool bMapExists = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FCareerLoadout Loadout;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Crew;

	/** The crew lead whose card opens the stop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Lead;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerSessionDef> Sessions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FCareerChallengeDef Challenge;

	/** The stop's courses (CR7): gates, buoys, the drift line, obstacles and the ferry, named by sessions and the challenge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerCourseDef> Courses;

	const FCareerCourseDef* FindCourse(FName CourseId) const
	{
		return CourseId.IsNone() ? nullptr : Courses.FindByPredicate([CourseId](const FCareerCourseDef& C) { return C.Id == CourseId; });
	}

	/** Stormbreak: no session lists, the contest is the stop. Opens by stamps, not by the stop before it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	bool bFinale = false;

	/** On the road: its map exists and it has content (sessions, or the finale's challenge). The rest are stubs until CR9 and the maps. */
	bool IsPlayable() const { return bMapExists && (Sessions.Num() > 0 || (bFinale && Challenge.IsSet())); }

	int32 NumGoals() const
	{
		int32 Num = 0;
		for (const FCareerSessionDef& Session : Sessions)
		{
			Num += Session.Goals.Num();
		}
		return Num;
	}
};

/** What an unlock opens. */
UENUM(BlueprintType)
enum class ECareerUnlockKind : uint8
{
	/** FCareerUnlock::KiteModel. */
	KiteModel,
	/** Kite sizes from MinSizeM2 to MaxSizeM2, both included. */
	KiteSize,
	/** FCareerUnlock::Board. */
	Board,
	/** FCareerUnlock::Rider. */
	Rider,
	/** Free ride on FCareerUnlock::Map. */
	FreeRideMap,
	/** Free ride wind from MinWindKnots to MaxWindKnots; the range the player has is the union's ends. */
	WindRange,
	/** A look (outfit, colourway, board graphics): named by Id and Title only, until the art exists. */
	Cosmetic
};

/** Where an unlock comes from. */
UENUM(BlueprintType)
enum class ECareerUnlockSource : uint8
{
	/** A new save has it. */
	Start,
	/** The stamp of the stop SourceId. */
	Stamp,
	/** Having started a session at the stop SourceId. */
	Visit,
	/** The sponsor tier SourceId. */
	Tier,
	/** King of the Storm. */
	Crown
};

/** One thing that unlocks (docs/story.md section 5, "Gear" and "Followers and the sponsor"). */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerUnlock
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	/** What the gear screen shows ("145 board"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ECareerUnlockKind Kind = ECareerUnlockKind::Cosmetic;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ECareerUnlockSource Source = ECareerUnlockSource::Start;

	/** The stop (Stamp, Visit) or tier (Tier) it comes from. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName SourceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	EKiteModel KiteModel = EKiteModel::Loop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float MinSizeM2 = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float MaxSizeM2 = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	EBoardSize Board = EBoardSize::Medium;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	ERiderCharacter Rider = ERiderCharacter::Santa;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Map;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float MinWindKnots = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float MaxWindKnots = 0.0f;
};

/** A sponsor tier: a follower threshold. Tiers give looks, never gear that changes the ride. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerTier
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FText Title;

	/** Followers needed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 Followers = 0;
};

/** Follower payouts (docs/story.md section 3, "Scoring"). All estimates. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerPayouts
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 WarmUpGoal = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 SolidGoal = 250;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 SickGoal = 600;

	/** Followers per point of a session's best run score. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float PerSessionScorePoint = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 Stamp = 1000;

	/** Per stop record beaten, and again per rematch record. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 RivalRecord = 1500;

	/** Per kite shack tip (lesson) passed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 TipPassed = 50;

	int32 ForTier(ECareerTier Tier) const
	{
		switch (Tier)
		{
		case ECareerTier::Solid: return SolidGoal;
		case ECareerTier::Sick:  return SickGoal;
		default:                 return WarmUpGoal;
		}
	}
};

/** The whole career as data. CareerCatalog::Get() is the game's; tests build their own. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerData
{
	GENERATED_BODY()

	/** The road, in order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerStopDef> Stops;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerRivalRecord> RivalRecords;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerUnlock> Unlocks;

	/** Sponsor tiers, lowest first; the first needs 0 followers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	TArray<FCareerTier> Tiers;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	FCareerPayouts Payouts;

	/** Goals banked at a stop that open the next stop and the stop's signature challenge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	int32 GoalsToOpenNext = 5;

	const FCareerStopDef* FindStop(FName StopId) const;
	/** The session, and the stop it belongs to. */
	const FCareerSessionDef* FindSession(FName SessionId, const FCareerStopDef** OutStop = nullptr) const;
	/** The goal, and where it belongs. */
	const FCareerGoal* FindGoal(FName GoalId, const FCareerStopDef** OutStop = nullptr, const FCareerSessionDef** OutSession = nullptr) const;
	const FCareerRivalRecord* FindRivalRecord(FName RecordId) const;
	/** The stop's signature record (not a session's clip); null when it has none. */
	const FCareerRivalRecord* FindStopRecord(FName StopId) const;
	const FCareerTier* FindTier(FName TierId) const;
};
