#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Career/CareerMap.h"
#include "Career/CareerSave.h"
#include "Styling/SlateBrush.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "KiteSurfCareerMapWidget.generated.h"

class SButton;
class SWidget;
class UCareerSubsystem;
class UTexture2D;
struct FCareerSessionDef;
struct FCareerStopDef;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCareerMapClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCareerSessionStarted, FName, StopId, FName, SessionId);

/**
 * The career map (docs/story.md section 7, CR4): the road as a row of stop nodes (open, locked or
 * coming soon, goals banked, the stamp, the van's stop marked), and under it the panel of the stop
 * in focus: its crew, wind and loadout, its sessions with their goal pips and best score, the
 * signature challenge's state, and one button that starts the session in focus (CONTINUE when that
 * is the career's next unfinished session, START otherwise). A locked or coming-soon stop starts
 * nothing. Sessions start through UCareerSubsystem::StartSession, so ACareerSessionDirector runs
 * them on the stop's map.
 *
 * Opened from the main menu's CAREER, and by the main menu when a session was left with MAP. Built
 * in Slate like the school's lesson menu; the widget keeps keyboard focus and routes keys through
 * FKiteMenuNavigator. Under the title, the Storm Pass's stamp slots; over the map when it opens, the
 * postcard of a stop that has just opened (CR5), which any key or a tap puts away. The navigator's items, top to bottom: the ROAD (left and right move along
 * the stops, accept starts the session in focus), the SESSIONS (left and right move along them,
 * accept starts), START, BACK. A tap on a node or a session puts it in focus; START starts it.
 */
UCLASS()
class KITESURF_API UKiteSurfCareerMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UKiteSurfCareerMapWidget(const FObjectInitializer& ObjectInitializer);

	/** BACK or Escape. */
	UPROPERTY(BlueprintAssignable, Category = "Career")
	FOnCareerMapClosed OnClosedDelegate;

	/** A session was started (it is pending or already running); the map has closed itself. */
	UPROPERTY(BlueprintAssignable, Category = "Career")
	FOnCareerSessionStarted OnSessionStartedDelegate;

	/** Uses this subsystem instead of the game instance's (tests: one that never writes to disk or travels). */
	void SetCareerSubsystem(UCareerSubsystem* InCareer);
	UCareerSubsystem* GetCareer() const;

	/** Reads the save again: the nodes, and the focus put on the CONTINUE stop and session when there is none. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void Refresh();

	/** Every stop, in road order. */
	const TArray<FCareerMapNode>& GetNodes() const { return Nodes; }
	const FCareerMapNode* FindNode(FName StopId) const;

	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetFocusedStopId() const { return FocusedStopId; }
	/** Shows a stop in the panel; the session in focus becomes its next unfinished one. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void FocusStop(FName StopId);

	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetFocusedSessionId() const { return FocusedSessionId; }
	/** Puts a session of the stop in focus; ignored for one the stop does not have. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void FocusSession(FName SessionId);

	/** Whether START would start something: the stop is open and the session in focus has goals. */
	UFUNCTION(BlueprintPure, Category = "Career")
	bool CanStartFocused() const;

	/** Starts the session in focus. False, with nothing changed, for a locked or coming-soon stop. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool StartFocusedSession();

	/** The stop in focus's signature challenge can start (UCareerSubsystem::CanStartChallenge): RACE shows. */
	bool CanStartFocusedChallenge() const;

	/** RACE: starts the focused stop's challenge (UCareerSubsystem::StartChallenge) and closes the map. False when it cannot. */
	bool StartFocusedChallenge();

	/** "RACE  ·  Beat the ferry"; empty when the challenge cannot start. */
	FText GetChallengeLabel() const;

	/** Where CONTINUE goes: CareerRules::ContinueStop and CareerMap::ContinueSession. */
	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetContinueStopId() const;
	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetContinueSessionId() const;

	/** Starts the career's next unfinished session, whatever is in focus. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	bool Continue();

	/** BACK: broadcasts OnClosed and leaves. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void Close();

	UFUNCTION(BlueprintCallable, Category = "Career")
	void FocusFirst();

	/** Keyboard and gamepad navigation. Public so tests can drive it. */
	FKiteMenuNavigator& GetNavigator();
	int32 GetRoadItem() const { return RoadItem; }
	int32 GetSessionsItem() const { return SessionsItem; }
	int32 GetStartItem() const { return StartItem; }
	int32 GetChallengeItem() const { return ChallengeItem; }
	int32 GetBackItem() const { return BackItem; }

	// --- What the screen shows. ---

	/** "STAMPS 0 / 1  ·  400 followers  ·  Nobody yet". */
	FText GetHeaderStatsText() const;
	/** The focused stop: "Mirror Lagoon". */
	FText GetStopTitleText() const;
	/** "The Golden Hour Club  ·  Coco". */
	FText GetStopCrewText() const;
	/** CareerMap::LoadoutText of the stop's default loadout. */
	FText GetStopLoadoutText() const;
	/** CareerMap::StopStatus. */
	FText GetStopStatusText() const;
	/** CareerMap::ChallengeStatus. */
	FText GetChallengeText() const;
	/** A session of the focused stop by place: "2  Upside down"; empty past its last. */
	FText GetSessionTitleText(int32 Index) const;
	/** "1 / 4 goals  ·  best 42.1"; no best before a scored run. */
	FText GetSessionStatusText(int32 Index) const;
	/** "CONTINUE  ·  Upside down" or "START  ·  Something with a grab"; empty when nothing can start. */
	FText GetStartLabel() const;

	// --- The postcard on arrival (CR5). ---

	/**
	 * The postcard shown over the map: the first one sent and not yet seen (CareerCards::NextPostcard),
	 * taken by the first Refresh, one per opening. None when there is none or it has been dismissed.
	 */
	UFUNCTION(BlueprintPure, Category = "Career")
	FName GetArrivalPostcardId() const { return ArrivalPostcardId; }
	/** A tap or any key on the postcard: it goes into the album (UCareerSubsystem::MarkPostcardSeen) and off the map. */
	UFUNCTION(BlueprintCallable, Category = "Career")
	void DismissPostcard();

	/** The most sessions a stop has: how many session buttons the panel builds. */
	static int32 MaxSessionsPerStop();

protected:
	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	const FCareerSave& GetSave() const;
	const FCareerStopDef* GetFocusedStop() const;
	const FCareerSessionDef* GetFocusedStopSession(int32 Index) const;
	bool StartSession(FName StopId, FName SessionId);
	void BuildNavigation();
	void SelectItem(int32 Index);

	TSharedRef<SWidget> BuildHeader();
	TSharedRef<SWidget> BuildRoad();
	TSharedRef<SWidget> BuildNode(int32 NodeIndex);
	TSharedRef<SWidget> BuildStopPanel();
	TSharedRef<SWidget> BuildSession(int32 Index);
	TSharedRef<SWidget> BuildArrivalPostcard();

	FName ArrivalPostcardId;
	bool bPostcardTaken = false;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ArrivalPostcardTexture;

	UPROPERTY(Transient)
	TObjectPtr<UCareerSubsystem> CareerOverride;

	TArray<FCareerMapNode> Nodes;
	FName FocusedStopId;
	FName FocusedSessionId;
	bool bRefreshed = false;
	/** Which row the navigator has selected: the rows draw their own highlight. */
	bool bRoadSelected = false;
	bool bSessionsSelected = false;

	FKiteMenuNavigator Navigator;
	int32 RoadItem = INDEX_NONE;
	int32 SessionsItem = INDEX_NONE;
	int32 StartItem = INDEX_NONE;
	int32 ChallengeItem = INDEX_NONE;
	int32 BackItem = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> BackgroundTexture;
	FSlateBrush BackgroundBrush;

	TSharedPtr<SButton> BackButton;
	TSharedPtr<SButton> StartButton;
	TSharedPtr<SButton> ChallengeButton;
	TArray<TSharedPtr<SButton>> NodeButtons;
	TArray<TSharedPtr<SButton>> SessionButtons;
	TSharedPtr<SWidget> RoadWidget;
	TSharedPtr<SWidget> SessionsWidget;
	TSharedPtr<class SScrollBox> Scroll;
};
