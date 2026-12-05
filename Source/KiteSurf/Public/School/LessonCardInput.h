#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AKiteSurfHUD;
class SButton;

/**
 * The kite school result card's buttons as Slate sees them, so a finger (or the mouse standing in for one)
 * can press them: an invisible SButton over each pill AKiteSurfHUD draws on the card, at the place the HUD
 * last drew it (AKiteSurfHUD::GetLessonCardButtonViewBox). Clicking one does what the pill's key does
 * (AKiteSurfHUD::PressLessonCardButton).
 *
 * It sits on the game viewport just above the touch controls' overlay (which is at 1) and under the menus
 * (UMG at 10 and above): only the buttons are hit-testable, so a touch anywhere else still reaches the
 * touch controls and the game, and II still pauses. The buttons never take keyboard focus, so the keys and
 * the gamepad go on reaching the ride (and the card's own key bindings).
 */
class KITESURF_API SKiteLessonCardInput : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKiteLessonCardInput) {}
	SLATE_END_ARGS()

	/** The most buttons a card has (NEXT or RETRY, RETRY, EASIER, LESSON MENU). */
	static constexpr int32 MaxButtons = 4;
	/** Its place among the game viewport's widgets: over the touch controls (1), under the menus (10+). */
	static constexpr int32 ViewportZOrder = 2;

	void Construct(const FArguments& InArgs, AKiteSurfHUD* InHUD);

	/** Whether a finger or the mouse is holding button Index down (the HUD draws it pressed). */
	bool IsButtonPressed(int32 Index) const;

	/** Whether button Index can be hit now (shown and hit-testable). */
	bool IsButtonLive(int32 Index) const;

private:
	TWeakObjectPtr<AKiteSurfHUD> HUD;
	TArray<TSharedPtr<SButton>> Buttons;
};
