#pragma once

#include "CoreMinimal.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerTypes.h"

class UCanvas;
class UTexture;
struct FCareerCard;
struct FKiteHUDLayout;

/**
 * The career session's HUD (docs/story.md section 7, CR3): Buzz's battery and the goal pips at the top
 * centre, the bank lines for the notice lane, the goal list of the pause menu and the results card. As the
 * kite school's LessonHUD: a plain input read from the director (CareerHUD::Gather; tests fill it by hand),
 * a view of texts and states (BuildView), geometry that needs no Canvas (ComputeRow, ComputeCard) and the
 * drawing. AKiteSurfHUD owns the timing, the notices and the card's buttons.
 */

/** What the results card's pills do. */
enum class ECareerCardAction : uint8
{
	/** The session again from its set-up (ACareerSessionDirector::Retry). */
	Retry,
	/** The stop's next session with goals to bank (UCareerSubsystem::StartSession). */
	Next,
	/** Leaves the water for the map (UCareerSubsystem::OpenMap). */
	Map
};

struct FCareerCardButton
{
	ECareerCardAction Action = ECareerCardAction::Retry;
	FString Label;
	/** The one most players want next: drawn gold. */
	bool bPrimary = false;
};

/** One goal as the HUD reads it. */
struct FCareerHUDGoal
{
	FName Id;
	FString Title;
	ECareerTier Tier = ECareerTier::WarmUp;
	/** Banked in the career, in this run or an earlier one. */
	bool bBanked = false;
	bool bBankedThisRun = false;
	/** The goal's number in this run and what it has to reach (FCareerGoalState); Target 0 for a goal with no single number. */
	float Value = 0.0f;
	float Target = 0.0f;
	/** A goal counted in whole steps at landings ("Three different grabs"): its progress gets a line when it changes. */
	bool bCounts = false;
};

/** Everything the session HUD shows, read once a frame. */
struct KITESURF_API FCareerHUDInput
{
	ECareerSessionPhase Phase = ECareerSessionPhase::Idle;
	FString StopTitle;
	FString SessionTitle;
	float BatteryLeft = 0.0f;
	float BatterySeconds = 0.0f;
	/** The run's best-three total. */
	float Score = 0.0f;
	/** The course's progress ("GATE 2/6"), empty without a course (CR7). */
	FString CourseLine;
	/** The fault that ended the run early ("Dragged onto the sand. Run over."), empty when the battery did (CR7). */
	FString FaultLine;
	TArray<FCareerHUDGoal> Goals;
	/** The counting jumps, best first: "Back roll  6.2 m  14.1". */
	TArray<FString> CountingJumps;
	bool bNewBest = false;
	bool bHadPreviousBest = false;
	float PreviousBest = 0.0f;
	/** Followers when the run started and now. */
	int32 FollowersBefore = 0;
	int32 FollowersNow = 0;
	/** The sponsor tier's title then and now. */
	FString TierBefore;
	FString TierNow;
	/** Brock's record for the session's score, when he holds one. */
	bool bHasRival = false;
	float RivalValue = 0.0f;
	FString RivalUnit;
	/** The stop has another session with goals to bank. */
	bool bHasNext = false;
	/** The rider is in the air, or the jump's readout and trick card are still up: nothing new is shown. */
	bool bAirborne = false;
	/** The results card's character line (CR5): who says it and what; empty for none. */
	FString CharacterName;
	FString CharacterLine;
};

/** A goal's pip: one per goal, in the session's order (Warm-up, Solid, Sick). */
struct FCareerPip
{
	ECareerTier Tier = ECareerTier::WarmUp;
	bool bFilled = false;
	bool bThisRun = false;
};

/** A goal's line in the pause menu. */
struct FCareerGoalLine
{
	FString Tier;
	FString Title;
	bool bBanked = false;
	/** "BANKED", or the best so far this run ("2 / 3", "1.2 / 3"), or empty. */
	FString Status;
};

struct KITESURF_API FCareerHUDView
{
	// --- The row at the top centre, while the battery runs. ---
	bool bRow = false;
	/** "2:14". */
	FString Clock;
	/** 0..1 of the battery left. */
	float BatteryFraction = 0.0f;
	/** The last ten seconds and overtime. */
	bool bHurry = false;
	/** "12.3 pts". */
	FString Score;
	TArray<FCareerPip> Pips;

	// --- The pause menu's goal list, whenever a session is on. ---
	/** "MIRROR LAGOON  ·  Something with a grab". */
	FString PauseTitle;
	TArray<FCareerGoalLine> PauseGoals;

	// --- The results card: the battery is dead and the rider is on the water. ---
	bool bCard = false;
	FString CardCaption;
	/** "CLIP  42.3". */
	FString CardScore;
	bool bNewBest = false;
	/** "NEW BEST", "Best 51.0" or "First clip here". */
	FString CardBest;
	/** "1  Back roll  6.2 m  14.1", up to three; "No jumps counted". */
	TArray<FString> CardJumps;
	/** "BANKED  Jump 3 m, Any grab"; empty when the run banked nothing new. */
	FString CardGoals;
	/** "GOALS 2 / 4". */
	FString CardGoalCount;
	/** "+1,240 followers  ·  12,480 total", counting up. */
	FString CardFollowers;
	/** "NEW SPONSOR TIER: Local Hero"; empty when the tier did not change. */
	FString CardTier;
	bool bRival = false;
	bool bRivalBeaten = false;
	/** How far along the bar the run's score and Brock's record are, 0..1. */
	float RivalScoreFraction = 0.0f;
	float RivalMarkFraction = 1.0f;
	/** "YOU 42.3" and "BROCK 75.0 pts". */
	FString RivalYou;
	FString RivalBrock;
	/** The character line under the followers: "COCO" and "Golden. Somebody frame that."; empty for none. */
	FString CardCharacterName;
	FString CardCharacterLine;
	TArray<FCareerCardButton> CardButtons;

	/** The card's texts top to bottom (tests, logs). */
	TArray<FString> CardLines() const;
};

/** Where the row goes on the HUD's Canvas (pixels). */
struct FCareerRowGeometry
{
	/** The glass behind the battery, the clock, the score and the pips; invalid when no row shows. */
	FBox2D Box = FBox2D(ForceInit);
	FBox2D Battery = FBox2D(ForceInit);
	TArray<FVector2D> PipCentres;
	float PipRadius = 0.0f;

	bool IsValid() const { return Box.bIsValid; }
};

/** Where the results card and its pills go on the HUD's Canvas (pixels). */
struct FCareerCardGeometry
{
	FBox2D Card = FBox2D(ForceInit);
	/** One per FCareerHUDView::CardButtons, in its order. */
	TArray<FBox2D> Buttons;
	/** The rival bar's track; invalid when the card has none. */
	FBox2D RivalBar = FBox2D(ForceInit);
	/** The smallest text on the card as drawn (Canvas pixels), after it was shrunk to fit the screen. */
	float SmallestText = 0.0f;
	/** The landscape phone's two-column card (the score and goals left, the jumps, followers and Brock's bar right). */
	bool bTwoColumns = false;
	/** Each text line's box as laid out, top to bottom per column (tests). */
	TArray<FBox2D> TextBoxes;

	bool IsValid() const { return Card.bIsValid; }
};

/**
 * A character card on the water (docs/story.md section 7, CR5): a round portrait, a name and one line, small,
 * low on the screen just left of the rider's column and above the jump guide's row: clear of the rider, the
 * guide's pill, the trick card at the top, the battery row and the touch controls; the notices move right of
 * it. Up only while FCareerCardQueue has a card on screen, which it never has in the air.
 */
struct KITESURF_API FCareerCharacterCardView
{
	bool bVisible = false;
	FName CardId;
	FName Character;
	FString Name;
	FString Line;
	FLinearColor Colour = FLinearColor::White;
	/** Fades in and out at the ends of its time. */
	float Alpha = 1.0f;
};

/** Where the character card goes on the HUD's Canvas (pixels). */
struct FCareerCharacterCardGeometry
{
	FBox2D Box = FBox2D(ForceInit);
	FVector2D PortraitCentre = FVector2D::ZeroVector;
	float PortraitRadius = 0.0f;
	/** The line as drawn: one or two rows. */
	TArray<FString> Rows;
	FVector2D NameAt = FVector2D::ZeroVector;
	float NameSize = 0.0f;
	float RowSize = 0.0f;
	float RowHeight = 0.0f;

	bool IsValid() const { return Box.bIsValid; }
};

namespace CareerHUD
{
	/** Text broken at spaces into rows no wider than MaxWidth; the last of MaxRows takes what is left. */
	KITESURF_API TArray<FString> WrapText(const FString& Text, float SizePx, float MaxWidth, int32 MaxRows);

	/** The card on screen as the HUD draws it; not visible for null. Age and Life: FCareerCardQueue's. */
	KITESURF_API FCareerCharacterCardView BuildCharacterCard(const FCareerCard* Card, float Age, float Life);
	/** Design px kept free left of the screen's middle: the rider's column. */
	inline constexpr float CharacterCardRiderGap = 60.0f;
	/** Design px the card stands above the bottom stack's baseline: the jump guide's tallest pill (48 px) and a gap. */
	inline constexpr float CharacterCardLift = 56.0f;
	/**
	 * The card beside the rider: its bottom CharacterCardLift above the bottom-centre stack's baseline
	 * (FKiteHUDLayout::AlertBottomY), so the jump guide's pill has the row under it; its right edge
	 * CharacterCardRiderGap left of the screen's middle; its left end past the touch controls and gauges at that
	 * height. The line wraps to two rows and shrinks before it would leave that stretch.
	 */
	KITESURF_API FCareerCharacterCardGeometry ComputeCharacterCard(const FCareerCharacterCardView& View, const FKiteHUDLayout& Layout);
	/** Draws it (Portrait may be null: the ring and the initial alone). */
	KITESURF_API FCareerCharacterCardGeometry DrawCharacterCard(UCanvas* Canvas, const FCareerCharacterCardView& View, const FKiteHUDLayout& Layout, UTexture* Portrait);

	/** How long the followers take to count up on the card (s). */
	inline constexpr float FollowerCountSeconds = 1.2f;

	/** The director's session as the HUD reads it; Idle when Director is null or has no session. */
	KITESURF_API FCareerHUDInput Gather(const ACareerSessionDirector* Director);

	/** ResultsAge: seconds the results card has been up (the followers count up over FollowerCountSeconds). */
	KITESURF_API FCareerHUDView BuildView(const FCareerHUDInput& Input, float ResultsAge = 1000.0f);

	/** "2:14"; never negative. */
	KITESURF_API FString FormatClock(float Seconds);
	/** "12,480". */
	KITESURF_API FString FormatCount(int32 Value);
	/** A goal's number: whole when it is ("3"), else one decimal ("1.2"). */
	KITESURF_API FString FormatValue(float Value);
	/** The followers shown Age seconds into the count: 0 at first, Gained from FollowerCountSeconds on, eased. */
	KITESURF_API int32 CountUp(int32 Gained, float AgeSeconds);

	/**
	 * The notice for a counted goal whose number went up at a landing without banking it, "Three different
	 * grabs  2 / 3"; empty for a goal that does not count, did not move, or is met or banked.
	 */
	KITESURF_API FString ProgressLine(const FCareerHUDGoal& Goal, float PreviousValue);

	/** The row centred at the layout's top, clear of the touch controls (FKiteHUDLayout::PlaceCentred). */
	KITESURF_API FCareerRowGeometry ComputeRow(const FCareerHUDView& View, const FKiteHUDLayout& Layout);
	/** Draws the row; returns its geometry (invalid when the view has none). PipPop 0..1 swells the pips banked this run. */
	KITESURF_API FCareerRowGeometry DrawRow(UCanvas* Canvas, const FCareerHUDView& View, const FKiteHUDLayout& Layout, float PipPop = 0.0f);

	/**
	 * The results card, centred in the band the touch controls leave free, its pills at least MinButtonHeight
	 * tall in one row; the text shrinks to fit the band and the screen's height.
	 */
	KITESURF_API FCareerCardGeometry ComputeCard(const FCareerHUDView& View, const FKiteHUDLayout& Layout, float MinButtonHeight);
	KITESURF_API FCareerCardGeometry DrawCard(UCanvas* Canvas, const FCareerHUDView& View, const FKiteHUDLayout& Layout, float MinButtonHeight, TConstArrayView<bool> Pressed = TConstArrayView<bool>());
}
