#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SWidget.h"

class SButton;
class UTexture2D;
struct FButtonStyle;
struct FComboBoxStyle;
struct FSliderStyle;

/** Shared look of the full-screen menus: the key art behind a dark panel that holds the content. */
class USoundBase;

/**
 * How much a button stands out. A screen has one Primary button, the thing most players want next
 * (PLAY, RESUME, START, RIDE); the rest are Secondary; ways out (BACK, QUIT, MAIN MENU) are Quiet;
 * Danger is for the one that wipes something.
 */
enum class EKiteButtonKind : uint8
{
	Primary,
	Secondary,
	Quiet,
	Danger
};

/** Line icons drawn by the menus (SKiteMenuIcon). */
enum class EKiteMenuIcon : uint8
{
	None,
	Back,
	Left,
	Right,
	Play,
	Close,
	Check,
	Settings,
	School,
	Help,
	Quit,
	Restart,
	Home,
	Kite,
	Timer,
	Trophy,
	Count
};

/**
 * The hover, press and selection state of a button, eased so the button grows and lights up over
 * about 130 ms rather than snapping. Pure: stepped by the button's active timer and by tests.
 */
struct KITESURF_API FKiteButtonMotion
{
	/** Half-life of the easing: 95% of the way there in about 4.3 half-lives, so 0.03 s settles in 130 ms. */
	static constexpr float HalfLifeSeconds = 0.03f;
	/** How much a hovered or selected button grows, and a pressed one shrinks. */
	static constexpr float GrowBy = 0.04f;
	static constexpr float PressShrinkBy = 0.05f;

	float Hover = 0.0f;
	float Press = 0.0f;
	float Select = 0.0f;
	/** Set by the menu navigator: the item the keys and the D-pad are on. */
	bool bSelected = false;

	void Step(float DeltaSeconds, bool bHovered, bool bPressed);

	/** The render scale: 1 at rest, a little larger when hovered or selected, smaller while pressed. */
	float GetScale() const;
	/** 0 at rest, 1 when selected (a hover lights it most of the way). */
	float GetHighlight() const;
	/** True once nothing is moving any more. */
	bool IsSettled(bool bHovered, bool bPressed) const;
};

enum class EKiteMenuSound : uint8
{
	Move,
	Select,
	Back
};

namespace KiteSurfMenuStyle
{
	/** The sound asset for a menu sound, or null if it has not been imported. */
	KITESURF_API USoundBase* GetMenuSound(EKiteMenuSound Sound);

	/** Plays a menu sound. It is heard with the game paused. */
	KITESURF_API void PlayMenuSound(const UObject* WorldContext, EKiteMenuSound Sound);

	/** The key art drawn by scripts/editor/make_splash.sh, or null if it has not been imported. */
	KITESURF_API UTexture2D* LoadBackgroundTexture();

	/** Points a brush at the background texture. The caller keeps both alive. */
	KITESURF_API void SetupBackgroundBrush(FSlateBrush& Brush, UTexture2D* Texture);

	/**
	 * The background filling the screen with Content laid over it. Without a texture the
	 * background is a plain dark blue.
	 */
	KITESURF_API TSharedRef<SWidget> BuildBackdrop(const FSlateBrush* BackgroundBrush, bool bHasTexture, const TSharedRef<SWidget>& Content);

	/**
	 * As above, with the menu video drawn over the still art. The still shows until the video has
	 * frames, and stays if there is no video (VideoBrush returns null).
	 */
	KITESURF_API TSharedRef<SWidget> BuildBackdrop(const FSlateBrush* BackgroundBrush, bool bHasTexture, TAttribute<const FSlateBrush*> VideoBrush, const TSharedRef<SWidget>& Content);

	/** The menu loop video's brush from the game's menu video subsystem, or null when there is no video. */
	KITESURF_API TAttribute<const FSlateBrush*> MenuLoopBrush(class UGameInstance* GameInstance);

	/** A dark, slightly see-through panel for menu content to sit on over the background. */
	KITESURF_API TSharedRef<SWidget> BuildPanel(const TSharedRef<SWidget>& Content);

	// The look, shared with the riding HUD (KiteHUDPalette): soft glass panels with rounded
	// corners, pill buttons, no hard borders. All of it is Slate rounded-box brushes, which are
	// one cheap shader on any GPU: no textures or materials.

	/** Corner radius of a panel, and of a card or tile inside one. */
	constexpr float PanelRadius = 22.0f;
	constexpr float CardRadius = 14.0f;

	/** A glass panel: rounded, dark and mostly opaque (KiteHUDPalette::GlassStrong, a little denser). */
	KITESURF_API const FSlateBrush* GetPanelBrush();
	/** A lighter card for a group inside a panel (a lesson tile, a section). Tint it with a colour. */
	KITESURF_API const FSlateBrush* GetCardBrush();
	/** A white pill (a circle when square). Tint it with a colour. */
	KITESURF_API const FSlateBrush* GetPillBrush();
	/** The full-screen dim behind a menu opened over the game. */
	KITESURF_API FLinearColor GetScrimColor();

	/** The style of a pill button. Its colours come from the tint the button's motion sets, so all of its brushes are white. */
	KITESURF_API const FButtonStyle& GetButtonStyle(EKiteButtonKind Kind);
	/** The fill of a button of Kind at rest (Highlight 0) and fully selected (1). */
	KITESURF_API FLinearColor GetButtonFill(EKiteButtonKind Kind, float Highlight);
	/** The text and icon colour on a button of Kind. */
	KITESURF_API FLinearColor GetButtonInk(EKiteButtonKind Kind);

	/** A rounded drop-down. */
	KITESURF_API const FComboBoxStyle& GetComboBoxStyle();
	/** A slider with a rounded track and a round thumb; bigger thumb on touch. */
	KITESURF_API const FSliderStyle& GetSliderStyle(bool bTouch);

	/**
	 * Makes Button a pill of Kind: sets its style, and gives it the eased hover, press and selection
	 * motion (scale and glow). The menu navigator's highlight goes through SetButtonSelected.
	 */
	KITESURF_API void StyleButton(const TSharedPtr<SButton>& Button, EKiteButtonKind Kind);
	/** Shows or hides the selection on a styled button. False if Button was not styled with StyleButton. */
	KITESURF_API bool SetButtonSelected(const TSharedPtr<SButton>& Button, bool bSelected);
	/** The kind a button was styled as, if it was. */
	KITESURF_API TOptional<EKiteButtonKind> GetButtonKind(const TSharedPtr<SWidget>& Widget);

	/**
	 * A pill button with an optional icon before the label, at least MinHeight tall, styled as Kind.
	 * The usual way the menus make a button.
	 */
	KITESURF_API TSharedRef<SWidget> MakeButton(TSharedPtr<SButton>& OutButton, EKiteButtonKind Kind, TAttribute<FText> Label, EKiteMenuIcon Icon, int32 FontSize, float MinHeight, TFunction<void()> OnClicked);

	/** An icon and a label side by side, for a button's content. Their colour follows the button's. */
	KITESURF_API TSharedRef<SWidget> MakeButtonContent(TAttribute<FText> Label, EKiteMenuIcon Icon, int32 FontSize);

	/** A line icon Size units square, drawn in the colour of the button or text around it unless Color is set. */
	KITESURF_API TSharedRef<SWidget> MakeIcon(EKiteMenuIcon Icon, float Size, TAttribute<FSlateColor> Color = TAttribute<FSlateColor>());

	/** A screen or panel title: bold, warm gold, with a soft shadow. */
	KITESURF_API TSharedRef<SWidget> MakeTitle(TAttribute<FText> Text, int32 FontSize);

	/** A small rounded tag (a subtitle, a NEW badge). */
	KITESURF_API TSharedRef<SWidget> MakeChip(TAttribute<FText> Text, int32 FontSize, const FLinearColor& Ink, const FLinearColor& Fill);

	/** Content that fades and slides up into place when it first appears (ScreenIntroAlpha), as a screen opens. */
	KITESURF_API TSharedRef<SWidget> MakeScreenIntro(const TSharedRef<SWidget>& Content);

	/** Opacity of a screen Age seconds after it opened: 0 to 1 over IntroSeconds, eased. */
	constexpr float IntroSeconds = 0.18f;
	KITESURF_API float ScreenIntroAlpha(float AgeSeconds);
	/** How far below its place a screen is drawn Age seconds after it opened, in layout units. */
	constexpr float IntroSlide = 18.0f;
	KITESURF_API float ScreenIntroOffset(float AgeSeconds);

	/**
	 * The strokes of an icon: each an open polyline (closed when its last point repeats its first) in a
	 * unit square, x right and y down.
	 */
	KITESURF_API TArray<TArray<FVector2D>> GetIconStrokes(EKiteMenuIcon Icon);
}
