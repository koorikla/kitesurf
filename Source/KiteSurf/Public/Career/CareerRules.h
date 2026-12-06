#pragma once

#include "CoreMinimal.h"
#include "Career/CareerSave.h"
#include "Career/CareerTypes.h"

struct FLessonProgressBook;

/** The free ride wind the player may choose (kn). */
struct KITESURF_API FCareerWindRange
{
	float MinKnots = 0.0f;
	float MaxKnots = 0.0f;
};

/**
 * The career's rules as pure functions of a save (docs/story.md sections 3, 5 and 8). Nothing here
 * is stored: followers, the sponsor tier, what is open and what is unlocked are worked out from
 * the FCareerSave and the career data each time, so they cannot drift. Every function ignores ids
 * the data does not have.
 *
 * The functions that change a save (BankGoal, RecordRun, ...) are pure too: they take the save to
 * change. UCareerSubsystem calls them on the player's and writes it to disk.
 */
namespace CareerRules
{
	// --- Reading a save ---

	KITESURF_API bool IsGoalBanked(const FCareerSave& Save, FName GoalId, const FCareerData& Data);
	/** Goals of the stop that are banked and that the data still has. */
	KITESURF_API int32 GoalsBanked(const FCareerSave& Save, FName StopId, const FCareerData& Data);
	KITESURF_API int32 Stamps(const FCareerSave& Save, const FCareerData& Data);

	/** The playable stops in road order (FCareerStopDef::IsPlayable): the season as it ships today. */
	KITESURF_API TArray<FName> Road(const FCareerData& Data);
	/** Stamps the finale needs: all but one of the road's other stops, and at least one. */
	KITESURF_API int32 StampsForFinale(const FCareerData& Data);

	/**
	 * A stop can be played: it is playable and it is the first on the road, or the stop before it on
	 * the road has GoalsToOpenNext goals banked, or it is the finale and the save has StampsForFinale
	 * stamps. A stop once visited stays open. UNLOCK EVERYTHING and a grandfathered save open gear,
	 * not the road.
	 */
	KITESURF_API bool IsStopOpen(const FCareerSave& Save, FName StopId, const FCareerData& Data);
	/** The stop's signature challenge can be started: the stop is open, has one, and GoalsToOpenNext goals are banked there. */
	KITESURF_API bool IsChallengeOpen(const FCareerSave& Save, FName StopId, const FCareerData& Data);
	/** Where CONTINUE goes: the last stop played when it is still open, else the furthest open stop on the road; None with no road. */
	KITESURF_API FName ContinueStop(const FCareerSave& Save, const FCareerData& Data);
	/**
	 * The results card's NEXT (docs/story.md section 7): the stop's next session after SessionId, going
	 * round, that still has a goal to bank; None when every other session is done (the map, then).
	 */
	KITESURF_API FName NextSession(const FCareerSave& Save, FName StopId, FName SessionId, const FCareerData& Data);

	/** Share of the road done, 0 to 1: goals banked, stamps and the crown over all there are on the playable stops. */
	KITESURF_API float Completion(const FCareerSave& Save, const FCareerData& Data);

	/** Kite shack tips passed: catalogue lessons with at least one star. */
	KITESURF_API int32 TipsPassed(const FLessonProgressBook& Lessons);

	/**
	 * followers = banked goals' payouts + sessions' best run score x 10 + 1,000 per stamp
	 *           + 1,500 per rival stop record beaten (and per rematch record) + 50 per tip passed.
	 * Replaying pays only for a better run, so there is nothing to grind.
	 */
	KITESURF_API int32 Followers(const FCareerSave& Save, const FCareerData& Data, int32 InTipsPassed = 0);
	/** The highest tier the followers reach; null only when the data has no tiers. */
	KITESURF_API const FCareerTier* TierFor(int32 InFollowers, const FCareerData& Data);
	/** The tier after that one; null at the top. */
	KITESURF_API const FCareerTier* NextTier(int32 InFollowers, const FCareerData& Data);

	// --- Unlocks ---

	/** Everything is open whatever the progress: UNLOCK EVERYTHING is on, or the save is from before the career. */
	KITESURF_API bool HasEverything(const FCareerSave& Save);
	/** The save has this unlock: HasEverything, or its source is met (start; the stop's stamp; the stop visited; the tier's followers; the crown). */
	KITESURF_API bool IsGranted(const FCareerUnlock& Unlock, const FCareerSave& Save, const FCareerData& Data, int32 InTipsPassed = 0);
	/** Every unlock the save has, in the data's order. */
	KITESURF_API TArray<FName> GrantedUnlocks(const FCareerSave& Save, const FCareerData& Data, int32 InTipsPassed = 0);

	KITESURF_API bool IsKiteModelUnlocked(const FCareerSave& Save, EKiteModel Model, const FCareerData& Data);
	/** A size counts when a granted size unlock's range holds it, within 0.05 m2. */
	KITESURF_API bool IsKiteSizeUnlocked(const FCareerSave& Save, float SizeM2, const FCareerData& Data);
	KITESURF_API bool IsBoardUnlocked(const FCareerSave& Save, EBoardSize Board, const FCareerData& Data);
	KITESURF_API bool IsRiderUnlocked(const FCareerSave& Save, ERiderCharacter Rider, const FCareerData& Data);
	KITESURF_API bool IsFreeRideMapUnlocked(const FCareerSave& Save, FName Map, const FCareerData& Data);
	/** The widest range the granted wind unlocks span; the game's whole range (KiteGear::MinWindKnots to MaxWindKnots) with HasEverything. */
	KITESURF_API FCareerWindRange WindRange(const FCareerSave& Save, const FCareerData& Data);
	/** The unlock that opens a thing, for the gear screen's "Tradewind Channel stamp" line; null when nothing in the data does. */
	KITESURF_API const FCareerUnlock* FindKiteModelUnlock(EKiteModel Model, const FCareerData& Data);
	KITESURF_API const FCareerUnlock* FindBoardUnlock(EBoardSize Board, const FCareerData& Data);
	/** The stop's default loadout is usable in its own sessions, owned or not ("Mags's loaner"). */
	KITESURF_API bool IsLoadoutUsableAtStop(const FCareerSave& Save, const FCareerLoadout& Loadout, FName StopId, const FCareerData& Data);

	// --- Changing a save ---

	/** Banks a goal at its stop. True when it was not banked before; false, with nothing changed, for a banked goal or an id the data does not have. */
	KITESURF_API bool BankGoal(FCareerSave& Save, FName GoalId, const FCareerData& Data);
	/**
	 * Counts a run of a session, finished or abandoned: one more attempt, the best score raised when
	 * Score beats it, the stop visited and LastStop and LastSession set. True when the best was
	 * raised. An unknown session changes nothing.
	 */
	KITESURF_API bool RecordRun(FCareerSave& Save, FName SessionId, float Score, const FCareerData& Data);
	/** Marks a stop visited and makes it the last stop. False for an unknown stop. */
	KITESURF_API bool VisitStop(FCareerSave& Save, FName StopId, const FCareerData& Data);
	/**
	 * A signature challenge result, in the challenge's unit. Keeps the best value; gives the stamp
	 * when Value reaches the challenge's target; marks the rival's stop record beaten when Value
	 * beats it, and the rematch record when the crown is held and Value beats that. Nothing is ever
	 * taken away. True when anything changed. An unknown stop, or one without a challenge, changes nothing.
	 */
	KITESURF_API bool RecordChallenge(FCareerSave& Save, FName StopId, float Value, const FCareerData& Data);
}
