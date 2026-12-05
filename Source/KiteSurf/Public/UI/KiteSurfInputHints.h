#pragma once

#include "CoreMinimal.h"
#include "UI/KiteSurfTouchInput.h"

class UWorld;

/**
 * Which controls the on-screen hints name (the kite school's step glyphs, its result card and drop-back
 * offer, the first-run tutorial's banner): the keys on a keyboard, the pad's buttons on a gamepad, the
 * on-screen controls and the tilt bar on a touch screen. Unknown (before any input on a desktop, and in
 * tests that do not say) names keys and pad together, "[Space | A]".
 */
struct KITESURF_API FKiteInputHintContext
{
	EKiteInputDevice Device = EKiteInputDevice::Unknown;
	/** How the kite is flown on a touch screen (Settings > TOUCH KITE): it decides the steering's words. */
	EKiteTouchKiteMode TouchKiteMode = EKiteTouchKiteMode::Tilt;
	/** Where the power comes from on a touch screen (Settings > TOUCH POWER): it decides the bar's and the jump's words. */
	EKiteTouchPowerMode TouchPowerMode = EKiteTouchPowerMode::Stick;

	FKiteInputHintContext() = default;
	explicit FKiteInputHintContext(EKiteInputDevice InDevice, EKiteTouchKiteMode InTouchKiteMode = EKiteTouchKiteMode::Tilt, EKiteTouchPowerMode InTouchPowerMode = EKiteTouchPowerMode::Stick)
		: Device(InDevice), TouchKiteMode(InTouchKiteMode), TouchPowerMode(InTouchPowerMode) {}

	bool IsTouch() const { return Device == EKiteInputDevice::Touch; }
	bool operator==(const FKiteInputHintContext& Other) const { return Device == Other.Device && TouchKiteMode == Other.TouchKiteMode && TouchPowerMode == Other.TouchPowerMode; }
};

namespace KiteInputHints
{
	/** A made-up action name for the tilt bar's recentre (no input asset of its own): "[Home | R3]", "[LEVEL]". */
	inline const FName RecentreAction(TEXT("Recentre"));

	/**
	 * The context for the first local player of this world: its touch controls' active device
	 * (UKiteSurfTouchControls::GetActiveInputDevice, the tracker that shows and hides the controls), kite
	 * mode and power mode. Unknown with no world or no touch controls (a bare test world).
	 */
	KITESURF_API FKiteInputHintContext Get(const UWorld* World);

	/**
	 * The step line's glyph for an input action, in brackets: IA_Steer "[Left/Right | R stick]" (Unknown),
	 * "[Left/Right]" (keyboard), "[R stick left/right]" (gamepad), "[tilt the phone]" or "[drag right side]"
	 * (touch, by kite mode); on touch with JUMP as the power stick (the default) IA_Sheet is "[pull JUMP down
	 * or push it up]" and IA_Jump "[pull JUMP down, let go to pop]", with the power on the phone's pitch
	 * "[tip the phone towards you or away]" and "[hold JUMP]". Empty for None, an unknown action, or an
	 * action the device has no control for (IA_Reset on touch).
	 */
	KITESURF_API FString Glyph(FName InputAction, const FKiteInputHintContext& Context);

	/**
	 * The control to press, in brackets, for "<control> does this" lines (the result card, the tutorial's
	 * lines): "[Space | A]", "[Space]", "[A]", "[JUMP]"; IA_Pause "[Esc | Start]" or "[II]". Empty when the
	 * device has no control for it.
	 */
	KITESURF_API FString Control(FName InputAction, const FKiteInputHintContext& Context);

	/**
	 * How to reach a pause menu item: "[Esc | Start], then SKIP TUTORIAL", "[Esc], then ...", "[Start], then
	 * ...", or on touch "tap II, then SKIP TUTORIAL".
	 */
	KITESURF_API FString ThroughPauseMenu(const FString& Item, const FKiteInputHintContext& Context);
}
