#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Career/CareerRules.h"
#include "Career/CareerSave.h"
#include "Career/CareerTypes.h"
#include "CareerSubsystem.generated.h"

class ACareerSessionDirector;
class APawn;
class UKiteSurfSaveGame;

/** The career's log: goals banked, runs and challenges recorded. */
KITESURF_API DECLARE_LOG_CATEGORY_EXTERN(LogKiteCareer, Log, All);

/** A goal was banked for the first time (BankGoal), before the save is written. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnCareerGoalBanked, FName /*GoalId*/);

/**
 * The player's career (docs/story.md, CR1): owns the FCareerSave, banks goals, records runs and
 * challenge results, and answers followers, sponsor tier, what is open and what is unlocked
 * through CareerRules over CareerCatalog::Get(). It runs nothing: the session director is CR2.
 *
 * Persistence goes through the game instance's existing save path, like ULessonSubsystem:
 * UKiteSurfGameInstance::ApplySaveGame hands the loaded UKiteSurfSaveGame to LoadFromSaveGame,
 * WriteToSaveGame asks WriteToSaveGame, and every change here calls SaveSettingsToDisk. Exists
 * only on a UKiteSurfGameInstance.
 */
UCLASS()
class KITESURF_API UCareerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	const FCareerSave& GetSave() const { return Save; }

	/**
	 * Banks a goal (CareerRules::BankGoal) and writes the save. It stays banked whatever happens to
	 * the run. True the first time; false for a goal already banked or one the catalogue does not have.
	 */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool BankGoal(FName GoalId);

	/** Counts a run of a session, finished or abandoned (CareerRules::RecordRun), and writes the save. True when the session's best score was raised. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool RecordRun(FName SessionId, float Score);

	/** A signature challenge result (CareerRules::RecordChallenge); writes the save when anything changed. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool RecordChallenge(FName StopId, float Value);

	/** Marks a stop visited (its map opens in free ride) and makes it the CONTINUE stop. False for a stop that is unknown or not open. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool VisitStop(FName StopId);

	/** The Settings toggle UNLOCK EVERYTHING. Takes and gives no progress. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void SetUnlockAll(bool bEnabled);

	/** Forgets goals, bests, stamps and the finale. The grandfathered flag and the two toggles are kept. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void ResetProgress();

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsGoalBanked(FName GoalId) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	int32 GetGoalsBanked(FName StopId) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsStopOpen(FName StopId) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsChallengeOpen(FName StopId) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetContinueStop() const;

	/** CareerRules::Followers, with the kite shack tips passed read from ULessonSubsystem. */
	UFUNCTION(BlueprintPure, Category = "Career")
	int32 GetFollowers() const;

	/** The sponsor tier's id ("Nobody" on a new save). */
	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetTierId() const;

	UFUNCTION(BlueprintPure, Category = "Career")
	float GetCompletion() const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsKiteModelUnlocked(EKiteModel Model) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsKiteSizeUnlocked(float SizeM2) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsBoardUnlocked(EBoardSize Board) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsRiderUnlocked(ERiderCharacter Rider) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsFreeRideMapUnlocked(FName Map) const;

	FCareerWindRange GetWindRange() const;

	/** Kite shack tips passed, from ULessonSubsystem; 0 without one. */
	int32 GetTipsPassed() const;

	/** Takes the career from a loaded save (FCareerSave::Sanitize applied). Replaces what was held. */
	void LoadFromSaveGame(const UKiteSurfSaveGame& SaveGame);
	/** Writes the career into a save about to be written, stamped with FCareerSave::CurrentVersion. */
	void WriteToSaveGame(UKiteSurfSaveGame& SaveGame) const;

	/** Whether changes write the Settings slot (on by default). Tests turn it off so the player's save is never written. */
	void SetWriteToDisk(bool bEnabled) { bWriteToDisk = bEnabled; }
	bool GetWriteToDisk() const { return bWriteToDisk; }

	/** Broadcast by BankGoal the first time a goal is banked, before the save is written. */
	FOnCareerGoalBanked OnGoalBanked;

	// --- Starting a session (CR2). ---

	/**
	 * Starts a session of a stop (ACareerSessionDirector). False for an unknown stop or session, a
	 * session with no goals, or a stop that is not open (bIgnoreLocks skips that, for the console).
	 * Otherwise the session becomes pending and, in a ride on the stop's map (or on any map when the
	 * stop's does not exist yet or travel is off), starts there at once; else it opens the stop's
	 * map, where AKiteSurfGameMode calls StartPendingSession once the rider is set up. A pending
	 * kite school lesson is dropped: one mode at a time.
	 */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool StartSession(FName StopId, FName SessionId, bool bIgnoreLocks = false);

	/**
	 * MAP on the results card and the pause menu: ends the session on the water and leaves it for
	 * the career map (CR4): the main menu's level, where the menu opens the map in place of itself
	 * (ConsumeMapRequest). With travel off (tests) the session ends and the request is left set.
	 */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void OpenMap();
	/** OpenMap from World, the ride's (the game instance's own world when null). */
	void LeaveForMap(UWorld* World);

	/** Whether the main menu should open the career map when it next comes up (set by LeaveForMap). */
	bool IsMapRequested() const { return bMapRequested; }
	/** Reads and clears the request. */
	bool ConsumeMapRequest() { const bool bWas = bMapRequested; bMapRequested = false; return bWas; }

	/** The session waiting for its rider; None when there is none. */
	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetPendingSessionId() const { return PendingSessionId; }
	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetPendingStopId() const { return PendingStopId; }
	void ClearPendingSession() { PendingStopId = NAME_None; PendingSessionId = NAME_None; }

	/** Starts the pending session on Rider in its world and clears it. Null when nothing is pending or it cannot begin. */
	ACareerSessionDirector* StartPendingSession(APawn* Rider);

	/** Whether StartSession may open the stop's map (on by default). Tests turn it off. */
	void SetTravelEnabled(bool bEnabled) { bTravelEnabled = bEnabled; }

	/**
	 * A stop by what the console types: its id without regard to case ("mirrorlagoon"), or its
	 * 1-based place in the catalogue. Null when there is none.
	 */
	static const FCareerStopDef* FindStopByText(const FString& Text);
	/** A session of Stop by its id ("ML1") or its 1-based number. Null when there is none. */
	static const FCareerSessionDef* FindSessionByText(const FCareerStopDef& Stop, const FString& Text);

private:
	void SaveProgress();

	FName PendingStopId;
	FName PendingSessionId;
	bool bTravelEnabled = true;
	bool bMapRequested = false;

	FCareerSave Save;
	bool bWriteToDisk = true;
};
