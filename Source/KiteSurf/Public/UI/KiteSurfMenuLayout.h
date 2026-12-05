#pragma once

#include "CoreMinimal.h"
#include "Layout/Margin.h"
#include "Widgets/SWidget.h"

class SButton;
class SScrollBox;
struct FSliderStyle;

/**
 * What kind of screen the menus are laid out for. Desktop is mouse, keyboard and gamepad on a
 * monitor; Phone and Tablet are touch screens, told apart by their shape (every targeted iPhone is
 * about 19.5:9 in landscape, every iPad between 4:3 and 3:2).
 */
enum class EKiteMenuFormFactor : uint8
{
	Desktop,
	Tablet,
	Phone
};

/** What the menu layout is computed from: the screen, how it is used, and its unsafe edges. */
struct FKiteMenuLayoutInput
{
	/** The game viewport in pixels (on iOS the render surface, after r.MobileContentScaleFactor). */
	FVector2D ViewportPixels = FVector2D(1920.0, 1080.0);
	/** The engine's UI scale for that viewport (the DPI curve in UserInterfaceSettings). */
	float DPIScale = 1.0f;
	/** A touch screen is the main input: bigger targets, tap prompts, no key bindings. */
	bool bTouch = false;
	/** The viewport's height in Apple points (1/163 inch); 0 when unknown, then a typical device's is assumed. */
	float ViewportHeightPoints = 0.0f;
	/** The edges the system draws over (notch or Dynamic Island, home indicator, rounded corners), in viewport pixels. */
	FMargin SafeInsetPixels = FMargin(0.0f);
	/** Set to force a form factor (kitesurf.UI.FormFactor); unset chooses by touch and shape. */
	TOptional<EKiteMenuFormFactor> ForcedFormFactor;
};

/**
 * How the menus are laid out on the current screen. Menu content is built in "local" units and
 * scaled by ContentScale on top of the engine's DPI scale, so on a phone a 14 pt Slate font is
 * read at about 12 Apple points and a button of MinTarget local units is at least 44 points tall
 * (Apple HIG). On a desktop ContentScale is 1 and the menus look as they always did.
 */
struct FKiteMenuLayout
{
	EKiteMenuFormFactor FormFactor = EKiteMenuFormFactor::Desktop;
	bool bTouch = false;
	/** Extra scale applied to menu content (SDPIScaler), on top of the engine's DPI scale. */
	float ContentScale = 1.0f;
	/** The least height (and width) of anything pressable, in local units. */
	float MinTarget = 36.0f;
	/** Space kept clear at each screen edge, in local units: the safe area plus a margin. */
	FMargin Padding = FMargin(24.0f);
	/** The area inside Padding that menu content lays out in, in local units. */
	FVector2D ContentSize = FVector2D(1872.0, 1032.0);
	/** Slate units per Apple point on this screen (before ContentScale); 0 on a desktop. */
	float UnitsPerPoint = 0.0f;

	bool IsPhone() const { return FormFactor == EKiteMenuFormFactor::Phone; }
	/** Too short for the desktop's tall columns: lists scroll or split into columns. */
	bool IsShort() const { return ContentSize.Y < 760.0; }
	/** Show the keyboard and gamepad bindings (not on a touch screen). */
	bool ShowsKeyBindings() const { return !bTouch; }

	/** How tall a local size is on screen, in Apple points (for tests and logs); 0 on a desktop. */
	float LocalToPoints(float LocalUnits) const { return UnitsPerPoint > 0.0f ? LocalUnits * ContentScale / UnitsPerPoint : 0.0f; }
};

namespace KiteSurfMenuLayout
{
	/** Apple's minimum touch target, in points. */
	constexpr float TouchTargetPoints = 44.0f;
	/** On a touch screen one local unit is this many points: a 14 pt Slate font reads at about 12 pt. */
	constexpr float PointsPerLocalUnit = 0.65f;
	/** The landscape height assumed when a device's is unknown: iPhone 16/17 Pro, iPad Air 11". */
	constexpr float NominalPhoneHeightPoints = 402.0f;
	constexpr float NominalTabletHeightPoints = 820.0f;
	/** Touch screens at least this wide for their height are phones. */
	constexpr float PhoneMinAspect = 1.7f;
	/** Points per inch: an Apple point is 1/163 inch on a phone. */
	constexpr float PointsPerInch = 163.0f;
	/** Margin kept inside the safe area: points on a touch screen, local units on a desktop. */
	constexpr float TouchGutterPoints = 16.0f;
	constexpr float DesktopGutter = 24.0f;

	KITESURF_API EKiteMenuFormFactor ChooseFormFactor(const FVector2D& ViewportPixels, bool bTouch);

	/** The layout for a screen. Pure, so tests can feed it any device. */
	KITESURF_API FKiteMenuLayout Compute(const FKiteMenuLayoutInput& Input);

	/** The current screen as the game sees it: the game viewport, the DPI curve, touch, the safe area. */
	KITESURF_API FKiteMenuLayoutInput GatherInput();

	/**
	 * A view's height in points from the density FPlatformApplicationMisc::ComputePhysicalScreenDensity
	 * reports for it. On iOS, for a device whose profile sets ios.PhysicalScreenDensity (DeviceDensity,
	 * every recent iPhone and iPad), the engine reports that density DIVIDED by the view's content scale
	 * factor (r.MobileContentScaleFactor): 460 / 1.5 = 306 on an iPhone 17 Pro, whose 1311x603 view is
	 * really 230 pixels per inch. Reading 306 as pixels per inch made the 603 px view 321 pt tall rather
	 * than 402, and every menu a quarter too big. The ratio of the two densities is the content scale
	 * factor, which is exactly pixels per point. With no device density (0) the engine reports
	 * 163 x the content scale factor, and Android the density of the view's own pixels: then a point is
	 * 1/163 inch of them.
	 */
	KITESURF_API float HeightPointsFromDensity(float HeightPixels, int32 ReportedDensity, int32 DeviceDensity);

	/**
	 * Lays the menus out for a given screen rather than the real one, until cleared with an unset
	 * value: for tests, which have no game viewport. IsTouchUI follows it too.
	 */
	KITESURF_API void SetInputOverride(const TOptional<FKiteMenuLayoutInput>& Input);

	/** Compute(GatherInput()). */
	KITESURF_API FKiteMenuLayout GetCurrent();

	/**
	 * Whether the menus are laid out for touch: on iOS and Android, with the input setting
	 * bUseMouseForTouch (a desktop stand-in for a touch screen), or forced by kitesurf.UI.Touch.
	 */
	KITESURF_API bool IsTouchUI();

	/** Whether a platform offers a QUIT item. Apple's guidelines: an iOS app never quits itself. */
	KITESURF_API bool PlatformAllowsQuit(bool bIsIOS);

	/** PlatformAllowsQuit for the platform this build runs on. */
	KITESURF_API bool ShouldShowQuit();

	/** Desktop-only display settings (window mode, resolution, vsync) mean nothing on a phone or tablet. */
	KITESURF_API bool ShowsDisplaySettings();

	/** The intro's prompt: "Tap to start" on touch, "Press any key" or "Press any key or button" otherwise. */
	KITESURF_API FText GetStartPrompt(bool bTouch, bool bGamepadAttached);

	/** GetStartPrompt for the current input. */
	KITESURF_API FText GetStartPrompt();

	/** How many columns a list of Items of ItemHeight (spacing included) needs to fit in AvailableHeight. At least 1. */
	KITESURF_API int32 ColumnsToFit(int32 Items, float ItemHeight, float AvailableHeight);

	/** How many of Wanted columns, each ColumnWidth wide with Gap between them, fit across AvailableWidth. At least 1. */
	KITESURF_API int32 ColumnsThatFit(int32 Wanted, float ColumnWidth, float Gap, float AvailableWidth);

	/**
	 * Whether the Settings rows go in two columns: on a screen too short for them in one and wide
	 * enough for two (a phone in landscape).
	 */
	KITESURF_API bool SettingsUseTwoColumns(const FKiteMenuLayout& Layout);

	/**
	 * A full-screen menu frame: Content scaled by the current ContentScale and kept inside the
	 * safe area plus a margin. Both follow the window live, so resizing or rotating keeps them right.
	 */
	KITESURF_API TSharedRef<SWidget> WrapScreen(const TSharedRef<SWidget>& Content);

	/** As above with a layout fixed when it is built, for a widget drawn off the game thread (the loading screen). */
	KITESURF_API TSharedRef<SWidget> WrapScreen(const FKiteMenuLayout& Layout, const TSharedRef<SWidget>& Content);

	/** A vertical list that scrolls by drag on touch, by the wheel on a desktop, with a bar only when it overflows. */
	KITESURF_API TSharedRef<SScrollBox> MakeScrollBox();

	/**
	 * For the content of a list that scrolls: makes every button in it (a drop-down's too) a "precise
	 * tap" for touch. A Slate button otherwise captures the finger that lands on it, so a drag that
	 * starts on a button (most of a Settings row) never reaches the list and nothing scrolls. With
	 * this the button is pressed only by a tap that stays put (within Slate's drag distance, about
	 * 1 mm); a finger that moves on scrolls the list and presses nothing. The mouse is not affected.
	 */
	KITESURF_API void ButtonsTapNotDrag(const TSharedRef<SWidget>& ListContent);

	/**
	 * Lets go of every pressed button under a widget without clicking it. A list made by MakeScrollBox
	 * does this on a touch screen whenever it is scrolled, so the button the finger began on does not
	 * stay drawn pressed.
	 */
	KITESURF_API void ReleasePressedButtons(const TSharedRef<SWidget>& ListContent);

	/**
	 * Pads a button built for the desktop so it is at least MinTarget tall on a touch screen.
	 * ContentHeight is roughly how tall its label is, in local units. Does nothing on a desktop.
	 */
	KITESURF_API void PadToTarget(const FKiteMenuLayout& Layout, const TSharedPtr<SButton>& Button, float ContentHeight = 28.0f);

	/** A slider look with a thumb big enough to drag with a finger, kept for the program's life. */
	KITESURF_API const FSliderStyle* GetTouchSliderStyle();

	/** Wraps a pressable control so it is at least MinTarget tall. */
	KITESURF_API TSharedRef<SWidget> AtLeastTarget(const FKiteMenuLayout& Layout, const TSharedRef<SWidget>& Control);

	/**
	 * A screen's title row: a BACK button at the top left (where iOS puts it, and where a touch
	 * screen has no Esc key to stand in for it) and the title beside it. The button does not take
	 * focus; the screen's navigator reaches it.
	 */
	KITESURF_API TSharedRef<SWidget> MakeHeader(const FKiteMenuLayout& Layout, const FText& Title, TSharedPtr<SButton>& OutBackButton, TFunction<void()> OnBack);
}
