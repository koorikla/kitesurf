#pragma once

#include "CoreMinimal.h"
#include "CareerSave.generated.h"

/**
 * The player's career progress (docs/story.md section 8): one FCareerSave in UKiteSurfSaveGame,
 * owned at run time by UCareerSubsystem. It stores only what happened: goals banked, bests,
 * stamps. Followers, the sponsor tier, what is unlocked, the next stop and the completion share are
 * derived from it by CareerRules and never stored, so they cannot drift.
 *
 * Everything is keyed by id. An id the catalogue does not have (a goal renamed or removed since
 * the save was written) is kept in the save and counts nowhere.
 */

/** A session's results at a stop. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerSessionRecord
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FName SessionId;

	/** The best run score (best-three total). Only goes up. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	float BestScore = 0.0f;

	/** Runs finished or abandoned. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	int32 Attempts = 0;
};

/** Progress at one stop. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerStopRecord
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FName StopId;

	/** A session has been started here: the stop's map is open in free ride. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bVisited = false;

	/** Goal ids banked, in the order they were banked, each once. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FName> BankedGoals;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FCareerSessionRecord> Sessions;

	/** Whether ChallengeBest holds anything. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bHasChallengeBest = false;

	/** The best signature challenge value, in the challenge's unit. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	float ChallengeBest = 0.0f;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bStamp = false;

	/** The rival's stop record has been beaten: the crown on the stop. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bRivalBeaten = false;

	/** The rival's second record, after the credits, has been beaten. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bRematchBeaten = false;

	const FCareerSessionRecord* FindSession(FName SessionId) const
	{
		return Sessions.FindByPredicate([SessionId](const FCareerSessionRecord& S) { return S.SessionId == SessionId; });
	}
};

/** One heat of the finale. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerHeatRecord
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FName HeatId;

	/** A heat won stays won. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bWon = false;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	float BestTotal = 0.0f;
};

/** King of the Storm (CR10 fills it). */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerFinaleRecord
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FCareerHeatRecord> Heats;

	/** The final has been won. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bCrown = false;
};

/** How often a contextual tip was turned down (CR11). */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerTipOffer
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FName LessonId;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	int32 Declined = 0;
};

/** The career's save data. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerSave
{
	GENERATED_BODY()

	/** 1: the first career data. */
	static constexpr int32 CurrentVersion = 1;

	/** For migrating the career data itself; 0 in a save that has never held a career. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	int32 Version = 0;

	/** One record per stop touched, in the order they were first touched. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FCareerStopRecord> Stops;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FCareerFinaleRecord Finale;

	/** For CONTINUE. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FName LastStop;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	FName LastSession;

	/** A card or postcard plays once (CR5). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FName> SeenCards;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FName> SeenPostcards;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	TArray<FCareerTipOffer> TipOffers;

	/** The Settings toggle UNLOCK EVERYTHING: every kite, board, rider, spot and wind, with no progress given or taken. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bUnlockAll = false;

	/**
	 * A save from before the career keeps everything it had: every kite, board, rider, spot and
	 * wind stays unlocked. Set once by UKiteSurfSaveGame::MigrateToCurrentVersion and never cleared.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bGrandfathered = false;

	/** Mags's contextual tips on or off (CR11). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Career")
	bool bMagsTips = true;

	const FCareerStopRecord* FindStop(FName StopId) const
	{
		return Stops.FindByPredicate([StopId](const FCareerStopRecord& S) { return S.StopId == StopId; });
	}

	/** The stop's record, added when it has none. */
	FCareerStopRecord& FindOrAddStop(FName StopId);

	/**
	 * Tidies loaded data: stop, session, heat and tip records with no id or an id already seen are
	 * dropped, banked goals and seen cards are made unique, counts are at least 0. Ids the catalogue
	 * does not know are kept (CareerRules ignores them).
	 */
	void Sanitize();
};
