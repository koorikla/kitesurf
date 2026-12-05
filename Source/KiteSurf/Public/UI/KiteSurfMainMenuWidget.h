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

	/** Opens the kite school's lesson menu in place of the main menu. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolClicked();

	/** The lesson menu closed with BACK: the main menu comes back. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolClosed();

	/** A lesson was started from the lesson menu: its map is loading. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnSchoolLessonStarted(FName LessonId);

	/**
	 * PLAY: straight into a free ride with the player's loadout (the default 9 m kite in 20 kn until
	 * other gear is chosen), first run included. No lesson starts: a pending one is dropped. The kite
	 * school is opt-in, from SCHOOL or the first-run offer (OnSchoolOfferClicked, docs/tutorials.md 3.1).
	 */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void OnPlayClicked();

	/** GEAR: the gear screen in place of the menu; its RIDE starts the ride, BACK comes back here. */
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
	 * The navigator's items by name, in order (PLAY, GEAR, SCHOOL, SETTINGS, CONTROLS, QUIT, then
	 * KITE SCHOOL while the first-run offer shows), for tests.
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
	FKiteMenuNavigator Navigator;

	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> BackgroundTexture;
	FSlateBrush BackgroundBrush;

	TSharedPtr<SButton> SlatePlayButton;
	TSharedPtr<SButton> SlateGearButton;
	TSharedPtr<SButton> SlateSchoolOfferButton;
	TSharedPtr<SButton> SlateSchoolButton;
	FName StartedRideMap;
	TSharedPtr<SButton> SlateSettingsButton;
	TSharedPtr<SButton> SlateControlsButton;
	TSharedPtr<SButton> SlateQuitButton;
	TArray<FString> MenuItemNames;
	bool bTouchLayout = false;
};
