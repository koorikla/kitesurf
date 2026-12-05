#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "KiteSurfControlsWidget.generated.h"

class SButton;
class SScrollBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnKiteSurfControlsClosed);

/**
 * The CONTROLS screen (HOW TO PLAY on a touch screen), opened from the main menu and the pause
 * menu: the keyboard and gamepad bindings on a desktop, a short touch note on a phone or tablet.
 * It scrolls by drag, the wheel, or up and down; BACK, Esc or the right face button close it.
 */
UCLASS()
class KITESURF_API UKiteSurfControlsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UKiteSurfControlsWidget(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(BlueprintAssignable, Category = "Menu")
	FOnKiteSurfControlsClosed OnClosedDelegate;

	/** Over the paused ride: the game is dimmed behind it instead of hidden. */
	bool bDuringRide = false;

	/** Whether it shows the touch note rather than the key bindings; set when it is built. */
	bool ShowsTouchNotes() const { return bTouchNotes; }

	/** The screen's title: CONTROLS, or HOW TO PLAY on a touch screen. */
	static FText GetTitle(bool bTouch);

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void Close();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void FocusFirst();

	FKiteMenuNavigator& GetNavigator();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildNavigation();
	FKiteMenuNavigator Navigator;
	bool bTouchNotes = false;
	TSharedPtr<SButton> BackButton;
	TSharedPtr<SScrollBox> ScrollBox;
	/** The menu art behind the screen when it is opened from the main menu rather than over the paused game. */
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> BackgroundTexture;
	FSlateBrush BackgroundBrush;
};
