#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "UI/KiteSurfMenuStyle.h"
#include "KiteSurfPauseMenuWidget.generated.h"

class UButton;
class UKiteSurfSettingsWidget;
class SButton;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPauseMenuResumeClicked);

UCLASS()
class KITESURF_API UKiteSurfPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UKiteSurfPauseMenuWidget(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(BlueprintAssignable, Category = "Pause")
	FOnPauseMenuResumeClicked OnResumeClickedDelegate;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Pause")
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Pause")
	TObjectPtr<UButton> RestartButton;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Pause")
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Pause")
	TObjectPtr<UButton> MainMenuButton;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pause")
	TSubclassOf<UKiteSurfSettingsWidget> SettingsWidgetClass;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Pause")
	TObjectPtr<UKiteSurfSettingsWidget> ActiveSettingsWidget;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "Pause")
	TObjectPtr<UButton> QuitButton;

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnResumeClicked();

	/** Starts a 90 s best-three session (UTrickSessionSubsystem) for the rider and resumes the ride. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnSessionClicked();

	/**
	 * FREESTYLE HEAT (7 tricks), free ride only, after SCHOOL: starts a 7-attempt freestyle heat
	 * (UFreestyleHeatSubsystem, T3.6) for the rider and resumes the ride. Refused with a notice while
	 * a best-three session runs.
	 */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnHeatClicked();

	/** The heat item's label: "FREESTYLE HEAT (7 tricks)". */
	static FString GetHeatLabel();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnRestartClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnSettingsClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnSettingsClosed();

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Pause")
	TObjectPtr<class UKiteSurfGearWidget> ActiveGearWidget;

	/** Opens the gear screen over the paused ride; applying re-rigs the rider on the spot. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnGearClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnGearClosed();

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Pause")
	TObjectPtr<class UKiteSurfSchoolWidget> ActiveSchoolWidget;

	/** SCHOOL (free ride) and LESSON MENU (in a lesson): the lesson menu over the paused ride. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnSchoolClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnSchoolClosed();

	/** A lesson was started from the lesson menu: it runs in this ride, so the ride resumes. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnSchoolLessonStarted(FName LessonId);

	/** RETRY LESSON: the running lesson starts again from its set-up (ALessonDirector::Retry), and the ride resumes. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnRetryLessonClicked();

	/**
	 * FREE RIDE: the running lesson ends (ALessonDirector::ExitToFreeRide), and the ride resumes. In the
	 * first-run tutorial (lessons A1 to A3, docs/tutorials.md S7) it reads SKIP TUTORIAL and also sets
	 * bSkipOnboarding (USchoolOnboardingSubsystem::SkipTutorial).
	 */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnFreeRideClicked();

	/** Whether the FREE RIDE item reads SKIP TUTORIAL: a first-run tutorial lesson is running. */
	bool ShowsSkipTutorial() const;

	/** The FREE RIDE item's label: SKIP TUTORIAL in the first-run tutorial, FREE RIDE otherwise. */
	FText GetFreeRideLabel() const;

	/** The lesson running in this ride, or null in free ride. */
	class ALessonDirector* GetRunningLesson() const;

	/** Whether the menu shows the lesson items (RETRY LESSON, LESSON MENU, FREE RIDE) instead of SCHOOL; set when the navigation is built. */
	bool ShowsLessonItems() const { return bLessonItems; }

	// --- A career session (docs/story.md section 7, CR3): the goal list at the top, then RESUME, RETRY, GEAR, MAP, SETTINGS. ---

	/** The career session on in this ride, or null. */
	class ACareerSessionDirector* GetCareerSession() const;

	/** Whether the menu shows the career's items and goal list; set when the navigation is built. */
	bool ShowsCareerItems() const { return bCareerItems; }

	/** The goal list as it stands: one line per goal, "WARM-UP  Jump 3 m  BANKED" (the tier, the name, banked or the best so far). */
	TArray<FString> GetCareerGoalLines() const;

	/** RETRY: the session again from its set-up (ACareerSessionDirector::Retry), and the ride resumes. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnRetrySessionClicked();

	/** NEXT SESSION, once the battery is dead: the stop's next session with goals to bank, and the ride resumes. */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnNextSessionClicked();

	/** MAP: leaves the water (UCareerSubsystem::OpenMap). */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnMapClicked();

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Pause")
	TObjectPtr<class UKiteSurfControlsWidget> ActiveControlsWidget;

	/**
	 * CONTROLS (HOW TO PLAY on a touch screen): offered when the bindings do not stand beside the
	 * menu, which is on a touch screen or a window narrower than LegendBesideMinWidth.
	 */
	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnControlsClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnControlsClosed();

	/** Whether the menu has a CONTROLS item instead of the bindings beside it. */
	bool WantsControlsItem() const;

	/** The least content width (local units) with room for the bindings beside the menu. */
	static constexpr float LegendBesideMinWidth = 1380.0f;

	/** The navigator's items by name, in order, for tests. */
	const TArray<FString>& GetMenuItemNames() { GetNavigator(); return MenuItemNames; }

	/** How many columns the items were laid out in (1 on a desktop, 2 on a phone). */
	int32 GetColumns() const { return Columns; }

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnMainMenuClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void OnQuitClicked();

	UFUNCTION(BlueprintCallable, Category = "Pause")
	void FocusFirst();

protected:
	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** Keyboard and gamepad navigation: the selection, and what each item does. Public so tests can drive it. */
public:
	FKiteMenuNavigator& GetNavigator();

private:
	void BuildNavigation();
	/** The game instance's first-run tutorial, or null (a world without a game instance). */
	class USchoolOnboardingSubsystem* GetOnboarding() const;
	FKiteMenuNavigator Navigator;

	TSharedPtr<SButton> SlateResumeButton;
	TSharedPtr<SButton> SlateSessionButton;
	TSharedPtr<SButton> SlateRestartButton;
	TSharedPtr<SButton> SlateGearButton;
	TSharedPtr<SButton> SlateSchoolButton;
	TSharedPtr<SButton> SlateHeatButton;
	TSharedPtr<SButton> SlateRetryLessonButton;
	TSharedPtr<SButton> SlateLessonMenuButton;
	TSharedPtr<SButton> SlateFreeRideButton;
	bool bLessonItems = false;
	TSharedPtr<SButton> SlateRetrySessionButton;
	TSharedPtr<SButton> SlateNextSessionButton;
	TSharedPtr<SButton> SlateMapButton;
	bool bCareerItems = false;
	/** The goal list over the items; SNullWidget in free ride. */
	TSharedRef<SWidget> BuildCareerGoals(bool bTouch, float& OutHeight) const;
	TSharedPtr<SButton> SlateSettingsButton;
	TSharedPtr<SButton> SlateMainMenuButton;
	TSharedPtr<SButton> SlateQuitButton;
	TSharedPtr<SButton> SlateControlsButton;

	/** One menu item: its button, its name for tests, its label and what it does. */
	struct FPauseEntry
	{
		TSharedPtr<SButton>* Button = nullptr;
		FString Name;
		TAttribute<FText> Label;
		TFunction<void()> Action;
		EKiteButtonKind Kind = EKiteButtonKind::Secondary;
		EKiteMenuIcon Icon = EKiteMenuIcon::None;
	};
	/** The items in order for this ride (free ride or a lesson), platform and screen. */
	TArray<FPauseEntry> GetEntries();
	TArray<FString> MenuItemNames;
	int32 Columns = 1;
	int32 RowsPerColumn = 1;
};
