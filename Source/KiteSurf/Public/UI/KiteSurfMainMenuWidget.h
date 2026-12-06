#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "Styling/SlateBrush.h"
#include "KiteSurfMainMenuWidget.generated.h"

class UButton;
class UKiteSurfSettingsWidget;
class SButton;

UCLASS()
class KITESURF_API UKiteSurfMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UKiteSurfMainMenuWidget(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Menu")
	TObjectPtr<UButton> PlayButton;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Menu")
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Menu")
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Menu")
	TSubclassOf<UKiteSurfSettingsWidget> SettingsWidgetClass;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Menu")
	TObjectPtr<UKiteSurfSettingsWidget> ActiveSettingsWidget;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Menu")
	TObjectPtr<class UKiteSurfGearWidget> ActiveGearWidget;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Menu")
	TObjectPtr<class UKiteSurfSchoolWidget> ActiveSchoolWidget;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Menu")
	TObjectPtr<class UKiteSurfCareerMapWidget> ActiveCareerMapWidget;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Menu")
	TObjectPtr<class UKiteSurfShackWidget> ActiveShackWidget;

	/** CAREER: the career map in place of the menu (docs/story.md section 7, CR4); its BACK comes back here. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnCareerClicked();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnCareerMapClosed();

	/** A session was started from the map: the stop's map is loading. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnCareerSessionStarted(FName StopId, FName SessionId);

	/**
	 * Opens the career map when a session was left with MAP (UCareerSubsystem::ConsumeMapRequest):
	 * the results card's and the pause menu's MAP come back to the map, not to this menu. Called as
	 * the menu comes up. True when the map was opened.
	 */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	bool OpenRequestedScreen();

	/** KITE SHACK: the hub over the lesson menu (TIPS) and the gear screen (GEAR), in place of the menu. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnShackClicked();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnShackClosed();

	/** The shack's TIPS and GEAR: the lesson menu or the gear screen over the shack; closing them comes back to it. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnShackTips();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnShackGear();

	/**
	 * Whether CAREER leads the menu: a career session has been played or a goal banked. Until then
	 * FREE RIDE is the primary button and the one selected when the menu opens; after, CAREER is,
	 * and FREE RIDE is still one press on the same screen.
	 */
	UFUNCTION(BlueprintPure, Category = "Menu")
	bool IsCareerLeading() const;

	/** The line under CAREER: "Career: start the season", then the stop CONTINUE goes to and the stamps. */
	UFUNCTION(BlueprintPure, Category = "Menu")
	FText GetCareerLineText() const;

	/** Opens the kite school's lesson menu in place of the main menu (or of the shack, from its TIPS). */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolClicked();

	/** The lesson menu closed with BACK: the main menu comes back. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolClosed();

	/** A lesson was started from the lesson menu: its map is loading. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolLessonStarted(FName LessonId);

	/**
	 * FREE RIDE (the item is still named PLAY): straight into a free ride with the player's loadout (the default 9 m kite in 20 kn until
	 * other gear is chosen), first run included. No lesson starts: a pending one is dropped. The kite
	 * school is opt-in, from SCHOOL or the first-run offer (OnSchoolOfferClicked, docs/tutorials.md 3.1).
	 */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnPlayClicked();

	/** The gear screen in place of the menu (or of the shack, from its GEAR); its RIDE starts the ride, BACK comes back. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnGearClicked();

	/**
	 * The first-run offer, "New to kiting? KITE SCHOOL": starts the first-run tutorial (A1 to A3 with
	 * its banner, USchoolOnboardingSubsystem::StartFirstRunTutorial); with nothing left to teach it
	 * opens the lesson menu instead.
	 */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolOfferClicked();

	/** Whether the first-run offer shows: the tutorial is neither completed nor skipped. */
	UFUNCTION(BlueprintPure, Category = "Menu")
	bool ShouldOfferSchool() const;

	/** Load the ride's map (the game instance's PendingMapName, L_OpenWater by default). */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void StartRide();

	/** The map the last StartRide loaded, or would have where there is no game viewport (tests); None before any. */
	FName GetStartedRideMap() const { return StartedRideMap; }

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnGearCancelled();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSettingsClicked();

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Menu")
	TObjectPtr<class UKiteSurfControlsWidget> ActiveControlsWidget;

	/** CONTROLS (HOW TO PLAY on a touch screen): the bindings or the touch note, in place of the menu. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnControlsClicked();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnControlsClosed();

	/** QUIT; not offered on iOS (KiteSurfMenuLayout::ShouldShowQuit). */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnQuitClicked();

	/**
	 * The navigator's items by name, in order, for tests: PLAY (the button reads FREE RIDE; the name
	 * is the free ride's id and stays), CAREER, KITE SHACK, SETTINGS, CONTROLS, QUIT, then KITE SCHOOL
	 * while the first-run offer shows.
	 */
	const TArray<FString>& GetMenuItemNames() { GetNavigator(); return MenuItemNames; }

	/** Whether the menu was built for touch (bigger targets, HOW TO PLAY instead of CONTROLS). */
	bool IsTouchLayout() const { return bTouchLayout; }

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSettingsClosed();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void FocusFirst();

	/** True while the startup intro video covers the menu. */
	UFUNCTION(BlueprintPure, Category = "Menu")
	bool IsIntroPlaying() const { return bIntroPlaying; }

	/** Ends the intro (any key or click does this) and brings in the menu. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void SkipIntro();

	/** How long the intro may take to show its first frame before the menu is shown without it (s). */
	static constexpr double IntroStartTimeoutSeconds = 4.0;

protected:
	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** Keyboard and gamepad navigation: the selection, and what each item does. Public so tests can drive it. */
public:
	FKiteMenuNavigator& GetNavigator();

private:
	class UKiteSurfMenuVideoSubsystem* GetVideos() const;

	UPROPERTY(Transient)
	TObjectPtr<class UKiteSurfVideoPlayer> IntroPlayer;

	bool bIntroPlaying = false;
	double IntroStartTime = 0.0;
	/** When the intro ended into the menu, for the white flash that fades off it; 0 for none. */
	double FlashStartTime = 0.0;

	void BuildNavigation();
	/** Shows the shack again when the screen that closed was opened from it, else this menu. */
	void ReturnFromSubScreen();
	FKiteMenuNavigator Navigator;

	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> BackgroundTexture;
	FSlateBrush BackgroundBrush;

	TSharedPtr<SButton> SlatePlayButton;
	TSharedPtr<SButton> SlateCareerButton;
	TSharedPtr<SButton> SlateShackButton;
	TSharedPtr<SButton> SlateSchoolOfferButton;
	FName StartedRideMap;
	TSharedPtr<SButton> SlateSettingsButton;
	TSharedPtr<SButton> SlateControlsButton;
	TSharedPtr<SButton> SlateQuitButton;
	TArray<FString> MenuItemNames;
	bool bTouchLayout = false;
};
