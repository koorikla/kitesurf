#pragma once

#include "CoreMinimal.h"

class AKiteRiderPawn;
struct FKiteHUDLayout;

/**
 * The jump guide (docs/jumping.md, "Jump guide"): a small cue on the riding HUD that walks a rider
 * through a big jump. BUILD: ride fast with the kite low and hold JUMP to load the edge. SEND: steer
 * the kite up towards 12. POP: let go of JUMP while the kite is still short of 12 and the lines are
 * loaded. Settings > JUMP GUIDE switches it off; kitesurf.HUD.JumpGuide overrides the setting.
 *
 * The numbers come from the pop sweep in the headless harness (KiteSurf.Jump.GuideWindowFindsMaxPop,
 * Tests/JumpGuideSweep.h), not from the tunables: change the pop and that test says where the window went.
 */
enum class EJumpGuideStage : uint8
{
	/** Nothing drawn: off, in the air, crashed, floating, in a lesson. */
	Hidden,
	/** Riding: speed, a low kite, an upwind edge and JUMP held fill the meter. */
	Build,
	/** Loaded: the kite is to be steered up towards 12; the meter is the lines loading the edge. */
	Send,
	/** The window where letting go of JUMP gives close to the biggest jump. */
	Pop,
	/** The kite has gone past the window with the edge still loaded: a pop now is smaller, holding on smaller still. */
	Late
};

/** What the guide reads off the ride each frame; built by KiteJumpGuide::ReadRide, or by hand in tests. */
struct KITESURF_API FJumpGuideInput
{
	/** Settings > JUMP GUIDE (or the console variable). */
	bool bEnabled = true;
	/** Up on the board on the water with the kite flying: not in the air, landing, crashing or floating. */
	bool bRiding = false;
	/** A kite school lesson is on screen with its own prompts. */
	bool bLesson = false;
	float SpeedKnots = 0.0f;
	float WindKnots = 0.0f;
	/** The board's heading upwind of the beam reach (deg); negative when it runs off downwind. */
	float UpwindOfBeamDeg = 0.0f;
	/** The kite's clock position, positive on the side the rider is riding towards, 0 at 12 (deg). */
	float KiteClockDeg = 0.0f;
	/** JUMP is held: the loaded crouch. */
	bool bLoadHeld = false;
	/** How long it has been held without a break (s). */
	float LoadHeldSeconds = 0.0f;
	/** UBoardMovementComponent::LoadTearOffSeconds: a load held this long is not torn free by the lines. */
	float LoadTearOffSeconds = 2.0f;
	/** What the lines have loaded the edge with, in the rider's body weights (UBoardMovementComponent::GetHeldEdgeLoad). */
	float EdgeLoadBW = 0.0f;
};

/** What the HUD draws. */
struct KITESURF_API FJumpGuideView
{
	EJumpGuideStage Stage = EJumpGuideStage::Hidden;
	/** The fill meter, 0..1: how ready the jump is while building, how loaded the lines are while sending. */
	float Meter = 0.0f;
	/** The one short line: "RIDE UPWIND", "SEND KITE TO 12", "POP!". */
	FString Hint;

	bool IsVisible() const { return Stage != EJumpGuideStage::Hidden; }
};

namespace KiteJumpGuide
{
	// The POP window, from the sweep (9 m^2 in 20 and 30 kn; docs/jumping.md has the table). The best
	// pop is with the kite 20 to 30 deg short of 12; it opens a little early because a thumb answers a
	// flash a moment late, and a pop there is still within a fifth of the best.
	/** The window opens as the sent kite climbs past this clock position on the riding side (deg). */
	constexpr float PopMaxClockDeg = 36.0f;
	/** And closes as it passes this one: later the board has slowed and the kite is nearly over the top. */
	constexpr float PopMinClockDeg = 10.0f;
	/** The lines must have loaded the edge with this many body weights. */
	constexpr float PopMinEdgeLoadBW = 1.9f;
	/** Past the window, a pop is still called for while the edge holds this much. */
	constexpr float LateMinEdgeLoadBW = 1.0f;

	/** With JUMP held, a kite above this clock position has been sent, whatever the meter says. */
	constexpr float SentClockDeg = 40.0f;
	/** The kite low enough for a full send: from 25 deg (none of the meter's kite share) to 45 deg (all of it). */
	constexpr float KiteHighClockDeg = 25.0f;
	constexpr float KiteLowClockDeg = 45.0f;
	/** Board speed that fills the meter's speed share, as a share of the wind, and its cap (kn; the pop's own PopFullSpeedKnots). */
	constexpr float FullSpeedShareOfWind = 0.6f;
	constexpr float FullSpeedCapKnots = 20.0f;
	/** The heading upwind of the beam reach that fills the meter's edge share (deg): 10 to 20 deg adds 8 to 16% of height. */
	constexpr float FullUpwindDeg = 10.0f;
	/** The meter's shares: half is the ride (speed, kite, upwind), half is JUMP held for LoadTearOffSeconds. */
	constexpr float SpeedShare = 0.25f;
	constexpr float KiteShare = 0.15f;
	constexpr float UpwindShare = 0.10f;
	constexpr float HoldShare = 0.50f;

	/** The state machine: pure, no world. */
	KITESURF_API FJumpGuideView Evaluate(const FJumpGuideInput& Input);

	/** The ride as the guide reads it. bEnabled and bLesson are left for the caller. */
	KITESURF_API FJumpGuideInput ReadRide(const AKiteRiderPawn* RiderPawn);

	/** kitesurf.HUD.JumpGuide: 1 on, 0 off, -1 (the default) what bSetting says (Settings > JUMP GUIDE). */
	KITESURF_API bool IsEnabled(bool bSetting);

	/** The cue's content size in Canvas pixels for a hint of TextSize: the line with the meter under it, padded. */
	KITESURF_API FVector2D ContentSize(const FKiteHUDLayout& Layout, const FVector2D& TextSize);

	/**
	 * Where the cue goes: the lowest thing in the bottom-centre stack (FKiteHUDLayout::AlertBottomY), inside
	 * the band the touch controls leave free at its height (CentreBand), narrowed to it when wider. Notices
	 * and alerts stack above it.
	 */
	KITESURF_API FBox2D Place(const FKiteHUDLayout& Layout, const FVector2D& Size);
}
