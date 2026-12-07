#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Career/CareerTracker.h"
#include "Career/CareerTypes.h"
#include "KiteGear.h"
#include "School/LessonTelemetry.h"
#include "Tricks/SessionScoring.h"
#include "CareerSessionDirector.generated.h"

class AKiteRiderPawn;
class ACareerCourseActor;
class AKiteSurfSpot;
class UCareerSubsystem;

/** Where a career run has got to (docs/story.md section 3). */
UENUM(BlueprintType)
enum class ECareerSessionPhase : uint8
{
	/** No session: before BeginSession, or after ExitToFreeRide. */
	Idle,
	/** The battery runs; goals are judged and banked. */
	Running,
	/** The battery died with a jump in the air: the run ends at that landing (the best-three session's rule). */
	Overtime,
	/** The battery is dead and the run recorded. The ride goes on with the stop's set-up until Retry or ExitToFreeRide. */
	Finished
};

/**
 * Runs one career session in the ride level (docs/story.md section 3, CR2), beside the kite school's
 * ALessonDirector and on its pattern. Spawned by AKiteSurfGameMode when UCareerSubsystem has a
 * pending session, or by UCareerSubsystem::StartSession straight into a ride on the stop's map.
 *
 * - BeginSession applies the stop's set-up through the APIs the lessons use: the board reset and
 *   AKiteSurfGameMode::InitializePlayerRide for a riding start at planing speed, then the stop's
 *   wind, kite and board on the pawn's own components (the player's gear choice on the game instance
 *   and their assists are not touched). ExitToFreeRide puts back what it changed.
 * - A run is one battery: an FBestThreeSession of the session's BatterySeconds on the board's
 *   simulation time, so the clock stands still whenever the ride does (the pause menu), and a jump
 *   in the air at the end is waited for (Overtime).
 * - Each update (Tick, after the pawn's tick) it samples the telemetry at 60 Hz, offers every new
 *   jump record to the best-three session and the FCareerGoalTracker, the kite's loops flown on the
 *   water to the tracker, and banks what the tracker reports through UCareerSubsystem::BankGoal at
 *   once: a goal banked stays banked whatever happens to the run.
 * - At the end the run's best-three total goes to UCareerSubsystem::RecordRun. A run given up
 *   (Retry, ExitToFreeRide, another session or a lesson starting) is recorded as an attempt that
 *   scored nothing.
 *
 * Draws nothing: AKiteSurfHUD reads it through CareerHUD::Gather (the battery, the pips, the bank lines
 * and the results card, CR3). Runs
 * without a renderer, so tests drive it under -nullrhi by calling UpdateSession after each pawn tick.
 */
UCLASS()
class KITESURF_API ACareerSessionDirector : public AActor
{
	GENERATED_BODY()

public:
	ACareerSessionDirector();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Speed the rider starts at (kn): planing, on the default tack. An estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float StartSpeedKnots = 14.0f;

	/** How long GetStatusLine keeps the finished run's line up (s of ride time). An estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career")
	float ResultsShowSeconds = 12.0f;

	/**
	 * Starts a run of Session at Stop on a rider: applies the set-up and starts the battery. A run
	 * already going on this director is given up first. False when Pawn is not a kite rider or the
	 * session has no goals.
	 */
	bool BeginSession(const FCareerStopDef& Stop, const FCareerSessionDef& Session, APawn* Pawn);

	/** BeginSession for a catalogue session by id. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool BeginSessionById(FName StopId, FName SessionId, APawn* Pawn);

	/** One update: sample, feed the session and the tracker, bank, move the clock. Tick calls it; tests call it after each pawn tick. */
	void UpdateSession(float DeltaSeconds);

	/** Starts the session again from its set-up. Goals banked so far stay banked. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool Retry();

	/** Starts the session again with Seconds on the battery (kitesurf.Career battery <s>: a short run to look at the results card). */
	bool RestartWithBattery(float Seconds);

	/** Gives the run up if it is going, puts back what the set-up changed and removes the director. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void ExitToFreeRide();

	/** Banks and records through this subsystem instead of the game instance's (tests: one with SetWriteToDisk(false)). */
	void SetCareerSubsystem(UCareerSubsystem* InCareer) { CareerOverride = InCareer; }
	UCareerSubsystem* GetCareerSubsystem() const { return GetCareer(); }

	/**
	 * Spawns a director in World and begins the session on Pawn (the player's rider when null). One
	 * mode at a time: a running career session, lesson, best-three session and freestyle heat there
	 * end first. Null when there is no rider or the session cannot begin.
	 */
	static ACareerSessionDirector* StartInWorld(UWorld* World, const FCareerStopDef& Stop, const FCareerSessionDef& Session,
		APawn* Pawn = nullptr, UCareerSubsystem* Career = nullptr);

	/** The director with a session on (running, overtime or finished) in World, or null. */
	static ACareerSessionDirector* FindInWorld(const UWorld* World);

	/** A session's battery is running in World (Running or Overtime). */
	static bool IsRunActiveInWorld(const UWorld* World);

	/** Ends every career session in World (ExitToFreeRide): another mode is starting. */
	static void EndAllInWorld(UWorld* World);

	// --- State for the HUD (CR3) and the menus (CR4). ---

	UFUNCTION(BlueprintPure, Category = "Career")
	ECareerSessionPhase GetPhase() const { return Phase; }

	/** A session is on: running, in overtime or finished with the ride going on. */
	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsSessionOn() const { return Phase != ECareerSessionPhase::Idle; }

	/** The battery is running: goals are judged (Running or Overtime). */
	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsRunActive() const { return Phase == ECareerSessionPhase::Running || Phase == ECareerSessionPhase::Overtime; }

	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetStopId() const { return IsSessionOn() ? Stop.Id : NAME_None; }

	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetSessionId() const { return IsSessionOn() ? Session.Id : NAME_None; }

	const FCareerStopDef* GetStop() const { return IsSessionOn() ? &Stop : nullptr; }
	const FCareerSessionDef* GetSession() const { return IsSessionOn() ? &Session : nullptr; }

	/** Seconds of battery left; 0 from the end on. */
	UFUNCTION(BlueprintPure, Category = "Career")
	float GetBatterySecondsLeft() const { return IsSessionOn() ? BestThree.GetTimeLeft() : 0.0f; }

	/** The battery's length (s). */
	UFUNCTION(BlueprintPure, Category = "Career")
	float GetBatterySeconds() const { return IsSessionOn() ? BestThree.GetDuration() : 0.0f; }

	/** The run's best-three total as it stands. */
	UFUNCTION(BlueprintPure, Category = "Career")
	float GetScore() const { return IsSessionOn() ? BestThree.GetTotal() : 0.0f; }

	const FBestThreeSession& GetBestThree() const { return BestThree; }
	const FCareerGoalTracker& GetTracker() const { return Tracker; }

	/** Goals this run banked for the first time, in the order they banked. */
	const TArray<FName>& GetBankedThisRun() const { return BankedThisRun; }

	/** The session's goals banked in the career, whenever they were. */
	UFUNCTION(BlueprintPure, Category = "Career")
	int32 GetGoalsBanked() const;

	// --- The results card (CR3). ---

	/** Goes up with every run started (BeginSession, Retry): the HUD starts its run state again. */
	int32 GetRunSerial() const { return RunSerial; }
	/** The career's followers when the run started. */
	int32 GetFollowersAtStart() const { return FollowersAtStart; }
	/** The session's best score before this run, and whether it had one. */
	float GetPreviousBest() const { return PreviousBest; }
	bool HadPreviousBest() const { return bHadPreviousBest; }
	/** The finished run raised the session's best. */
	bool IsNewBest() const { return Phase == ECareerSessionPhase::Finished && bNewBest; }

	/**
	 * One line for the console and the log: the stop and session, the battery clock, the
	 * score and the goals banked ("MIRROR LAGOON 1  2:14  12.3 pts  goals 1/4"); "BATTERY DEAD ..."
	 * for ResultsShowSeconds after the end; empty otherwise. The HUD draws CareerHUD's row and card instead.
	 */
	UFUNCTION(BlueprintPure, Category = "Career")
	FString GetStatusLine() const;

	/** The newest notice ("WARM-UP: Jump 3 m", the start, the end) and a serial that goes up with each. */
	const FString& GetNotice() const { return Notice; }
	int32 GetNoticeSerial() const { return NoticeSerial; }

	/** "WARM-UP", "SOLID" or "SICK". */
	static FString TierLabel(ECareerTier Tier);

	// --- The course (CR7). ---

	/** The session is ridden on a course (FCareerSessionDef::Course names one of the stop's). */
	bool HasCourse() const { return IsSessionOn() && bHasCourse; }
	const FCareerCourseRun& GetCourseRun() const { return CourseRun; }
	/** The actor drawing the course's buoys, flags and ferry; null without a course. */
	ACareerCourseActor* GetCourseActor() const { return CourseActor.Get(); }
	/** Where the course is laid: the rider's start (cm) and the wind's direction then. */
	FVector GetCourseOrigin() const { return CourseOrigin; }
	FVector GetCourseDownwind() const { return CourseDownwind; }
	/** "GATE 2/6", "MARK 1/3", "COURSE 1:23.4" once finished; empty without a course. */
	FString GetCourseLine() const;
	/** The fault that ended the run ("Dragged downwind past the flags. Run over."); empty when the battery ended it. */
	const FString& GetFaultLine() const { return FaultLine; }

	/** The run is a stop's signature challenge (FCareerSessionDef::bChallenge). */
	bool IsChallenge() const { return IsSessionOn() && Session.bChallenge; }
	/** The finished challenge reached the stamp's mark. */
	bool IsChallengeWon() const { return IsChallenge() && Phase == ECareerSessionPhase::Finished && bChallengeWon; }
	/** The challenge's result ("STAMP! Beat the ferry in 1:52, inside 2:10."); empty until it ends. */
	const FString& GetChallengeLine() const { return ChallengeLine; }
	AKiteRiderPawn* GetRider() const { return Rider.Get(); }
	const FLessonTelemetry& GetTelemetry() const { return Telemetry; }

private:
	/** What the set-up changes on the rider, to put back on exit. */
	struct FFreeRideSnapshot
	{
		bool bValid = false;
		FVector BaseWind = FVector::ZeroVector;
		EKiteModel KiteModel = EKiteModel::Boost;
		float KiteSizeM2 = 9.0f;
		EBoardSize BoardSize = EBoardSize::Medium;
	};

	void TakeSnapshot();
	void RestoreSnapshot();
	void ApplySetup();
	/** Starts the battery on the rider as set up. */
	void StartRun();
	/** Adds a sample when the board clock has moved on by a sample interval; true when one was added. */
	bool SampleTelemetry();
	/** Offers the trick tracker's new records to the best-three session and the goal tracker. */
	void FeedJumps();
	/** Offers the kite's new loop records flown on the water to the goal tracker. */
	void FeedLoops();
	/** Banks what the tracker newly met. */
	void BankNewlyMet();
	/** The battery is dead and the last jump down: records the run. */
	void FinishRun();
	/** Lays the session's course out at the rider's start, or clears the last one. */
	void BeginCourse();
	/** Feeds the course the rider's position and the spot's sand; true when a fault ended the run. */
	bool UpdateCourse();
	/** The drift line or the sand ended the run: it is recorded with what it scored, and the fault line is the notice. */
	void EndRunOnFault();
	/** The challenge's course is finished: the time goes to UCareerSubsystem::RecordChallenge and the run ends. */
	void FinishChallenge();
	/** A run that is going is given up: recorded as an attempt that scored nothing. */
	void AbandonRun();
	void PostNotice(const FString& Text);
	UCareerSubsystem* GetCareer() const;
	float BoardTime() const;

	UPROPERTY(Transient)
	TWeakObjectPtr<AKiteRiderPawn> Rider;

	UPROPERTY(Transient)
	TObjectPtr<UCareerSubsystem> CareerOverride;

	FCareerStopDef Stop;
	FCareerSessionDef Session;
	FFreeRideSnapshot Snapshot;
	ECareerSessionPhase Phase = ECareerSessionPhase::Idle;

	FBestThreeSession BestThree;
	FCareerGoalTracker Tracker;
	FLessonTelemetry Telemetry;
	/** Board time the next telemetry sample is due. */
	float NextSampleTime = -UE_BIG_NUMBER;
	float LastClockSeconds = 0.0f;
	int32 SeenJumpRecords = 0;
	int32 SeenLoopRecords = 0;
	int32 CompletedLoops = 0;
	TArray<FName> BankedThisRun;
	int32 RunSerial = 0;
	int32 FollowersAtStart = 0;
	float PreviousBest = 0.0f;
	bool bHadPreviousBest = false;
	bool bNewBest = false;

	FString Notice;
	int32 NoticeSerial = 0;

	bool bHasCourse = false;
	FCareerCourseRun CourseRun;
	TWeakObjectPtr<ACareerCourseActor> CourseActor;
	TWeakObjectPtr<AKiteSurfSpot> Spot;
	int32 SeenAgroundCount = 0;
	FString ChallengeLine;
	bool bChallengeWon = false;
	FVector CourseOrigin = FVector::ZeroVector;
	FVector CourseDownwind = FVector::ForwardVector;
	FString FaultLine;
};
