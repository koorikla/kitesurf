#pragma once

#include "CoreMinimal.h"
#include "Career/CareerSave.h"
#include "Career/CareerTypes.h"

/** One sponsor tier as the kite shack's card shows it (docs/story.md section 5, "Followers and the sponsor"). */
struct KITESURF_API FCareerTierCard
{
	FName Id;
	FText Title;
	/** Followers the tier needs. */
	int32 Followers = 0;
	/** What Pip sends, one line ("Kite colourway: Gustline lime, Gustline wetsuit outfit"). */
	FString Gifts;
	/** The followers reach it. */
	bool bReached = false;
	/** The first tier not reached: the card says how many followers are still to go. */
	bool bNext = false;
	/** Followers still to go; 0 when reached. */
	int32 ToGo = 0;
};

/**
 * The gear screen's side of the career's unlocks (CR6): where a locked thing comes from, the line
 * that lists what is locked in a row, and the sponsor tier cards. Pure functions of the save and the
 * career data, like CareerRules, which decides what is granted.
 */
namespace CareerGear
{
	/** Where an unlock comes from, as the gear screen says it: "Shack Bay stamp", "Visit Pier Point", "Local hero tier", "King of the Storm". */
	KITESURF_API FString SourceText(const FCareerUnlock& Unlock, const FCareerData& Data);

	/**
	 * The unlocks of a kind the save does not have, grouped by where they come from, in the data's
	 * order: "14 m kite, 17 m kite: Shack Bay stamp · 5 and 6 m kites: Tradewind Channel stamp".
	 * Empty when nothing of that kind is locked (always with UNLOCK EVERYTHING or a grandfathered save).
	 * For FreeRideMap only the maps in OnlyMaps are listed when it is not empty (the gear screen's spots).
	 */
	KITESURF_API FString LockedLine(const FCareerSave& Save, const FCareerData& Data, ECareerUnlockKind Kind, TConstArrayView<FName> OnlyMaps = {});

	/** The unlock that opens a kite size, a rider or a free ride map; null when nothing in the data does. */
	KITESURF_API const FCareerUnlock* FindKiteSizeUnlock(float SizeM2, const FCareerData& Data);
	KITESURF_API const FCareerUnlock* FindRiderUnlock(ERiderCharacter Rider, const FCareerData& Data);

	/** Every tier as a card, lowest first, for InFollowers. */
	KITESURF_API TArray<FCareerTierCard> TierCards(int32 InFollowers, const FCareerData& Data);
}
