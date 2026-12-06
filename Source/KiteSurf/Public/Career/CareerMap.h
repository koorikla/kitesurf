#pragma once

#include "CoreMinimal.h"
#include "Career/CareerSave.h"
#include "Career/CareerTypes.h"

/** What a stop is on the career map. */
enum class ECareerStopState : uint8
{
	/** Not on the road yet: its map or its sessions are not built. */
	ComingSoon,
	/** Not reached: the stop before it needs more goals, or the finale (built or not) more stamps. */
	Locked,
	/** Can be played. */
	Open
};

/** One stop as the map draws it. */
struct KITESURF_API FCareerMapNode
{
	FName StopId;
	FText Title;
	/** 1-based place on the road. */
	int32 Number = 0;
	ECareerStopState State = ECareerStopState::ComingSoon;
	/** Where CONTINUE goes: the van is parked here. */
	bool bCurrent = false;
	bool bStamp = false;
	/** The rival's stop record is beaten. */
	bool bCrown = false;
	int32 GoalsBanked = 0;
	int32 GoalsTotal = 0;
};

/**
 * What the career map and the main menu's CAREER entry show (docs/story.md section 7, CR4), as
 * pure functions of a save and the career data, so tests read them without a screen. Nothing here
 * changes a save.
 */
namespace CareerMap
{
	KITESURF_API ECareerStopState StopState(const FCareerSave& Save, FName StopId, const FCareerData& Data);

	/** Every stop of the data, in road order, playable or not. */
	KITESURF_API TArray<FCareerMapNode> BuildNodes(const FCareerSave& Save, const FCareerData& Data);

	/** The line on a node: "3 / 12 goals", "LOCKED", "COMING SOON"; "Stamped" before the goals when the stop has its stamp. */
	KITESURF_API FText NodeStatus(const FCareerMapNode& Node);

	/**
	 * The stop panel's line: what an open stop still asks for ("5 goals open the next stop: 2 / 5"),
	 * why a locked one is ("Locked: bank 5 goals at Mirror Lagoon (2 / 5)", "Locked: 1 stamp to go")
	 * or that it is not built ("Coming soon").
	 */
	KITESURF_API FText StopStatus(const FCareerSave& Save, FName StopId, const FCareerData& Data);

	/** The signature challenge's line: its title, and locked (goals to go), open or stamped. Empty for a stop without one. */
	KITESURF_API FText ChallengeStatus(const FCareerSave& Save, FName StopId, const FCareerData& Data);

	/** Goals of a session that are banked. */
	KITESURF_API int32 SessionGoalsBanked(const FCareerSave& Save, const FCareerSessionDef& Session, const FCareerData& Data);

	/**
	 * The stop's next unfinished session: the last one played there while it still has a goal to
	 * bank, else the first in order that has one; with every goal banked, the last one played there,
	 * else the first. None for a stop without sessions.
	 */
	KITESURF_API FName ContinueSession(const FCareerSave& Save, FName StopId, const FCareerData& Data);

	/** The session can be started: it belongs to the stop, has goals, and the stop is open. */
	KITESURF_API bool CanStartSession(const FCareerSave& Save, FName StopId, FName SessionId, const FCareerData& Data);

	/** A career session has been played or a goal banked: CAREER leads the main menu from then on. */
	KITESURF_API bool HasStarted(const FCareerSave& Save);

	/** Stamps there are to earn on the road as it ships: its stops other than the finale. */
	KITESURF_API int32 StampsOnRoad(const FCareerData& Data);

	/** Under the main menu's CAREER: "Start the season", then "Mirror Lagoon  ·  0 / 1 stamps". */
	KITESURF_API FText MainMenuLine(const FCareerSave& Save, const FCareerData& Data);

	/** "20 kn  ·  9 m LOOP  ·  138 cm". */
	KITESURF_API FText LoadoutText(const FCareerLoadout& Loadout);
}
