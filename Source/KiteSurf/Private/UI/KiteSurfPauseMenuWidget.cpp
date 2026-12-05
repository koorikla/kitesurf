#include "UI/KiteSurfPauseMenuWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfMenuStyle.h"
#include "UI/KiteSurfControlsLegend.h"
#include "UI/KiteSurfControlsWidget.h"
#include "UI/KiteSurfMenuLayout.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UI/KiteSurfSettingsWidget.h"
#include "UI/KiteSurfGearWidget.h"
#include "UI/KiteSurfSchoolWidget.h"
#include "School/LessonDirector.h"
#include "School/SchoolOnboarding.h"
#include "EngineUtils.h"
#include "Tricks/FreestyleHeatSubsystem.h"
#include "Tricks/TrickSessionSubsystem.h"
#include "Components/Button.h"
#include "Blueprint/WidgetTree.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Input/Reply.h"

UKiteSurfPauseMenuWidget::UKiteSurfPauseMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UKiteSurfPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnResumeClicked);
	}
	if (RestartButton)
	{
		RestartButton->OnClicked.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnRestartClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnSettingsClicked);
	}
	if (MainMenuButton)
	{
		MainMenuButton->OnClicked.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnMainMenuClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnQuitClicked);
	}

	FocusFirst();
}

bool UKiteSurfPauseMenuWidget::WantsControlsItem() const
{
	// On a desktop wide enough, the bindings stand beside the menu as they always did; on a touch
	// screen (or a narrow window) they are a menu item instead.
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	return !(Layout.ShowsKeyBindings() && Layout.ContentSize.X >= LegendBesideMinWidth);
}

TArray<UKiteSurfPauseMenuWidget::FPauseEntry> UKiteSurfPauseMenuWidget::GetEntries()
{
	TArray<FPauseEntry> Entries;
	auto Add = [&Entries](TSharedPtr<SButton>& Button, const FString& Name, TAttribute<FText> Label, TFunction<void()> Action, EKiteMenuIcon Icon = EKiteMenuIcon::None, EKiteButtonKind Kind = EKiteButtonKind::Secondary)
	{
		FPauseEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Button = &Button;
		Entry.Name = Name;
		Entry.Label = MoveTemp(Label);
		Entry.Action = MoveTemp(Action);
		Entry.Icon = Icon;
		Entry.Kind = Kind;
	};
	Add(SlateResumeButton, TEXT("RESUME"), FText::FromString(TEXT("RESUME")), [this]() { OnResumeClicked(); }, EKiteMenuIcon::Play, EKiteButtonKind::Primary);
	Add(SlateRestartButton, TEXT("RESTART"), FText::FromString(TEXT("RESTART")), [this]() { OnRestartClicked(); }, EKiteMenuIcon::Restart);
	Add(SlateGearButton, TEXT("GEAR"), FText::FromString(TEXT("GEAR")), [this]() { OnGearClicked(); }, EKiteMenuIcon::Kite);
	Add(SlateSessionButton, TEXT("BEST-THREE SESSION"), FText::FromString(TEXT("BEST-THREE SESSION (90 s)")), [this]() { OnSessionClicked(); }, EKiteMenuIcon::Timer);
	// After the session, so the items above keep their places: SCHOOL in free ride, the lesson's three in a lesson.
	if (bLessonItems)
	{
		Add(SlateRetryLessonButton, TEXT("RETRY LESSON"), FText::FromString(TEXT("RETRY LESSON")), [this]() { OnRetryLessonClicked(); }, EKiteMenuIcon::Restart);
		Add(SlateLessonMenuButton, TEXT("LESSON MENU"), FText::FromString(TEXT("LESSON MENU")), [this]() { OnSchoolClicked(); }, EKiteMenuIcon::School);
		Add(SlateFreeRideButton, TEXT("FREE RIDE"), TAttribute<FText>::CreateLambda([this]() { return GetFreeRideLabel(); }), [this]() { OnFreeRideClicked(); }, EKiteMenuIcon::Right);
	}
	else
	{
		Add(SlateSchoolButton, TEXT("SCHOOL"), FText::FromString(TEXT("SCHOOL")), [this]() { OnSchoolClicked(); }, EKiteMenuIcon::School);
		// The freestyle heat after SCHOOL: free ride only, since a heat cannot start in a lesson.
		Add(SlateHeatButton, TEXT("FREESTYLE HEAT"), FText::FromString(GetHeatLabel()), [this]() { OnHeatClicked(); }, EKiteMenuIcon::Trophy);
	}
	Add(SlateSettingsButton, TEXT("SETTINGS"), FText::FromString(TEXT("SETTINGS")), [this]() { OnSettingsClicked(); }, EKiteMenuIcon::Settings);
	if (WantsControlsItem())
	{
		const FText Title = UKiteSurfControlsWidget::GetTitle(KiteSurfMenuLayout::IsTouchUI());
		Add(SlateControlsButton, Title.ToString(), Title, [this]() { OnControlsClicked(); }, EKiteMenuIcon::Help);
	}
	Add(SlateMainMenuButton, TEXT("MAIN MENU"), FText::FromString(TEXT("MAIN MENU")), [this]() { OnMainMenuClicked(); }, EKiteMenuIcon::Home, EKiteButtonKind::Quiet);
	// No QUIT on iOS: Apple's guidelines leave closing an app to the system.
	if (KiteSurfMenuLayout::ShouldShowQuit())
	{
		Add(SlateQuitButton, TEXT("QUIT"), FText::FromString(TEXT("QUIT")), [this]() { OnQuitClicked(); }, EKiteMenuIcon::Quit, EKiteButtonKind::Quiet);
	}
	return Entries;
}

TSharedRef<SWidget> UKiteSurfPauseMenuWidget::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}
	bLessonItems = GetRunningLesson() != nullptr;

	// Sized for the screen (KiteSurfMenuLayout). The items fill as many columns as the height
	// needs: one on a desktop, two on a phone in landscape, where a single column of thumb-sized
	// buttons would run off the bottom.
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	const TArray<FPauseEntry> Entries = GetEntries();
	const float Gap = Layout.bTouch ? 5.0f : 6.0f;
	const float ItemHeight = FMath::Max(Layout.MinTarget, 44.0f) + 2.0f * Gap;
	const float TitleHeight = (Layout.bTouch ? 64.0f : 90.0f) + 24.0f; // and the panel's padding
	// Never more columns than fit across: the list scrolls down instead of running off the side.
	const float ColumnGap = 14.0f;
	const float PanelSidePadding = 25.0f;
	const float WidthForColumns = static_cast<float>(Layout.ContentSize.X) - 2.0f * PanelSidePadding;
	const float ColumnWidth = FMath::Min(Layout.bTouch ? 410.0f : 380.0f, WidthForColumns); // wide enough for the longest label
	Columns = KiteSurfMenuLayout::ColumnsToFit(Entries.Num(), ItemHeight, static_cast<float>(Layout.ContentSize.Y) - TitleHeight);
	Columns = KiteSurfMenuLayout::ColumnsThatFit(Columns, ColumnWidth, ColumnGap, WidthForColumns);
	RowsPerColumn = FMath::DivideAndRoundUp(FMath::Max(Entries.Num(), 1), Columns);
	const int32 ButtonFont = Layout.bTouch ? 18 : 16;

	TSharedRef<SHorizontalBox> Grid = SNew(SHorizontalBox);
	TSharedPtr<SVerticalBox> Column;
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		if (Index % RowsPerColumn == 0)
		{
			Grid->AddSlot()
			.AutoWidth()
			.Padding(Index == 0 ? 0.0f : ColumnGap, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(ColumnWidth)
				[
					SAssignNew(Column, SVerticalBox)
				]
			];
		}
		const FPauseEntry& Entry = Entries[Index];
		const TFunction<void()> Action = Entry.Action;
		Column->AddSlot()
		.AutoHeight()
		.Padding(0.0f, Gap)
		[
			KiteSurfMenuStyle::MakeButton(*Entry.Button, Entry.Kind, Entry.Label, Entry.Icon, ButtonFont, Layout.MinTarget, Action)
		];
	}

	const TSharedRef<SScrollBox> MenuScroll = KiteSurfMenuLayout::MakeScrollBox();
	MenuScroll->AddSlot()
	.Padding(FMargin(PanelSidePadding, 0.0f, PanelSidePadding, Layout.bTouch ? 14.0f : 25.0f))
	[
		Grid
	];
	// Only if the items do not all fit (a lesson's eleven on a phone): then a finger on a button
	// drags the list. A menu that fits keeps buttons that forgive a thumb that slides a little.
	if (RowsPerColumn * ItemHeight > static_cast<float>(Layout.ContentSize.Y) - TitleHeight)
	{
		KiteSurfMenuLayout::ButtonsTapNotDrag(Grid);
	}
	Navigator.AddScrollBox(MenuScroll);

	TSharedRef<SWidget> Menu = SNew(SVerticalBox)
		// Title
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, Layout.bTouch ? 8.0f : 25.0f, 20.0f, Layout.bTouch ? 8.0f : 20.0f)
		.HAlign(HAlign_Center)
		[
			KiteSurfMenuStyle::MakeTitle(FText::FromString(TEXT("PAUSED")), Layout.bTouch ? 30 : 34)
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			MenuScroll
		];

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.MaxDesiredHeight_Lambda([]() { return FOptionalSize(static_cast<float>(KiteSurfMenuLayout::GetCurrent().ContentSize.Y)); })
			[
				KiteSurfMenuStyle::BuildPanel(Menu)
			]
		];
	if (!WantsControlsItem())
	{
		const TSharedRef<SScrollBox> LegendScroll = KiteSurfMenuLayout::MakeScrollBox();
		LegendScroll->AddSlot()[KiteSurfControlsLegend::Build()];
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(40.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SBox)
			.MaxDesiredHeight_Lambda([]() { return FOptionalSize(static_cast<float>(KiteSurfMenuLayout::GetCurrent().ContentSize.Y)); })
			[
				KiteSurfMenuStyle::BuildPanel(
					SNew(SBox)
					.Padding(FMargin(14.0f, 6.0f))
					[
						LegendScroll
					])
			]
		];
	}

	// The paused game dimmed behind glass panels.
	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(KiteSurfMenuStyle::GetScrimColor())
		.Padding(0.0f)
		[
			KiteSurfMenuLayout::WrapScreen(
				SNew(SBox)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					Row
				])
		];
}

void UKiteSurfPauseMenuWidget::OnResumeClicked()
{
	if (UWorld* World = GetWorld())
	{
		if (!UGameplayStatics::SetGamePaused(World, false))
		{
			if (AWorldSettings* WS = World->GetWorldSettings())
			{
				WS->SetPauserPlayerState(nullptr);
			}
		}
	}

	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}

	OnResumeClickedDelegate.Broadcast();
	RemoveFromParent();
}

void UKiteSurfPauseMenuWidget::OnSessionClicked()
{
	if (UWorld* World = GetWorld())
	{
		if (UTrickSessionSubsystem* Sessions = World->GetSubsystem<UTrickSessionSubsystem>())
		{
			Sessions->StartSession(UTrickSessionSubsystem::DefaultSessionSeconds);
		}
	}
	OnResumeClicked();
}

FString UKiteSurfPauseMenuWidget::GetHeatLabel()
{
	return FString::Printf(TEXT("FREESTYLE HEAT (%d tricks)"), FFreestyleHeat::DefaultAttempts);
}

void UKiteSurfPauseMenuWidget::OnHeatClicked()
{
	if (UWorld* World = GetWorld())
	{
		if (UFreestyleHeatSubsystem* Heats = World->GetSubsystem<UFreestyleHeatSubsystem>())
		{
			// Refused with a notice while a session or a lesson runs.
			Heats->StartHeat(FFreestyleHeat::DefaultAttempts);
		}
	}
	OnResumeClicked();
}

void UKiteSurfPauseMenuWidget::OnRestartClicked()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		FString LevelName = World->GetName();
		if (LevelName.IsEmpty() || LevelName.StartsWith(TEXT("UEDPIE")))
		{
			FName MapToLoad = FName(TEXT("L_OpenWater"));
			if (UKiteSurfGameInstance* GI = Cast<UKiteSurfGameInstance>(World->GetGameInstance()))
			{
				MapToLoad = FName(*GI->PendingMapName);
			}
			UGameplayStatics::OpenLevel(World, MapToLoad);
		}
		else
		{
			UGameplayStatics::OpenLevel(World, FName(*LevelName));
		}
	}
}

void UKiteSurfPauseMenuWidget::OnSettingsClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveSettingsWidget)
	{
		return;
	}

	TSubclassOf<UKiteSurfSettingsWidget> ClassToSpawn = SettingsWidgetClass ? SettingsWidgetClass : TSubclassOf<UKiteSurfSettingsWidget>(UKiteSurfSettingsWidget::StaticClass());
	ActiveSettingsWidget = CreateWidget<UKiteSurfSettingsWidget>(World, ClassToSpawn);
	if (ActiveSettingsWidget)
	{
		ActiveSettingsWidget->OnBackClickedDelegate.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnSettingsClosed);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveSettingsWidget->AddToViewport(110); // above the pause menu
		}
		ActiveSettingsWidget->FocusFirst();

		// One screen at a time: the pause menu comes back when settings close.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfPauseMenuWidget::OnSettingsClosed()
{
	ActiveSettingsWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfPauseMenuWidget::OnControlsClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveControlsWidget)
	{
		return;
	}
	ActiveControlsWidget = CreateWidget<UKiteSurfControlsWidget>(World, UKiteSurfControlsWidget::StaticClass());
	if (ActiveControlsWidget)
	{
		ActiveControlsWidget->bDuringRide = true;
		ActiveControlsWidget->OnClosedDelegate.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnControlsClosed);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveControlsWidget->AddToViewport(110); // above the pause menu
		}
		ActiveControlsWidget->FocusFirst();
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfPauseMenuWidget::OnControlsClosed()
{
	ActiveControlsWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfPauseMenuWidget::OnGearClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveGearWidget)
	{
		return;
	}

	ActiveGearWidget = CreateWidget<UKiteSurfGearWidget>(World, UKiteSurfGearWidget::StaticClass());
	if (ActiveGearWidget)
	{
		ActiveGearWidget->bDuringRide = true;
		ActiveGearWidget->OnConfirmedDelegate.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnGearClosed);
		ActiveGearWidget->OnCancelledDelegate.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnGearClosed);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveGearWidget->AddToViewport(110); // above the pause menu
		}
		ActiveGearWidget->FocusFirst();

		// One screen at a time: the pause menu comes back when the gear screen closes.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfPauseMenuWidget::OnGearClosed()
{
	ActiveGearWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

ALessonDirector* UKiteSurfPauseMenuWidget::GetRunningLesson() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ALessonDirector> It(World); It; ++It)
	{
		if (IsValid(*It) && It->IsRunning())
		{
			return *It;
		}
	}
	return nullptr;
}

void UKiteSurfPauseMenuWidget::OnSchoolClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveSchoolWidget)
	{
		return;
	}
	ActiveSchoolWidget = CreateWidget<UKiteSurfSchoolWidget>(World, UKiteSurfSchoolWidget::StaticClass());
	if (ActiveSchoolWidget)
	{
		ActiveSchoolWidget->bDuringRide = true;
		ActiveSchoolWidget->OnClosedDelegate.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnSchoolClosed);
		ActiveSchoolWidget->OnLessonStartedDelegate.AddDynamic(this, &UKiteSurfPauseMenuWidget::OnSchoolLessonStarted);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveSchoolWidget->AddToViewport(110); // above the pause menu
		}
		ActiveSchoolWidget->FocusFirst();

		// One screen at a time: the pause menu comes back when the lesson menu closes.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfPauseMenuWidget::OnSchoolClosed()
{
	ActiveSchoolWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfPauseMenuWidget::OnSchoolLessonStarted(FName LessonId)
{
	ActiveSchoolWidget = nullptr;
	OnResumeClicked();
}

void UKiteSurfPauseMenuWidget::OnRetryLessonClicked()
{
	if (ALessonDirector* Director = GetRunningLesson())
	{
		Director->Retry();
	}
	OnResumeClicked();
}

void UKiteSurfPauseMenuWidget::OnFreeRideClicked()
{
	if (ALessonDirector* Director = GetRunningLesson())
	{
		// In the first-run tutorial this is SKIP TUTORIAL: it also sets bSkipOnboarding (S7).
		USchoolOnboardingSubsystem* Onboarding = GetOnboarding();
		if (Onboarding && Onboarding->IsTutorialLesson(Director))
		{
			Onboarding->SkipTutorial(Director);
		}
		else
		{
			Director->ExitToFreeRide();
		}
	}
	OnResumeClicked();
}

USchoolOnboardingSubsystem* UKiteSurfPauseMenuWidget::GetOnboarding() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<USchoolOnboardingSubsystem>() : nullptr;
}

bool UKiteSurfPauseMenuWidget::ShowsSkipTutorial() const
{
	const USchoolOnboardingSubsystem* Onboarding = GetOnboarding();
	return Onboarding && Onboarding->IsTutorialLesson(GetRunningLesson());
}

FText UKiteSurfPauseMenuWidget::GetFreeRideLabel() const
{
	return FText::FromString(ShowsSkipTutorial() ? TEXT("SKIP TUTORIAL") : TEXT("FREE RIDE"));
}

void UKiteSurfPauseMenuWidget::OnMainMenuClicked()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		UGameplayStatics::OpenLevel(World, FName(TEXT("L_MainMenu")));
	}
}

void UKiteSurfPauseMenuWidget::OnQuitClicked()
{
	if (UWorld* World = GetWorld())
	{
		// A trick landed for the first time this session saves itself (TrickTrackerComponent::
		// StepTracker), but any other unsaved change (settings, a session or heat best) would
		// otherwise be lost on quit (review batch D, problem 7).
		if (UKiteSurfGameInstance* GI = Cast<UKiteSurfGameInstance>(World->GetGameInstance()))
		{
			GI->SaveSettingsToDisk();
		}
		UGameplayStatics::SetGamePaused(World, false);
		UKismetSystemLibrary::QuitGame(World, GetOwningPlayer(), EQuitPreference::Quit, false);
	}
}

void UKiteSurfPauseMenuWidget::FocusFirst()
{
	// The menu itself holds keyboard focus and routes keys to its navigator; the controls are
	// built not to take focus, so a mouse click does not leave the keys on one of them.
	BuildNavigation();
	Navigator.Select(Navigator.DefaultIndex);
	if (const TSharedPtr<SWidget> Widget = GetCachedWidget())
	{
		FSlateApplication::Get().SetKeyboardFocus(Widget);
	}
}

FKiteMenuNavigator& UKiteSurfPauseMenuWidget::GetNavigator()
{
	if (Navigator.Num() == 0)
	{
		BuildNavigation();
		Navigator.Select(Navigator.DefaultIndex);
	}
	return Navigator;
}

void UKiteSurfPauseMenuWidget::BuildNavigation()
{
	Navigator.Reset();
	Navigator.OnAction = [this](FKiteMenuNavigator::EAction Action)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, Action == FKiteMenuNavigator::EAction::Activated ? EKiteMenuSound::Select : EKiteMenuSound::Move);
	};
	bLessonItems = GetRunningLesson() != nullptr;
	MenuItemNames.Reset();
	for (const FPauseEntry& Entry : GetEntries())
	{
		FKiteMenuNavigator::FItem Item;
		Item.Activate = Entry.Action;
		Item.Widget = *Entry.Button;
		const TWeakPtr<SButton> WeakButton = *Entry.Button;
		Item.Highlight = [WeakButton](bool bSelected)
		{
			if (const TSharedPtr<SButton> Pinned = WeakButton.Pin())
			{
				Pinned->SetBorderBackgroundColor(bSelected ? FLinearColor(1.0f, 0.8f, 0.15f) : FLinearColor::White);
			}
		};
		if (Columns > 1)
		{
			// In columns, left and right go to the item beside.
			Item.Adjust = [this](int32 Direction)
			{
				const int32 Target = Navigator.GetSelected() + Direction * RowsPerColumn;
				if (Target >= 0 && Target < Navigator.Num())
				{
					Navigator.Select(Target);
				}
			};
		}
		Navigator.AddItem(MoveTemp(Item));
		MenuItemNames.Add(Entry.Name);
	}
}

FReply UKiteSurfPauseMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (GetNavigator().HandleKey(Key))
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right)
	{
		OnResumeClicked();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}
