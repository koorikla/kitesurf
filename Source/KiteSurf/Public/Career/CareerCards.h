#pragma once

#include "CoreMinimal.h"
#include "Career/CareerSave.h"
#include "Career/CareerTypes.h"

/**
 * The story's three small forms (docs/story.md section 1, CR5), as data and pure rules:
 *
 * - **Character cards**: a portrait, a name and one line of at most 80 characters. The line table is
 *   CareerCards::Cards(); a card is offered by a trigger (a session starting, a goal banked, a crash) and
 *   plays once, ever (FCareerSave::SeenCards). FCareerCardQueue holds what waits: at most one on screen,
 *   at most two waiting, and never in the air.
 * - **Postcards**: one per stop, written home by the Rookie, shown once on the map when the stop opens and
 *   kept in the kite shack's album (FCareerSave::SeenPostcards).
 * - **The Storm Pass**: a slot per stop that gives a stamp.
 *
 * Nothing here draws or saves: UCareerSubsystem owns the queue and the save, the HUD and the menus show
 * them. Portraits and postcard pictures are placeholders drawn by scripts/editor/make_career_art.py.
 */

/** What offers a card. A card with a context only answers that stop, session or tier; one without answers any. */
enum class ECareerCardTrigger : uint8
{
	/** The first career session ever. */
	SeasonStart,
	/** A session starts at a stop (context: the stop): the crew lead's welcome first, then whoever else is about. */
	StopArrive,
	/** A session starts (context: the session). */
	SessionStart,
	/** A goal banked, by tier (context: the stop). */
	GoalWarmUp,
	GoalSolid,
	GoalSick,
	/** The stop's fifth goal: the road goes on (context: the stop that opened). */
	RoadOpen,
	/** The signature challenge is cleared (context: the stop). */
	Stamp,
	/** Brock's clip score for a session is beaten. */
	ClipBeaten,
	/** Brock's stop record is beaten (context: the stop). */
	RecordBeaten,
	/** His second record, after the credits. */
	RematchBeaten,
	/** A sponsor tier reached (context: the tier). */
	Tier,
	/** A crash in a session (context: the stop). */
	Crash,
	/** The results card's line: a run with a new best or two goals, one goal, or nothing (context: the stop). */
	ResultGreat,
	ResultGood,
	ResultQuiet,
	/** The finale (CR10 offers these): a heat starting, a heat lost, the final won. */
	FinaleHeat,
	FinaleLost,
	FinaleWon
};

/** Somebody with a portrait. */
struct KITESURF_API FCareerCharacter
{
	FName Id;
	FText Name;
	/** Their colour: the name's ink and the ring round the portrait. */
	FLinearColor Colour = FLinearColor::White;
	/** "/Game/Textures/Career/T_Portrait_Mags". */
	FString PortraitPath() const;
};

/** One line of the table. */
struct KITESURF_API FCareerCard
{
	FName Id;
	FName Character;
	ECareerCardTrigger Trigger = ECareerCardTrigger::SeasonStart;
	/** A stop, session or tier id; None answers any. */
	FName Context;
	FText Line;
};

/** A postcard home. */
struct KITESURF_API FCareerPostcard
{
	FName Id;
	/** The stop it is sent from: it arrives when that stop is open. None: there from the start (the bet). */
	FName StopId;
	/** The stop whose picture it carries. */
	FName PictureStop;
	FText Title;
	/** The Rookie's two lines. */
	FText Note1;
	FText Note2;
	/** "/Game/Textures/Career/T_Postcard_MirrorLagoon". */
	FString PicturePath() const;
};

/** A postcard as the album shows it. */
struct KITESURF_API FCareerAlbumEntry
{
	const FCareerPostcard* Postcard = nullptr;
	/** It has been shown and is kept; otherwise the album shows an empty place. */
	bool bInAlbum = false;
	/** Its stop has its stamp. */
	bool bStamp = false;
};

/** A slot of the Storm Pass. */
struct KITESURF_API FCareerPassSlot
{
	FName StopId;
	FText Title;
	/** "ML": what the slot is marked with. */
	FString Short;
	bool bStamped = false;
	/** The stop is on the road as it ships; the rest are drawn faint. */
	bool bOnRoad = false;
};

/**
 * The cards waiting to be shown and the one on screen. One at a time; at most MaxWaiting wait and a further
 * offer is turned down; a card is never on screen while the rider is in the air (Tick's bCanShow false takes
 * it off at once). A card taken off before it could be read comes back after the landing.
 */
struct KITESURF_API FCareerCardQueue
{
	static constexpr int32 MaxWaiting = 2;
	/** A line of up to 40 characters stays this long; longer ones get SecondsPerCharacter for each one over. */
	static constexpr float ShowSeconds = 3.0f;
	static constexpr float SecondsPerCharacter = 0.04f;
	/** A card on screen for less than this when the rider takes off is shown again. */
	static constexpr float MinReadSeconds = 1.2f;
	/** Between two cards. */
	static constexpr float GapSeconds = 0.8f;

	/** How long a line of Characters stays up. */
	static float Duration(int32 Characters);

	/**
	 * Adds a card to wait. False, with nothing changed, for no id, a card in Seen, one already waiting or on
	 * screen, or a full queue.
	 */
	bool Enqueue(FName CardId, TConstArrayView<FName> Seen);

	/**
	 * Advances by Dt. bCanShow: the rider is on the water in a running session and nothing else has the
	 * screen. Returns the card that came on screen in this step (the caller marks it seen), else None.
	 */
	FName Tick(float Dt, bool bCanShow);

	/** The card on screen; None when there is none. */
	FName GetShowing() const { return Showing; }
	/** Seconds the card has been on screen, and how long it stays. */
	float GetAge() const { return Age; }
	float GetLife() const { return Life; }
	const TArray<FName>& GetWaiting() const { return Waiting; }

	/** Takes the card on screen off (a tap). */
	void Dismiss();
	/** The first card waiting, removed from the queue; None when none waits. */
	FName PopWaiting();
	/** Takes a waiting card out of the queue. False when it does not wait. */
	bool RemoveWaiting(FName CardId);
	void Reset();

private:
	TArray<FName> Waiting;
	FName Showing;
	float Age = 0.0f;
	float Life = 0.0f;
	float Gap = 0.0f;
};

namespace CareerCards
{
	/** A line is at most this long (docs/story.md section 1). */
	inline constexpr int32 MaxLineLength = 80;

	inline const FName Mags(TEXT("Mags"));
	inline const FName Tiny(TEXT("Tiny"));
	inline const FName Brock(TEXT("Brock"));
	inline const FName Dredge(TEXT("Dredge"));
	inline const FName Pip(TEXT("Pip"));
	inline const FName Buzz(TEXT("Buzz"));
	inline const FName Coco(TEXT("Coco"));
	inline const FName CaptainOdd(TEXT("CaptainOdd"));
	inline const FName BigSven(TEXT("BigSven"));
	inline const FName LouAndLou(TEXT("LouAndLou"));
	inline const FName ThirdJudge(TEXT("ThirdJudge"));
	inline const FName Rookie(TEXT("Rookie"));

	/** The first postcard: the bet. */
	inline const FName BetPostcard(TEXT("TheBet"));

	KITESURF_API const TArray<FCareerCharacter>& Characters();
	KITESURF_API const FCareerCharacter* FindCharacter(FName Id);

	/** The line table, in the order cards of one trigger are played. */
	KITESURF_API const TArray<FCareerCard>& Cards();
	KITESURF_API const FCareerCard* FindCard(FName Id);

	/**
	 * The card a trigger plays next: the first not in Seen that is written for Context, else the first not in
	 * Seen written for any context. Null when all of them have been played: nothing repeats.
	 */
	KITESURF_API const FCareerCard* NextCard(ECareerCardTrigger Trigger, FName Context, TConstArrayView<FName> Seen);

	/** The trigger of a goal's tier. */
	KITESURF_API ECareerCardTrigger GoalTrigger(ECareerTier Tier);
	/** The results card's trigger for a run: great with a new best or two goals banked, good with one, else quiet. */
	KITESURF_API ECareerCardTrigger ResultTrigger(int32 GoalsBankedThisRun, bool bNewBest);

	/**
	 * Whether a card that never got its time on the water may be the results card's line: news of the run (a
	 * goal, the road, a stamp, Brock's clip or record, a tier), not a welcome, a session's brief or a crash.
	 */
	KITESURF_API bool SuitsResults(ECareerCardTrigger Trigger);

	/** "COCO  ·  Height is nice. Style is nicer. Grab something.": a card as one line of text (the results card). */
	KITESURF_API FString OneLine(const FCareerCard& Card);

	KITESURF_API const TArray<FCareerPostcard>& Postcards();
	KITESURF_API const FCareerPostcard* FindPostcard(FName Id);
	/** The postcard has been sent: the bet always, a stop's when the stop is open. */
	KITESURF_API bool IsPostcardEarned(const FCareerSave& Save, const FCareerPostcard& Postcard, const FCareerData& Data);
	/** The first postcard sent and not yet shown; null when there is none. */
	KITESURF_API const FCareerPostcard* NextPostcard(const FCareerSave& Save, const FCareerData& Data);
	/** Every postcard in order, kept or still an empty place. */
	KITESURF_API TArray<FCareerAlbumEntry> BuildAlbum(const FCareerSave& Save, const FCareerData& Data);
	/** "POSTCARDS 2 / 6". */
	KITESURF_API FText AlbumText(const FCareerSave& Save, const FCareerData& Data);

	/** The Storm Pass: a slot per stop that gives a stamp (every stop but the finale), in road order. */
	KITESURF_API TArray<FCareerPassSlot> BuildPass(const FCareerSave& Save, const FCareerData& Data);
	/** "STORM PASS 1 / 2": stamps of the stops on the road. */
	KITESURF_API FText PassText(const FCareerSave& Save, const FCareerData& Data);
}
