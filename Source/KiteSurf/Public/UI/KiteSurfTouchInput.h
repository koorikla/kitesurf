#pragma once

#include "CoreMinimal.h"
#include "KiteMotionBar.h"
#include "KiteSurfTouchInput.generated.h"

/**
 * The phone's on-screen controls (the board stick, which is also the bar; JUMP; the trick buttons) and its tilt bar, as pure logic: no engine state, so every rule
 * here is covered by KiteSurf.Touch.* tests. UKiteSurfTouchControls (KiteSurfTouchControls.h) owns
 * one FKiteTouchModel and one FKiteTiltBar, draws them, and feeds what they produce into the same
 * Enhanced Input actions the gamepad drives (KiteTouch::InjectFrame).
 */

/** How the kite is flown on a touch screen. */
UENUM(BlueprintType)
enum class EKiteTouchKiteMode : uint8
{
	/** Hold the phone like the bar: roll it to steer. The power is the board stick's up and down, or the phone's pitch (EKiteTouchPowerMode). */
	Tilt,
	/** A floating stick under the right thumb: sideways steers, down pulls the bar in (the right stick's mapping). */
	Drag,
};

/** Where the bar's power comes from on a touch screen. */
UENUM(BlueprintType)
enum class EKiteTouchPowerMode : uint8
{
	/**
	 * The board stick's up and down: the left thumb pulled down brings the bar in, pushed up lets it out,
	 * and off the stick the bar settles at the riding power (FKiteTouchModel::GetPowerStickBar). The phone's
	 * pitch does nothing. Index 0: saves from when this was the power slider (or the JUMP stick) load as it.
	 */
	Stick,
	/** The phone's pitch: tip its top edge towards you to pull the bar in (in Drag mode, the kite stick pulled down). The board stick's up and down is the rider's weight. */
	Tilt,
};

/** The device the player used last, which decides whether the on-screen controls show. */
enum class EKiteInputDevice : uint8
{
	Unknown,
	Touch,
	Gamepad,
	KeyboardMouse,
};

/**
 * The on-screen buttons. The trick buttons are contextual (FKiteTouchModel::IsButtonShown): the
 * grabs and the one-footer only in the air, the hook only on the water, the pass only unhooked where
 * a pass can be made. The rotation modifier (IA_Rotate) has no button: the board stick touched down
 * while loading or in the air holds it (FKiteTouchModel::IsBoardStickTrick) and rotates with its
 * sideways throw; its up and down stays the bar.
 */
enum class EKiteTouchButton : uint8
{
	/** IA_Jump, a plain button: held on the water the edge loads, let go the pop (a tap is a small hop); held in the air, the tuck. */
	Jump,
	/** Air: the front hand grab (IA_GrabFront); the board stick picks the zone while it is held. With GrabBack, the board-off. */
	GrabFront,
	/** Air: the back hand grab (IA_GrabBack). */
	GrabBack,
	/** Air: the back foot out of its strap while held (IA_OneFoot). */
	OneFoot,
	/** Unhooked, in the air or riding blind or toeside: the handle pass (IA_Pass), a tap. */
	Pass,
	/** On the water: unhook or hook back in (IA_Hook), held for FKiteTouchModel::HookHoldSeconds so a stray touch does not unhook. */
	Hook,
	/** The pause menu (IA_Pause). */
	Pause,
	/** Takes the way the phone is held now as level, bar in the middle (the tilt bar's recentre). */
	Recentre,
	Count
};

/**
 * What the touch controls need to know about the rider to show the right buttons: set every frame
 * by UKiteSurfTouchControls from the pawn, before the frame is read.
 */
struct FKiteTouchRiderContext
{
	bool bAirborne = false;
	bool bHooked = true;
	/** A handle pass can be made now: unhooked with the bar in the hands, and in the air or riding blind or toeside. */
	bool bPassAvailable = false;
	/** The bar was pulled from the hands: nothing to hook into until the reset. */
	bool bBarLost = false;
	/**
	 * +1 when the rider's back is on the right of the screen, -1 on the left (AKiteRiderPawn::GetScreenBackSign):
	 * which way on the board stick is towards the rider's back, for the grab zones picked by its sideways throw.
	 */
	float ScreenBackSign = 1.0f;
};

/** What the touch controls ask of the rider this frame, in the gamepad's terms. */
struct FKiteTouchFrame
{
	/**
	 * The left stick: X turns the board (IA_Edge), Y up puts weight on the nose (IA_WeightShift). -1..1.
	 * With the power on the board stick (EKiteTouchPowerMode::Stick) the thumb's up and down is always the
	 * bar, never this. A riding touch's Y is 0, or the tail weight of a load while JUMP is held on the water
	 * (KiteTouchSizes::LoadTailWeight). A trick touch gives its sideways throw alone (KiteTouch::TrickStickX,
	 * Y 0): the roll or spin. While a grab is held in the air the sideways throw picks the zone and Y is made
	 * from it (FKiteTouchModel::ConsumeFrame). With the power on the phone's pitch the stick's Y is the thumb's.
	 */
	FVector2D BoardStick = FVector2D::ZeroVector;
	/** IA_Steer, -1..1: right is positive. */
	float Steer = 0.0f;
	/** IA_Sheet, -1..1: positive pulls the bar in (power), as the right stick pulled back. The tilt's or the kite stick's; the board stick's power does not use it. */
	float Sheet = 0.0f;
	bool bJump = false;
	/** IA_Rotate: held while the board stick is a trick touch (touched down while loading or in the air). */
	bool bRotate = false;
	bool bGrabFront = false;
	bool bGrabBack = false;
	bool bOneFoot = false;
	/** One-shots: true on the frame the button went down. */
	bool bPausePressed = false;
	bool bRecentrePressed = false;
	bool bHookPressed = false;
	bool bPassPressed = false;
};

/**
 * Where everything is, in the overlay's local units (Slate units, y down). Built by
 * KiteTouch::ComputeLayout from the view size, the safe-area insets and the units per millimetre,
 * so the controls are the same physical size on a 6.1-inch phone and a 13-inch tablet.
 */
struct FKiteTouchLayout
{
	FVector2D ViewSize = FVector2D::ZeroVector;
	/** The safe area: inside the notch / Dynamic Island and above the home indicator. */
	FBox2D Safe = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	/** A touch that lands here and on no button starts the board stick (left) or the kite stick (right, Drag mode). */
	FBox2D LeftZone = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	FBox2D RightZone = FBox2D(FVector2D::ZeroVector, FVector2D::ZeroVector);
	/**
	 * The board stick's fixed centre, in the bottom left corner where the left thumb rests: the stick's
	 * deflection is always the thumb's offset from here, wherever in LeftZone it lands. A full throw
	 * (StickRadius) round it is inside the safe area in every direction.
	 */
	FVector2D BoardStickHome = FVector2D::ZeroVector;
	/** Where the idle kite stick (Drag mode) is drawn, a hint: that stick floats to wherever the thumb lands in RightZone. */
	FVector2D KiteStickHome = FVector2D::ZeroVector;
	/** The sticks' throw: the thumb this far from the stick's centre is full deflection. */
	float StickRadius = 0.0f;
	/** The idle kite stick's drawn ring: smaller than the throw, a quiet hint. */
	float StickIdleRadius = 0.0f;
	FVector2D ButtonCentre[static_cast<int32>(EKiteTouchButton::Count)];
	/** The drawn radius of each button. */
	float ButtonRadius[static_cast<int32>(EKiteTouchButton::Count)];
	/** The spot between the two grab buttons: a thumb landing within GrabChordRadius of it presses both (the board-off). */
	FVector2D GrabChordCentre = FVector2D::ZeroVector;
	float GrabChordRadius = 0.0f;
	/** How far past its drawn edge a button still takes a touch. */
	float HitSlop = 0.0f;
	float UnitsPerMm = 1.0f;

	FKiteTouchLayout();

	const FVector2D& Centre(EKiteTouchButton Button) const { return ButtonCentre[static_cast<int32>(Button)]; }
	float Radius(EKiteTouchButton Button) const { return ButtonRadius[static_cast<int32>(Button)]; }
	bool IsValid() const { return ViewSize.X > 1.0 && ViewSize.Y > 1.0; }

	/** The square round a button's drawn circle (local units). */
	KITESURF_API FBox2D ButtonRect(EKiteTouchButton Button) const;
	/**
	 * JUMP's drawn square, in the bottom right corner under the right thumb. The contextual trick buttons are
	 * placed from it (KiteTouch::PlaceTrickButtons), so anything that moves JUMP moves them with it.
	 */
	FBox2D JumpRect() const { return ButtonRect(EKiteTouchButton::Jump); }
	/** II and LEVEL together: the system buttons, stacked in the top left corner. */
	KITESURF_API FBox2D SystemRect() const;
	/** JUMP and every trick button round it, shown now or not: the right thumb's cluster. */
	KITESURF_API FBox2D RightThumbRect() const;
};

/** Physical sizes of the controls (mm). Apple's minimum touch target is 44 pt, about 7 mm on a phone. */
namespace KiteTouchSizes
{
	constexpr float StickRadiusMm = 11.0f;
	/**
	 * Where the bar rests with the power on the board stick: the stick's centre and a thumb off the stick
	 * are this riding power, not the middle (AKiteSurfGameMode::StartSheet).
	 */
	constexpr float RidePower = 0.7f;
	/** The part of the board stick's throw, up or down, that leaves the bar at RidePower: a carving thumb's drift (2.2 mm). Estimate. */
	constexpr float PowerStickDeadzone = 0.2f;
	/** How fast the bar follows the thumb (throw per second): a quarter of a second for the whole bar. Estimate. */
	constexpr float PowerStickRatePerSec = 4.0f;
	/** How fast the bar settles back to RidePower once the thumb is off the stick: gently, so letting go does not snap the kite's power. Estimate. */
	constexpr float PowerStickReturnRatePerSec = 1.5f;
	/**
	 * The weight on the tail while JUMP is held on the water with the power on the board stick (IA_WeightShift,
	 * -1 fully back): the stick's up and down is the bar there, so the lean back that a load is taught with
	 * (the pop's tail weight bonus) comes with the load. Estimate.
	 */
	constexpr float LoadTailWeight = -0.6f;
	/**
	 * The part of the board stick's sideways throw that does not rotate a trick touch with the power on the
	 * stick: a thumb put down in the air to pull the bar in or let it out drifts sideways without turning the
	 * rider (2.75 mm). Estimate.
	 */
	constexpr float TrickStickDeadzone = 0.25f;
	/** The board stick's fixed centre is at least this far from the screen's side and bottom edges: room for the thumb round a full throw. */
	constexpr float BoardStickFromSideMm = 24.0f;
	constexpr float BoardStickFromBottomMm = 19.0f;
	/** JUMP, the main action: 20 mm across, a solid disc under the right thumb. */
	constexpr float JumpRadiusMm = 10.0f;
	/** The trick buttons round JUMP: 11 mm across, well above the 44 pt target. */
	constexpr float SmallRadiusMm = 5.5f;
	/** II and LEVEL, small round icons in the top left corner: 7.2 mm across, just over the 44 pt target. */
	constexpr float TopRadiusMm = 3.6f;
	/** Between II and LEVEL. */
	constexpr float SystemGapMm = 2.0f;
	/** The idle kite stick's drawn ring (the throw is StickRadiusMm). */
	constexpr float StickIdleRadiusMm = 6.0f;
	/**
	 * Where a thumb rests holding a phone in landscape, from the screen's side and bottom edges: JUMP's
	 * centre sits at least this far in (further when the safe area needs it).
	 */
	constexpr float ThumbFromSideMm = 20.0f;
	constexpr float ThumbFromBottomMm = 17.0f;
	/** The least room between a corner control and the safe area's edge. */
	constexpr float CornerMarginMm = 3.0f;
	constexpr float HitSlopMm = 2.5f;
	constexpr float EdgeMarginMm = 4.0f;
	constexpr float GapMm = 2.5f;
	/** Where the trick buttons sit round JUMP (deg, counter-clockwise from right, y up): the inner arc. */
	constexpr float GrabBackArcDeg = 100.0f;
	constexpr float GrabFrontArcDeg = 150.0f;
	constexpr float OneFootArcDeg = 200.0f;
	/** The outer arc. HOOK takes the one-footer's slot: one is for the water, the other for the air. */
	constexpr float PassArcDeg = 125.0f;
	/** How far the both-grabs spot reaches into each grab button, as a fraction of its radius, past the gap between them. */
	constexpr float GrabChordReach = 0.3f;
	/** Apple HIG's minimum hit target, 44 pt, on a phone (163 pt per inch at 1x). */
	constexpr float MinTargetMm = 44.0f / 163.0f * 25.4f;
}

/**
 * The touch controls' labels, as the height of the type (its em) in mm on the glass, so they read the same on
 * every screen. Nothing is below MinMm, which is 9.7 pt on an iPhone 17 Pro, over the HUD's caption floor
 * (KiteHUDType::PhoneMinCaptionPt): the labels are drawn at FontSize, which rounds up to the floor.
 */
namespace KiteTouchLabel
{
	constexpr float MinMm = 1.6f;
	/** BOARD (TRICK idle in the air), KITE and POWER 70: the idle hints round the sticks, dimmed. */
	constexpr float HintMm = 1.6f;
	/** BOTH, outside the grab chord. */
	constexpr float BothMm = 1.6f;
	/** LEVEL, inside its small top icon. */
	constexpr float LevelMm = 1.6f;
	/** HOOK IN / UNHOOK inside its button (longer words than the other trick buttons). */
	constexpr float HookMm = 1.6f;
	/** GRAB F, GRAB B, 1 FOOT, PASS inside their buttons. */
	constexpr float ButtonMm = 1.9f;
	/** TRICK by the board stick while a trick touch is held. */
	constexpr float TrickHeldMm = 2.0f;
	/** JUMP / LOAD / TUCK on the big disc. */
	constexpr float JumpMm = 3.0f;

	/** The Slate font size for a label HeightMm tall at UnitsPerMm (Slate units are 1/0.75 of the font size), whole, never under MinMm. */
	inline float FontSize(float HeightMm, float UnitsPerMm)
	{
		const float Wanted = FMath::RoundToFloat(HeightMm * UnitsPerMm * 0.75f);
		const float Floor = FMath::CeilToFloat(MinMm * UnitsPerMm * 0.75f - 0.001f);
		return FMath::Max3(Wanted, Floor, 6.0f);
	}

	/** The type's em in Slate units for a font size from FontSize. */
	inline float EmUnits(float FontSize) { return FontSize / 0.75f; }
}

/**
 * A thumb stick: the thumb's offset from the stick's centre read as a stick with a radial deadzone.
 * Floating (Begin), it centres where the thumb lands and can follow a thumb that goes past its rim.
 * Fixed (BeginFixed), its centre stays where the layout put it and a thumb that lands away from it
 * deflects the stick at once: nothing to lift and drag again.
 */
struct KITESURF_API FKiteTouchStick
{
	float Radius = 60.0f;
	/** Fraction of the throw that reads as nothing. */
	float DeadzoneFraction = 0.12f;
	/** The base follows the thumb past the rim (true) or stays where it landed (false). */
	bool bFollow = true;

	bool IsActive() const { return PointerIndex != INDEX_NONE; }
	int32 GetPointerIndex() const { return PointerIndex; }
	void Begin(int32 InPointerIndex, const FVector2D& At);
	/** Takes the thumb at At with the centre fixed at Centre; the centre never moves while it is held. */
	void BeginFixed(int32 InPointerIndex, const FVector2D& Centre, const FVector2D& At);
	void Move(const FVector2D& At);
	void End();

	/** X right, Y up, length at most 1. Zero when not active. */
	FVector2D GetValue() const;
	const FVector2D& GetOrigin() const { return Origin; }
	/** The thumb from the stick's centre (local units, y down). Zero when not active. */
	FVector2D GetOffset() const { return IsActive() ? Finger - Origin : FVector2D::ZeroVector; }
	/** Where the knob is drawn: the thumb, kept inside the rim. */
	FVector2D GetKnob() const;

private:
	int32 PointerIndex = INDEX_NONE;
	bool bFixed = false;
	FVector2D Origin = FVector2D::ZeroVector;
	FVector2D Finger = FVector2D::ZeroVector;
};

/**
 * The touch controls' state: which finger holds which control. Pointer events come in in the
 * overlay's local units; GetFrame reads what they add up to.
 */
class KITESURF_API FKiteTouchModel
{
public:
	FKiteTouchModel();

	void SetLayout(const FKiteTouchLayout& InLayout);
	const FKiteTouchLayout& GetLayout() const { return Layout; }

	void SetKiteMode(EKiteTouchKiteMode InMode);
	EKiteTouchKiteMode GetKiteMode() const { return KiteMode; }

	/** Where the power comes from: the board stick's up and down (the default) or the phone's pitch. */
	void SetPowerMode(EKiteTouchPowerMode InMode);
	EKiteTouchPowerMode GetPowerMode() const { return PowerMode; }

	/** The rider's state, which decides the contextual buttons. Lets go of a held button that hides. */
	void SetRiderContext(const FKiteTouchRiderContext& InContext);
	const FKiteTouchRiderContext& GetRiderContext() const { return Context; }

	/** True when the touch landed on a control (the overlay then keeps it). */
	bool PointerDown(int32 PointerIndex, const FVector2D& At);
	bool PointerMove(int32 PointerIndex, const FVector2D& At);
	bool PointerUp(int32 PointerIndex, const FVector2D& At);
	/** Lets go of everything, as when the controls hide or the game pauses. */
	void ReleaseAll();

	/** Time for the held buttons: HOOK fires once it has been held HookHoldSeconds. */
	void AdvanceTime(float DeltaSeconds);

	/** How long HOOK must be held to unhook or hook in (s): a stray touch must not unhook the rider. */
	static constexpr float HookHoldSeconds = 0.3f;
	/** HOOK's hold so far, 0..1, for drawing; 0 when not held or once it has fired. */
	float GetHookHoldFraction() const;

	/** What the controls ask for now. The one-shots are reported once, then cleared. */
	FKiteTouchFrame ConsumeFrame();

	bool IsHeld(EKiteTouchButton Button) const { return ButtonPointer[static_cast<int32>(Button)] != INDEX_NONE; }
	const FKiteTouchStick& GetBoardStick() const { return BoardStick; }
	const FKiteTouchStick& GetKiteStick() const { return KiteStick; }

	/** IA_Jump is held: a thumb is on JUMP (the load on the water, the tuck in the air). */
	bool IsJumpDown() const { return IsHeld(EKiteTouchButton::Jump); }

	/**
	 * The power on the board stick (EKiteTouchPowerMode::Stick). While the left thumb rides the stick, its
	 * height against the fixed base is the bar: the centre is KiteTouchSizes::RidePower, pulled down to the rim
	 * the bar fully in, pushed up to the rim fully out (KiteTouch::PowerStickBar: each half uses the whole
	 * throw). Sideways is the board, unchanged. The right thumb is free for JUMP and the trick buttons.
	 *
	 * The stick is the bar for as long as a thumb is on it (IsPowerStickHeld), whenever the touch began: on
	 * the water, while JUMP loads, through the pop, in the air, as a trick touch and while a grab is held
	 * (owner playtest 2026-12-06: the bar could not be worked during the load, the pop or the flight unless
	 * the thumb was already down before JUMP). The tricks therefore use only the stick's sideways throw.
	 *
	 * Lifted, the bar is owed a return to RidePower (HasPowerReturn): UKiteSurfTouchControls eases it there
	 * (KiteTouch::DrivePowerStick) on the water and leaves it alone in the air (it holds, and eases once the
	 * rider has landed), then asks nothing until the thumb is back, so a ride's start or a lesson's bar stands.
	 */
	bool UsesPowerStick() const { return PowerMode == EKiteTouchPowerMode::Stick; }
	bool IsPowerStickHeld() const;
	/** The bar the stick asks for, 0 (out) to 1 (in): the thumb's height while a thumb is on it, else RidePower. */
	float GetPowerStickBar() const;
	bool HasPowerReturn() const { return bPowerReturnPending; }
	/** The bar is back at RidePower: nothing more is asked until the thumb is on the stick again. */
	void PowerStickArrived() { bPowerReturnPending = false; }

	/**
	 * The buttons drawn now: Recentre only with the tilt bar; with bTrickButtons, the grabs and the
	 * one-footer in the air, the hook on the water (not once the bar is lost), the pass where the
	 * rider context says one can be made.
	 */
	bool IsButtonShown(EKiteTouchButton Button) const;

	/**
	 * The buttons that can show in the current mode, whatever the rider is doing: IsButtonShown without the
	 * rider context. The riding HUD keeps its gauges clear of all of them, so a contextual button popping up
	 * never lands on a gauge and the gauges never move when one does (KiteTouch::GaugeKeepOutBoxes).
	 */
	bool MayShowButton(EKiteTouchButton Button) const;

	/**
	 * The board stick is a trick touch: it touched down while JUMP was loading (the pre-wind) or in the
	 * air (the rotation), so IA_Rotate is held with it, as LT / LeftShift with the gamepad's stick. A
	 * touch that began while riding stays the board's carve for its whole life, so a plain jump
	 * stays straight; lift the thumb and touch again in the air to rotate. Cleared on the landing.
	 * With the power on the stick only its sideways throw rotates (a roll, or a flat spin without a
	 * pre-wind); up and down is the bar, so flips and the axis tilt are not on the touch stick.
	 */
	bool IsBoardStickTrick() const { return BoardStick.IsActive() && bBoardStickTrick; }

	/** Shows the trick buttons and lets the board stick hold IA_Rotate (kitesurf.Touch.TrickButtons). */
	bool bTrickButtons = true;

	/** The button a touch here would press, or Count for none. The nearest wins where hit areas overlap. */
	EKiteTouchButton HitButton(const FVector2D& At) const;

	/** A touch here presses both grab buttons (they are shown and it is on the spot between them). */
	bool HitsGrabChord(const FVector2D& At) const;

private:
	FKiteTouchLayout Layout;
	EKiteTouchKiteMode KiteMode = EKiteTouchKiteMode::Tilt;
	EKiteTouchPowerMode PowerMode = EKiteTouchPowerMode::Stick;
	FKiteTouchStick BoardStick;
	FKiteTouchStick KiteStick;
	bool bPowerReturnPending = false;
	/** IA_Jump went down since the last frame was read: reported once even if it is up again by then, so a quick tap still pops. */
	bool bJumpPressUnreported = false;
	int32 ButtonPointer[static_cast<int32>(EKiteTouchButton::Count)];
	FKiteTouchRiderContext Context;
	bool bBoardStickTrick = false;
	bool bPausePending = false;
	bool bRecentrePending = false;
	bool bHookPending = false;
	bool bPassPending = false;
	/** HOOK held this long (s); negative once it has fired for this hold. */
	float HookHeldSeconds = 0.0f;

	/** Gives the button to this pointer if it is free, and notes a one-shot's press. */
	void Press(EKiteTouchButton Button, int32 PointerIndex);
	/** A thumb on a grab that rolls on to the other grab or the spot between them: holds what it is over now. */
	void RollGrabs(int32 PointerIndex, const FVector2D& At);
};

/**
 * The phone held like a control bar, from the gravity the device reports. Roll (one end of the
 * phone down, as pulling one side of the bar) steers; pitch (the top edge tipped towards you, as
 * the bar pulled in) is power when the player chooses it (EKiteTouchPowerMode::Tilt; by default the
 * power is the board stick's and the pitch does nothing). Calibrate takes however the phone is held as level and the bar in
 * the middle, so any comfortable hold works. Steering uses FMotionBarMapping, the controller motion
 * bar's mapping (deadzone, full-lock angle); the power is a stick value around the middle so it
 * goes through IA_Sheet like the right stick.
 */
struct KITESURF_API FKiteTiltBar
{
	FKiteTiltBar();

	/** The steering's deadzone and full-lock roll, and the calibrated hold (FMotionBarMapping). */
	FMotionBarMapping Mapping;

	/** Pitch either side of the hold that does nothing (deg). */
	float SheetDeadzoneDeg = 3.0f;
	/** Pitch from the hold for the bar fully in or out (deg). */
	float SheetFullDeg = 20.0f;
	/** Multiplies how much a tilt does: 2 needs half the angle. */
	float Sensitivity = 1.0f;

	bool IsCalibrated() const { return bCalibrated; }
	void Calibrate(const FVector& ScreenUp);
	void ResetCalibration() { bCalibrated = false; }

	/** -1..1, right end down steers right. 0 until calibrated. */
	float GetSteer(const FVector& ScreenUp) const;
	/** -1..1, top edge towards you pulls the bar in. 0 until calibrated. */
	float GetSheet(const FVector& ScreenUp) const;

	/**
	 * The default angles, before Sensitivity. Full lock is a firm wrist turn: a phone held in both
	 * hands rolls comfortably about 20 to 25 deg, so the full bar comes at 22 deg and anything past
	 * it stays full; 3 deg either side of the hold is a hand's tremor. Between them the steering
	 * follows SteerCurve, gentle near the hold and steep towards full lock, so riding along and
	 * nudging the kite do not throw it into a loop by accident (was 16 and 2, linear: a 9 deg roll
	 * was half a bar and looped the kite). Estimate, tuned from playtest feedback.
	 */
	static constexpr float BaseSteerFullDeg = 22.0f;
	static constexpr float BaseSteerDeadzoneDeg = 3.0f;
	/** Share of the steering that grows with the roll; the rest grows with its square (0..1, 1 is linear). */
	static constexpr float SteerCurveLinearShare = 0.4f;
	/** The tilt's response curve on a linear 0..1 steer: SteerCurveLinearShare of it as is, the rest squared. Odd, so left mirrors right. */
	static float SteerCurve(float LinearSteer);
	static constexpr float BaseSheetFullDeg = 20.0f;

private:
	bool bCalibrated = false;
};

/**
 * The interface is always upright on the screen, so gravity always points towards the bottom
 * edge while playing. If it reads towards the top edge, the reported axes belong to the other
 * landscape orientation (the engine's two motion spaces disagree on which landscape is which):
 * turn them half a turn. Keeps steering right-end-down-is-right whichever way the phone is turned.
 */
struct KITESURF_API FKiteTiltOrientation
{
	/** Screen-up's component along the screen's up axis below which the axes are taken as flipped. */
	float FlipThreshold = 0.35f;

	/** Corrects ScreenUp in place and remembers the decision. */
	void Apply(FVector& InOutScreenUp);
	bool IsFlipped() const { return bFlipped; }
	void Reset() { bFlipped = false; }

private:
	bool bFlipped = false;
};

namespace KiteTouch
{
	/** A stick value from a thumb offset (local units, y down): X right, Y up, radial deadzone rescaled so it ramps from 0 at its edge. */
	KITESURF_API FVector2D StickValue(const FVector2D& Offset, float Radius, float DeadzoneFraction);

	/**
	 * The bar (0 out .. 1 in) for the board stick's height, StickUp -1..1 (the thumb's offset over the throw,
	 * up positive, as a stick's Y before any deadzone): KiteTouchSizes::RidePower inside the deadzone, ramping
	 * from its edge to 1 at full down and to 0 at full up.
	 */
	KITESURF_API float PowerStickBar(float StickUp, float DeadzoneFraction = KiteTouchSizes::PowerStickDeadzone);
	/** The inverse, for drawing where the bar is on the stick: the StickUp at which PowerStickBar gives Bar (0 at RidePower). */
	KITESURF_API float PowerStickUpForBar(float Bar, float DeadzoneFraction = KiteTouchSizes::PowerStickDeadzone);

	/**
	 * A trick touch's rotation input, -1..1, from the board stick's sideways throw alone, StickRight -1..1
	 * (the thumb's offset over the throw, right positive): 0 inside the deadzone, ramping from its edge to
	 * full at the rim, whatever the thumb's height is doing to the bar.
	 */
	KITESURF_API float TrickStickX(float StickRight, float DeadzoneFraction = KiteTouchSizes::TrickStickDeadzone);

	/** Inside a circle of this radius (edge included). */
	KITESURF_API bool HitCircle(const FVector2D& Point, const FVector2D& Centre, float Radius);

	/**
	 * The layout for a view of this size (local units), safe-area insets (left, top, right, bottom,
	 * local units) and scale. Controls keep their physical size unless the view is too small for
	 * them, when they shrink together, but never below Apple's 44 pt target.
	 *
	 * The thumbs' controls sit in the bottom corners, where the thumbs rest holding the phone in landscape:
	 * the board stick's fixed base on the left (KiteTouchSizes::BoardStickFromSideMm / FromBottomMm, a full
	 * throw inside the safe area), JUMP on the right (ThumbFromSideMm / ThumbFromBottomMm) with the trick
	 * buttons round it, all kept inside the safe area. II and LEVEL are
	 * stacked in the top left corner: at SystemCorner (local units) when given, the top left corner of the
	 * riding HUD's safe area so they line up with its gauges (which then start right of them), else at the
	 * safe area's corner. Either way inside the safe area.
	 */
	KITESURF_API FKiteTouchLayout ComputeLayout(const FVector2D& ViewSize, const FVector4f& SafeInsets, float UnitsPerMm, const TOptional<FVector2D>& SystemCorner = TOptional<FVector2D>());

	/**
	 * Puts the contextual trick buttons (GrabFront, GrabBack, OneFoot, Hook, Pass) and the both-grabs
	 * spot on arcs round the layout's JUMP button, from JUMP's centre and radius alone: a layout that
	 * moves JUMP calls this after placing it and the trick buttons follow. ButtonRadius is their drawn
	 * radius, Gap the space between neighbours (local units).
	 */
	KITESURF_API void PlaceTrickButtons(FKiteTouchLayout& Layout, float ButtonRadius, float Gap);

	/**
	 * A point on the riding HUD's Canvas (pixels) in the touch controls' local units. On a phone the
	 * engine draws the HUD inside the platform's safe zone, so the Canvas is smaller than the view and
	 * starts after the left and top insets; the Canvas size tells how much was taken off, and the safe
	 * insets (local units) how it splits between the two sides.
	 */
	KITESURF_API FVector2D HUDCanvasToView(const FVector2D& CanvasPoint, const FVector2D& CanvasSize, const FVector2D& ViewSize, const FVector4f& SafeInsets, float PixelsPerUnit);

	/** The inverse of HUDCanvasToView: a point in the touch controls' local units on the riding HUD's Canvas (pixels). */
	KITESURF_API FVector2D ViewToHUDCanvas(const FVector2D& ViewPoint, const FVector2D& CanvasSize, const FVector2D& ViewSize, const FVector4f& SafeInsets, float PixelsPerUnit);

	/**
	 * What the controls draw over the screen while idle, in local units: the box round each button shown for
	 * the model's mode, and round the board stick's base (and the idle kite stick in Drag mode), with a millimetre of air. The riding HUD keeps its centred cards out of these (FKiteHUDLayout::Reserved).
	 */
	KITESURF_API TArray<FBox2D> ReservedBoxes(const FKiteTouchModel& Model);

	/**
	 * What the riding HUD's gauges keep clear of, in local units: the box round every button that can show
	 * in the model's mode (FKiteTouchModel::MayShowButton: the contextual trick buttons whether they show now
	 * or not) and round the sticks, with a millimetre of air. Steady while riding, so the gauges hold
	 * still as trick buttons come and go.
	 */
	KITESURF_API TArray<FBox2D> GaugeKeepOutBoxes(const FKiteTouchModel& Model);

	/**
	 * The steer action's value that AKiteRiderPawn::ShapeStickSteer (the right stick's dead zone and
	 * early full bar, same DeadZone and FullBarAt) turns back into Steer. The tilt bar and the drag
	 * stick are shaped already (in degrees of roll, as the motion bar is, or the touch stick's own
	 * dead zone), so the touch controls inject this and the rider's steering is exactly theirs.
	 */
	KITESURF_API float UnshapeStickSteer(float Steer, float DeadZone, float FullBarAt);

	/**
	 * Puts the tilt bar's reading of this hold into a frame. The roll always steers. The pitch sets the
	 * frame's sheet only with the power on the phone's pitch (EKiteTouchPowerMode::Tilt); with the power
	 * on the board stick the frame keeps the sheet it has (none) and tipping the phone does nothing.
	 * Returns what the tilt asked for: (steer, sheet), the sheet 0 when the pitch is not the power.
	 */
	KITESURF_API FVector2D ApplyTiltToFrame(const FKiteTiltBar& Bar, const FVector& ScreenUp, EKiteTouchPowerMode PowerMode, FKiteTouchFrame& Frame);

	/** Local units per millimetre for a screen of this density (pixels per inch) and this many pixels per local unit. */
	KITESURF_API float UnitsPerMm(float PixelsPerInch, float PixelsPerUnit);

	/** Whether the on-screen controls show: on a touch screen until a gamepad is used, or when forced. ForceMode: 0 auto, 1 on, 2 off. */
	KITESURF_API bool ShouldShowControls(bool bTouchCapable, EKiteInputDevice LastDevice, int32 ForceMode);

	/**
	 * The device the hints name: LastDevice once the player has used one; before that the touch screen when
	 * the controls would show (ShouldShowControls), otherwise Unknown (the hints then name keys and pad both).
	 */
	KITESURF_API EKiteInputDevice ActiveInputDevice(bool bTouchCapable, EKiteInputDevice LastDevice, int32 ForceMode);

	/** The device a key belongs to: gamepad buttons and sticks, touch, or the keyboard and mouse. */
	KITESURF_API EKiteInputDevice DeviceForKey(const FKey& Key);
}

namespace KiteTilt
{
	/**
	 * "Up" in the screen's axes (X right, Y up the screen, Z out of the screen towards the player)
	 * from the gravity the engine reports (g, pointing down). UnifyMotionSpace is the value of
	 * ios.UnifyMotionSpace: 0 legacy (already screen axes), 1 Unreal's (X into the screen, Y right,
	 * Z up; the default since 5.5), 2 the same with X and Y swapped.
	 */
	KITESURF_API FVector ScreenUpFromEngineGravity(const FVector& Gravity, int32 UnifyMotionSpace);

	/** The inverse, for simulating a hold on a desktop and in tests. */
	KITESURF_API FVector EngineGravityFromScreenUp(const FVector& ScreenUp, int32 UnifyMotionSpace);

	/** Right end below horizontal (deg). */
	KITESURF_API float RollDeg(const FVector& ScreenUp);

	/** Top edge tipped towards the player from upright (deg): a phone held tipped back to look at reads about -40. */
	KITESURF_API float PitchDeg(const FVector& ScreenUp);

	/** ScreenUp for a hold rolled and pitched this far (deg), as RollDeg and PitchDeg read them. */
	KITESURF_API FVector ScreenUpFor(float RollDeg, float PitchDeg);

	/** Where a phone is usually held to look at it (deg of pitch). */
	constexpr float DefaultHoldPitchDeg = -40.0f;
}
