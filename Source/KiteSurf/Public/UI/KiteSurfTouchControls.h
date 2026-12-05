#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Tickable.h"
#include "UI/KiteSurfTouchInput.h"
#include "KiteSurfTouchControls.generated.h"

class AKiteRiderPawn;
class APlayerController;
class UEnhancedPlayerInput;
class SKiteSurfTouchOverlay;
class FKiteInputDeviceTracker;

/**
 * The phone's controls in a ride: the tilt bar (hold the phone like the bar: roll to steer) and the
 * on-screen controls (the board stick's fixed base under the left thumb; JUMP under the right with the
 * trick buttons round it; pause and recentre at the top). The board stick is also the bar: sideways
 * turns the board, pulled down the bar comes in, pushed up it goes out, and off the stick the bar
 * settles at the riding power (FKiteTouchModel::GetPowerStickBar), so the right thumb is free for JUMP
 * and the tricks. JUMP is a plain button: hold to load the edge, let go to pop, hold in the air to
 * tuck. The phone's pitch is the power instead when the player picks it (Settings > TOUCH POWER: TILT;
 * SetPowerMode). They show on a touch screen until a gamepad is used, and hide while the game is paused.
 *
 * Every frame the controls' values are injected into the rider's own Enhanced Input actions (IA_Steer,
 * IA_Sheet, IA_Edge, IA_WeightShift, IA_Jump, ...), the ones the keys and the gamepad are mapped to, so
 * gameplay code has one path for every device. The one exception is the board stick's power: it is a
 * bar position, not a rate, so it sets the rider's bar (AKiteRiderPawn::SheetKite, as a ride's start
 * does; KiteTouch::DrivePowerStick).
 *
 * One per local player; the overlay is a Slate widget on the game viewport, under the menus.
 */
UCLASS()
class KITESURF_API UKiteSurfTouchControls : public ULocalPlayerSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;
	virtual UWorld* GetTickableGameObjectWorld() const override;

	/** The controls' state; the overlay sends it the pointer events. */
	FKiteTouchModel& GetModel() { return Model; }

	bool AreControlsShown() const { return bShown; }

	/** Called with what the player touched or pressed last (the device tracker does this). */
	void NoteInputDevice(EKiteInputDevice Device);
	EKiteInputDevice GetLastInputDevice() const { return LastDevice; }

	/**
	 * The device the on-screen hints should name: the one the player used last, or, before any input, the
	 * touch screen when the controls would show on it (KiteTouch::ActiveInputDevice). The single source of
	 * truth for input-aware hints (KiteInputHints::Get), the same tracker that shows and hides the controls.
	 */
	EKiteInputDevice GetActiveInputDevice() const;

	/**
	 * The areas the controls draw over the riding HUD, on its Canvas (pixels, CanvasSize as the HUD sees it):
	 * KiteTouch::ReservedBoxes turned from the overlay's units into the Canvas's. Empty while the controls are
	 * hidden. AKiteSurfHUD puts them in FKiteHUDLayout::Reserved so its centred cards keep clear.
	 */
	TArray<FBox2D> GetHUDReservedBoxes(const FVector2D& CanvasSize) const;

	/**
	 * What the riding HUD's gauges keep clear of, on its Canvas (pixels): KiteTouch::GaugeKeepOutBoxes (II and
	 * LEVEL, the idle sticks, JUMP and every trick button that can show round it) in the Canvas's units. Steady
	 * while riding. Empty while the controls are hidden. AKiteSurfHUD passes them to FKiteHUDLayout::Compute.
	 */
	TArray<FBox2D> GetHUDKeepOutBoxes(const FVector2D& CanvasSize) const;

	void SetKiteMode(EKiteTouchKiteMode Mode);
	EKiteTouchKiteMode GetKiteMode() const { return Model.GetKiteMode(); }
	/** Where the power comes from: the board stick's up and down (the default) or the phone's pitch (Settings > TOUCH POWER). */
	void SetPowerMode(EKiteTouchPowerMode Mode);
	EKiteTouchPowerMode GetPowerMode() const { return Model.GetPowerMode(); }
	/**
	 * The player's bar is the board stick's now: the touch controls show (or will, on a touch screen before
	 * any input) with TOUCH POWER on the stick. A ride then starts with the bar at the riding power the
	 * stick's centre holds (AKiteSurfGameMode::StartSheet), not at the middle BAR TO MIDDLE springs to.
	 */
	bool UsesPowerStick() const;
	void SetTiltSensitivity(float Sensitivity);
	float GetTiltSensitivity() const { return TiltBar.Sensitivity; }

	/** Takes the way the phone is held at the next reading as level, the bar in the middle. */
	void RecentreTilt();

	/** Desktop simulation of the phone's hold (deg; KiteTilt::RollDeg / PitchDeg). Unset: the device's motion sensors. */
	void SetSimulatedTilt(TOptional<FVector2D> RollPitchDeg);

	/** True while the tilt bar has a reading (the device's, or the simulated one) and is calibrated. */
	bool IsTiltActive() const { return bTiltActive; }
	/** What the tilt bar asked for last frame: steer and sheet, -1..1 (the sheet 0 unless the power is on the phone's pitch). */
	FVector2D GetLastTiltOutput() const { return LastTiltOutput; }
	/** The hold read last frame (deg): roll right, pitch towards the player. */
	FVector2D GetLastTiltDeg() const { return LastTiltDeg; }

	/** Whether the rider is in the air, for the JUMP button's label (TUCK). */
	bool IsRiderAirborne() const { return bRiderAirborne; }

	/** What JUMP's charge ring shows, 0..1: the load building while it is held on the water, the tuck in the air. */
	float GetJumpCharge() const { return JumpCharge; }

	/** The rider's bar, 0 (out) to 1 (in), for the board stick's power line and number. */
	float GetBarPosition() const { return BarPosition; }

	/** Lays the controls out for the overlay's geometry: size in local units, pixels per local unit. */
	void UpdateLayout(const FVector2D& LocalSize, float PixelsPerUnit);

	/** The overlay's geometry when it last ticked (it covers the game viewport), to turn view positions into screen ones. */
	void SetOverlayGeometry(const FGeometry& Geometry) { OverlayGeometry = Geometry; bHaveOverlayGeometry = true; }
	const FGeometry* GetOverlayGeometry() const { return bHaveOverlayGeometry ? &OverlayGeometry : nullptr; }

	/** A touch screen, or a desktop told to treat the mouse as touch (Input settings bUseMouseForTouch, -faketouches). */
	static bool IsTouchCapable();

	/** The active controls of the first local player in this world, if any. */
	static UKiteSurfTouchControls* Find(const UWorld* World);

private:
	void EnsureOverlay();
	void RemoveOverlay();
	void SetShown(bool bInShown);
	/** Reads the hold and fills the frame's steer and sheet. False without a reading. */
	bool UpdateTilt(APlayerController& PC, FKiteTouchFrame& Frame);
	void ApplySettingsFromGameInstance();

	FKiteTouchModel Model;
	FKiteTiltBar TiltBar;
	FKiteTiltOrientation TiltOrientation;
	EKiteInputDevice LastDevice = EKiteInputDevice::Unknown;
	TSharedPtr<SKiteSurfTouchOverlay> Overlay;
	TSharedPtr<FKiteInputDeviceTracker> DeviceTracker;
	TWeakObjectPtr<class UGameViewportClient> OverlayViewport;
	TWeakObjectPtr<AKiteRiderPawn> LastRider;
	TOptional<FVector2D> SimulatedTiltDeg;
	FVector2D LastTiltOutput = FVector2D::ZeroVector;
	FVector2D LastTiltDeg = FVector2D::ZeroVector;
	bool bShown = false;
	bool bTiltActive = false;
	bool bTiltRecentrePending = true;
	bool bRiderAirborne = false;
	float JumpCharge = 0.0f;
	float BarPosition = 0.5f;

	bool bSettingsApplied = false;
	FGeometry OverlayGeometry;
	bool bHaveOverlayGeometry = false;
	/** The safe insets (local units) and pixels per local unit of the last layout, to map it onto the HUD's Canvas. */
	FVector4f LayoutInsets = FVector4f(0.0f, 0.0f, 0.0f, 0.0f);
	float LayoutPixelsPerUnit = 1.0f;
};

namespace KiteTouch
{
	/**
	 * Feeds a frame of the touch controls into the rider's Enhanced Input actions on this player
	 * input, as InjectInputForAction does for the local player subsystem: the actions then fire on
	 * the next input tick exactly as the gamepad's do. Held inputs must be injected every frame; one
	 * that stops being injected is released (Completed), which is how letting go of JUMP pops.
	 */
	KITESURF_API void InjectFrame(UEnhancedPlayerInput& PlayerInput, AKiteRiderPawn& Rider, const FKiteTouchFrame& Frame);

	/**
	 * The board stick's power for this frame (EKiteTouchPowerMode::Stick). While the stick is the bar
	 * (FKiteTouchModel::IsPowerStickHeld) the rider's bar goes to the thumb's height at
	 * KiteTouchSizes::PowerStickRatePerSec, as a held position (AKiteRiderPawn::SheetKite). With the thumb
	 * off and a return owed, on the water it eases to KiteTouchSizes::RidePower at PowerStickReturnRatePerSec
	 * and then nothing more is asked; in the air, and under a trick touch or a grab's zone pick, it holds.
	 */
	KITESURF_API void DrivePowerStick(FKiteTouchModel& Model, AKiteRiderPawn& Rider, float DeltaSeconds);

	/**
	 * What the contextual buttons need from the rider: in the air or not, hooked in, the bar lost, and
	 * whether a handle pass can be made (unhooked, the bar in the hands, and in the air or riding
	 * blind or toeside, where the pass button on the water is the surface pass).
	 */
	KITESURF_API FKiteTouchRiderContext RiderContextFor(const AKiteRiderPawn& Rider);
}
