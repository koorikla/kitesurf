#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfSettingsWidget.h"
#include "UI/KiteSurfGearWidget.h"
#include "UI/KiteSurfSchoolWidget.h"
#include "UI/KiteSurfCareerMapWidget.h"
#include "UI/KiteSurfShackWidget.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerMap.h"
#include "Career/CareerSubsystem.h"
#include "School/LessonSubsystem.h"
#include "School/SchoolOnboarding.h"
#include "UI/KiteSurfMenuStyle.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfMenuVideo.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Engine/Texture2D.h"
#include "UI/KiteSurfControlsWidget.h"
#include "UI/KiteSurfMenuLayout.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "UI/KiteSurfGameInstance.h"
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
#include "Input/Reply.h"

UKiteSurfMainMenuWidget::UKiteSurfMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UKiteSurfMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (PlayButton)
	{
		PlayButton->OnClicked.AddDynamic(this, &UKiteSurfMainMenuWidget::OnPlayClicked);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddDynamic(this, &UKiteSurfMainMenuWidget::OnSettingsClicked);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddDynamic(this, &UKiteSurfMainMenuWidget::OnQuitClicked);
	}

	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}

	// The intro plays once, the first time the menu opens; then the loop runs behind the menus.
	if (UKiteSurfMenuVideoSubsystem* Videos = GetVideos())
	{
		IntroPlayer = Videos->ShouldPlayIntro() ? Videos->StartIntro() : nullptr;
		if (IntroPlayer)
		{
			bIntroPlaying = true;
			IntroStartTime = FPlatformTime::Seconds();
			IntroPlayer->OnFinished.AddUObject(this, &UKiteSurfMainMenuWidget::SkipIntro);
		}
		else
		{
			Videos->FinishIntro();
		}
	}

	FocusFirst();
	// A session left with MAP comes back to the career map.
	OpenRequestedScreen();
}

void UKiteSurfMainMenuWidget::NativeDestruct()
{
	if (IntroPlayer)
	{
		IntroPlayer->OnFinished.RemoveAll(this);
	}
	Super::NativeDestruct();
}

UKiteSurfMenuVideoSubsystem* UKiteSurfMainMenuWidget::GetVideos() const
{
	UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UKiteSurfMenuVideoSubsystem>() : nullptr;
}

void UKiteSurfMainMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// A video that never starts (no decoder, a broken file) must not hold the menu back.
	if (bIntroPlaying && IntroPlayer && !IntroPlayer->HasFrames() && FPlatformTime::Seconds() - IntroStartTime > IntroStartTimeoutSeconds)
	{
		UE_LOG(LogTemp, Warning, TEXT("The intro video did not start; showing the menu"));
		SkipIntro();
	}
}

void UKiteSurfMainMenuWidget::SkipIntro()
{
	if (!bIntroPlaying)
	{
		return;
	}
	bIntroPlaying = false;
	// The intro ends on white: fade that off the menu, but only if the intro was seen at all.
	FlashStartTime = IntroPlayer && IntroPlayer->HasFrames() ? FPlatformTime::Seconds() : 0.0;
	if (IntroPlayer)
	{
		IntroPlayer->OnFinished.RemoveAll(this);
	}
	if (UKiteSurfMenuVideoSubsystem* Videos = GetVideos())
	{
		Videos->FinishIntro();
	}
	FocusFirst();
}

FReply UKiteSurfMainMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bIntroPlaying)
	{
		SkipIntro();
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

TSharedRef<SWidget> UKiteSurfMainMenuWidget::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	// Fallback Slate UI: the key art fills the screen, with the menu and the controls on dark
	// panels on its emptier left side.
	BackgroundTexture = KiteSurfMenuStyle::LoadBackgroundTexture();
	KiteSurfMenuStyle::SetupBackgroundBrush(BackgroundBrush, BackgroundTexture);

	// Sized for the screen (KiteSurfMenuLayout): on a phone everything is scaled up so the
	// buttons are thumb-sized and the text readable, and kept clear of the island and the home
	// indicator; on a desktop it looks as it always did. The key bindings are behind CONTROLS
	// (HOW TO PLAY on a touch screen) rather than under the menu, where they ran off short screens.
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	bTouchLayout = Layout.bTouch;
	// On a touch screen the buttons are as tall as a thumb needs and no more, and the column is
	// kept tight so all of it shows at once on a phone (the pause menu's sizes).
	const int32 ButtonFont = 18;
	const float ButtonGap = Layout.bTouch ? 4.0f : 8.0f;

	auto MakeMenuButton = [&Layout, ButtonFont](TSharedPtr<SButton>& OutButton, EKiteButtonKind Kind, EKiteMenuIcon Icon, const FText& Label, TFunction<void()> OnClicked) -> TSharedRef<SWidget>
	{
		return KiteSurfMenuStyle::MakeButton(OutButton, Kind, Label, Icon, ButtonFont, Layout.MinTarget, MoveTemp(OnClicked));
	};

	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		// Title: big, bold and warm, with the subtitle on a little pill under it.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, Layout.bTouch ? 2.0f : 26.0f, 20.0f, Layout.bTouch ? 2.0f : 8.0f)
		.HAlign(HAlign_Center)
		[
			KiteSurfMenuStyle::MakeTitle(FText::FromString(TEXT("KITESURF")), Layout.bTouch ? 34 : 44)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, 0.0f, 20.0f, Layout.bTouch ? 4.0f : 24.0f)
		.HAlign(HAlign_Center)
		[
			KiteSurfMenuStyle::MakeChip(FText::FromString(TEXT("koorikla big air")), Layout.bTouch ? 12 : 11, KiteHUDPalette::Ink, KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.30f))
		];

	auto AddButton = [&Column, ButtonGap](const TSharedRef<SWidget>& Button)
	{
		Column->AddSlot()
		.AutoHeight()
		.Padding(30.0f, ButtonGap)
		[
			Button
		];
	};
	// FREE RIDE goes straight to the water and CAREER beside it opens the map: the primary one of
	// the two is FREE RIDE until a career session has been played, CAREER after (docs/story.md
	// section 7). The lines under them say what each rides and where the season stands. The rest
	// are glass, QUIT the quietest.
	const bool bCareerLeads = IsCareerLeading();
	AddButton(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.Padding(0.0f, 0.0f, 8.0f, 0.0f)
		[
			MakeMenuButton(SlatePlayButton, bCareerLeads ? EKiteButtonKind::Secondary : EKiteButtonKind::Primary, EKiteMenuIcon::Play, FText::FromString(TEXT("FREE RIDE")), [this]() { OnPlayClicked(); })
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			MakeMenuButton(SlateCareerButton, bCareerLeads ? EKiteButtonKind::Primary : EKiteButtonKind::Secondary, EKiteMenuIcon::Trophy, FText::FromString(TEXT("CAREER")), [this]() { OnCareerClicked(); })
		]);
	auto AddLine = [&Column, &Layout](TAttribute<FText> Text, float Below)
	{
		Column->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(30.0f, 0.0f, 30.0f, Below)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", Layout.bTouch ? 13 : 12))
			.ColorAndOpacity(KiteHUDPalette::InkDim)
			.Text(MoveTemp(Text))
		];
	};
	AddLine(TAttribute<FText>::CreateLambda([this]()
	{
		const UWorld* World = GetWorld();
		const UKiteSurfGameInstance* GI = World ? Cast<UKiteSurfGameInstance>(World->GetGameInstance()) : nullptr;
		return FText::FromString(GI ? GI->GetLoadoutSummary() : FString());
	}), 0.0f);
	AddLine(TAttribute<FText>::CreateLambda([this]() { return GetCareerLineText(); }), Layout.bTouch ? 2.0f : ButtonGap);
	AddButton(MakeMenuButton(SlateShackButton, EKiteButtonKind::Secondary, EKiteMenuIcon::School, FText::FromString(TEXT("KITE SHACK")), [this]() { OnShackClicked(); }));
	AddButton(MakeMenuButton(SlateSettingsButton, EKiteButtonKind::Secondary, EKiteMenuIcon::Settings, FText::FromString(TEXT("SETTINGS")), [this]() { OnSettingsClicked(); }));
	AddButton(MakeMenuButton(SlateControlsButton, EKiteButtonKind::Secondary, EKiteMenuIcon::Help, UKiteSurfControlsWidget::GetTitle(Layout.bTouch), [this]() { OnControlsClicked(); }));
	// No QUIT on iOS: Apple's guidelines leave closing an app to the system.
	if (KiteSurfMenuLayout::ShouldShowQuit())
	{
		AddButton(MakeMenuButton(SlateQuitButton, EKiteButtonKind::Quiet, EKiteMenuIcon::Quit, FText::FromString(TEXT("QUIT")), [this]() { OnQuitClicked(); }));
	}
	else
	{
		SlateQuitButton.Reset();
	}
	Column->AddSlot()
	.AutoHeight()
	[
		SNew(SSpacer).Size(FVector2D(1.0f, Layout.bTouch ? 2.0f : 22.0f))
	];

	// Down the left, clear of the kite and rider in the art. A list that scrolls if the window
	// is shorter than the menu.
	const TSharedRef<SScrollBox> Scroll = KiteSurfMenuLayout::MakeScrollBox();
	Scroll->AddSlot()[Column];
	const TSharedRef<SWidget> MenuContent = KiteSurfMenuLayout::WrapScreen(
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Center)
			.Padding(FMargin(Layout.bTouch ? 0.0f : 46.0f, 0.0f, 0.0f, 0.0f))
			[
				SNew(SBox)
				.WidthOverride(Layout.bTouch ? 440.0f : 420.0f)
				.MaxDesiredHeight_Lambda([]() { return FOptionalSize(static_cast<float>(KiteSurfMenuLayout::GetCurrent().ContentSize.Y)); })
				[
					KiteSurfMenuStyle::BuildPanel(Scroll)
				]
			]
		]
		// The kite school, offered and not forced: on a first run (tutorial neither done nor
		// skipped) a small pill in the bottom right corner, under the right thumb, starts it. It
		// stays clear of the menu list, so it never scrolls away; PLAY never starts a lesson.
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.0f, 0.0f, Layout.bTouch ? 8.0f : 46.0f, Layout.bTouch ? 4.0f : 30.0f))
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return ShouldOfferSchool() && !bIntroPlaying ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				KiteSurfMenuStyle::MakeButton(SlateSchoolOfferButton, EKiteButtonKind::Secondary, FText::FromString(TEXT("New to kiting? Try the KITE SCHOOL")),
					EKiteMenuIcon::School, Layout.bTouch ? 15 : 14, Layout.MinTarget, [this]() { OnSchoolOfferClicked(); })
			]
		]);
	const TSharedRef<SWidget> Backdrop = KiteSurfMenuStyle::BuildBackdrop(&BackgroundBrush, BackgroundTexture != nullptr,
		KiteSurfMenuStyle::MenuLoopBrush(GetGameInstance()), MenuContent);

	static constexpr double FlashSeconds = 0.7;
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			Backdrop
		]
		// The intro, over everything until it ends or is skipped.
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor::Black)
			.Padding(0.0f)
			.Visibility_Lambda([this]() { return bIntroPlaying ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SImage).Image_Lambda([this]() -> const FSlateBrush* { return IntroPlayer ? IntroPlayer->GetBrush() : nullptr; })
				]
				// "Tap to start" on a touch screen, inside the safe area.
				+ SOverlay::Slot()
				[
					KiteSurfMenuLayout::WrapScreen(
						SNew(SBox)
						.HAlign(HAlign_Right)
						.VAlign(VAlign_Bottom)
						.Padding(FMargin(0.0f, 0.0f, 16.0f, 6.0f))
						[
							KiteSurfMenuStyle::MakeChip(TAttribute<FText>::CreateLambda([]() { return KiteSurfMenuLayout::GetStartPrompt(); }), 14, KiteHUDPalette::Ink, KiteHUDPalette::Glass)
						])
				]
			]
		]
		// The white the intro ends on, fading off the menu.
		+ SOverlay::Slot()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.Visibility(EVisibility::HitTestInvisible)
			.BorderBackgroundColor_Lambda([this]()
			{
				const double Elapsed = FlashStartTime > 0.0 ? FPlatformTime::Seconds() - FlashStartTime : FlashSeconds;
				const float Alpha = FMath::Clamp(1.0f - static_cast<float>(Elapsed / FlashSeconds), 0.0f, 1.0f);
				return FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, Alpha * Alpha));
			})
		];
}

void UKiteSurfMainMenuWidget::OnPlayClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveGearWidget)
	{
		return;
	}

	// Straight onto the water with the player's loadout, first run included: the kite school is
	// opt-in (docs/tutorials.md 3.1). The first-run tutorial used to start here, and since leaving it
	// by MAIN MENU or quitting set no flag, every PLAY went back into lesson A1 and its 17 m kite for
	// 12 kn whatever gear the player had chosen. A lesson left pending (kitesurf.Lesson before the
	// menu) is dropped so the ride is a free ride.
	const UGameInstance* GameInstance = World->GetGameInstance();
	if (ULessonSubsystem* Lessons = GameInstance ? GameInstance->GetSubsystem<ULessonSubsystem>() : nullptr)
	{
		Lessons->ClearPendingLesson();
	}
	// Nor a career session: one left pending would start on the free ride's rider.
	if (UCareerSubsystem* Career = GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr)
	{
		Career->ClearPendingSession();
	}
	StartRide();
}

bool UKiteSurfMainMenuWidget::ShouldOfferSchool() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const USchoolOnboardingSubsystem* Onboarding = GameInstance ? GameInstance->GetSubsystem<USchoolOnboardingSubsystem>() : nullptr;
	return Onboarding && Onboarding->NeedsFirstRunTutorial();
}

void UKiteSurfMainMenuWidget::OnSchoolOfferClicked()
{
	UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	USchoolOnboardingSubsystem* Onboarding = GameInstance ? GameInstance->GetSubsystem<USchoolOnboardingSubsystem>() : nullptr;
	// The tutorial's first lesson without a pass: pending, then L_FlatWater, as the School's lessons.
	if (Onboarding && Onboarding->StartFirstRunTutorial())
	{
		if (UKiteSurfMenuVideoSubsystem* Videos = GetVideos())
		{
			Videos->PrepareLoadingScreen();
		}
		return;
	}
	// A1 to A3 passed already (now marked completed): the lesson menu has the rest.
	OnSchoolClicked();
}

void UKiteSurfMainMenuWidget::OnGearClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveGearWidget)
	{
		return;
	}

	// Wind, kite, board and rider; RIDE starts the ride with them.
	ActiveGearWidget = CreateWidget<UKiteSurfGearWidget>(World, UKiteSurfGearWidget::StaticClass());
	if (ActiveGearWidget)
	{
		ActiveGearWidget->OnConfirmedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::StartRide);
		ActiveGearWidget->OnCancelledDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnGearCancelled);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveGearWidget->AddToViewport(20);
		}
		ActiveGearWidget->FocusFirst();
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::StartRide()
{
	ActiveGearWidget = nullptr;
	if (UWorld* World = GetWorld())
	{
		FName MapToLoad = FName(UKiteSurfGameInstance::DefaultMapName);
		if (UKiteSurfGameInstance* GI = Cast<UKiteSurfGameInstance>(World->GetGameInstance()))
		{
			MapToLoad = FName(*GI->PendingMapName);
		}
		StartedRideMap = MapToLoad;
		// Only a world on screen travels: tests make menus in bare worlds, where opening a level
		// would act on whatever world the engine has.
		if (World->GetGameViewport() == nullptr)
		{
			return;
		}
		if (UKiteSurfMenuVideoSubsystem* Videos = GetVideos())
		{
			Videos->PrepareLoadingScreen();
		}
		UGameplayStatics::OpenLevel(World, MapToLoad);
	}
}

void UKiteSurfMainMenuWidget::OnGearCancelled()
{
	ActiveGearWidget = nullptr;
	ReturnFromSubScreen();
}

void UKiteSurfMainMenuWidget::ReturnFromSubScreen()
{
	// A screen opened from the shack goes back to the shack; any other, to this menu.
	if (ActiveShackWidget)
	{
		ActiveShackWidget->SetVisibility(ESlateVisibility::Visible);
		ActiveShackWidget->FocusFirst();
		return;
	}
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

bool UKiteSurfMainMenuWidget::IsCareerLeading() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UCareerSubsystem* Career = GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
	return Career && CareerMap::HasStarted(Career->GetSave());
}

FText UKiteSurfMainMenuWidget::GetCareerLineText() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UCareerSubsystem* Career = GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
	return CareerMap::MainMenuLine(Career ? Career->GetSave() : FCareerSave(), CareerCatalog::Get());
}

void UKiteSurfMainMenuWidget::OnCareerClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveCareerMapWidget)
	{
		return;
	}
	ActiveCareerMapWidget = CreateWidget<UKiteSurfCareerMapWidget>(World, UKiteSurfCareerMapWidget::StaticClass());
	if (ActiveCareerMapWidget)
	{
		ActiveCareerMapWidget->OnClosedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnCareerMapClosed);
		ActiveCareerMapWidget->OnSessionStartedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnCareerSessionStarted);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveCareerMapWidget->AddToViewport(20);
		}
		ActiveCareerMapWidget->FocusFirst();
		// One screen at a time: the menu comes back when the map closes.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnCareerMapClosed()
{
	ActiveCareerMapWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfMainMenuWidget::OnCareerSessionStarted(FName StopId, FName SessionId)
{
	// UCareerSubsystem::StartSession has opened the stop's map; the session starts when the rider spawns there.
	ActiveCareerMapWidget = nullptr;
	if (UKiteSurfMenuVideoSubsystem* Videos = GetVideos())
	{
		Videos->PrepareLoadingScreen();
	}
}

bool UKiteSurfMainMenuWidget::OpenRequestedScreen()
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UCareerSubsystem* Career = GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
	if (!Career || !Career->ConsumeMapRequest())
	{
		return false;
	}
	OnCareerClicked();
	return ActiveCareerMapWidget != nullptr;
}

void UKiteSurfMainMenuWidget::OnShackClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveShackWidget)
	{
		return;
	}
	ActiveShackWidget = CreateWidget<UKiteSurfShackWidget>(World, UKiteSurfShackWidget::StaticClass());
	if (ActiveShackWidget)
	{
		ActiveShackWidget->OnClosedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnShackClosed);
		ActiveShackWidget->OnTipsDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnShackTips);
		ActiveShackWidget->OnGearDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnShackGear);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveShackWidget->AddToViewport(20);
		}
		ActiveShackWidget->FocusFirst();
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnShackClosed()
{
	ActiveShackWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfMainMenuWidget::OnShackTips()
{
	OnSchoolClicked();
	if (ActiveShackWidget && ActiveSchoolWidget)
	{
		ActiveShackWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnShackGear()
{
	OnGearClicked();
	if (ActiveShackWidget && ActiveGearWidget)
	{
		ActiveShackWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnSchoolClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveSchoolWidget)
	{
		return;
	}
	ActiveSchoolWidget = CreateWidget<UKiteSurfSchoolWidget>(World, UKiteSurfSchoolWidget::StaticClass());
	if (ActiveSchoolWidget)
	{
		ActiveSchoolWidget->OnClosedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnSchoolClosed);
		ActiveSchoolWidget->OnLessonStartedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnSchoolLessonStarted);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveSchoolWidget->AddToViewport(20);
		}
		ActiveSchoolWidget->FocusFirst();
		// One screen at a time: the menu comes back when the lesson menu closes.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnSchoolClosed()
{
	ActiveSchoolWidget = nullptr;
	ReturnFromSubScreen();
}

void UKiteSurfMainMenuWidget::OnSchoolLessonStarted(FName LessonId)
{
	// ULessonSubsystem::StartLesson has opened the lesson's map (L_FlatWater); the lesson starts
	// when the rider spawns there.
	ActiveSchoolWidget = nullptr;
	if (ActiveShackWidget)
	{
		ActiveShackWidget->RemoveFromParent();
		ActiveShackWidget = nullptr;
	}
	if (UKiteSurfMenuVideoSubsystem* Videos = GetVideos())
	{
		Videos->PrepareLoadingScreen();
	}
}

void UKiteSurfMainMenuWidget::OnSettingsClicked()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TSubclassOf<UKiteSurfSettingsWidget> ClassToSpawn = SettingsWidgetClass ? SettingsWidgetClass : TSubclassOf<UKiteSurfSettingsWidget>(UKiteSurfSettingsWidget::StaticClass());
	ActiveSettingsWidget = CreateWidget<UKiteSurfSettingsWidget>(World, ClassToSpawn);
	if (ActiveSettingsWidget)
	{
		ActiveSettingsWidget->OnBackClickedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnSettingsClosed);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveSettingsWidget->AddToViewport(20);
		}
		ActiveSettingsWidget->FocusFirst();

		// One screen at a time: the menu comes back when settings close.
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnSettingsClosed()
{
	ActiveSettingsWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfMainMenuWidget::OnControlsClicked()
{
	UWorld* World = GetWorld();
	if (!World || ActiveControlsWidget)
	{
		return;
	}
	ActiveControlsWidget = CreateWidget<UKiteSurfControlsWidget>(World, UKiteSurfControlsWidget::StaticClass());
	if (ActiveControlsWidget)
	{
		ActiveControlsWidget->OnClosedDelegate.AddDynamic(this, &UKiteSurfMainMenuWidget::OnControlsClosed);
		if (World->GetGameViewport() != nullptr)
		{
			ActiveControlsWidget->AddToViewport(20);
		}
		ActiveControlsWidget->FocusFirst();
		SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UKiteSurfMainMenuWidget::OnControlsClosed()
{
	ActiveControlsWidget = nullptr;
	SetVisibility(ESlateVisibility::Visible);
	FocusFirst();
}

void UKiteSurfMainMenuWidget::OnQuitClicked()
{
	if (UWorld* World = GetWorld())
	{
		UKismetSystemLibrary::QuitGame(World, GetOwningPlayer(), EQuitPreference::Quit, false);
	}
}

void UKiteSurfMainMenuWidget::FocusFirst()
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

FKiteMenuNavigator& UKiteSurfMainMenuWidget::GetNavigator()
{
	if (Navigator.Num() == 0)
	{
		BuildNavigation();
		Navigator.Select(Navigator.DefaultIndex);
	}
	return Navigator;
}

void UKiteSurfMainMenuWidget::BuildNavigation()
{
	Navigator.Reset();
	Navigator.OnAction = [this](FKiteMenuNavigator::EAction Action)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, Action == FKiteMenuNavigator::EAction::Activated ? EKiteMenuSound::Select : EKiteMenuSound::Move);
	};
	MenuItemNames.Reset();
	auto Add = [this](const TSharedPtr<SButton>& Button, const FString& Name, TFunction<void()> Activate)
	{
		Navigator.AddButton(Button, MoveTemp(Activate));
		MenuItemNames.Add(Name);
	};
	// The free ride keeps the name PLAY and the first place: one press from the menu, on any save.
	Add(SlatePlayButton, TEXT("PLAY"), [this]() { OnPlayClicked(); });
	Add(SlateCareerButton, TEXT("CAREER"), [this]() { OnCareerClicked(); });
	Add(SlateShackButton, TEXT("KITE SHACK"), [this]() { OnShackClicked(); });
	Add(SlateSettingsButton, TEXT("SETTINGS"), [this]() { OnSettingsClicked(); });
	Add(SlateControlsButton, UKiteSurfControlsWidget::GetTitle(KiteSurfMenuLayout::IsTouchUI()).ToString(), [this]() { OnControlsClicked(); });
	if (KiteSurfMenuLayout::ShouldShowQuit())
	{
		Add(SlateQuitButton, TEXT("QUIT"), [this]() { OnQuitClicked(); });
	}
	// Last: it is drawn apart from the list, in the bottom right corner.
	if (ShouldOfferSchool())
	{
		Add(SlateSchoolOfferButton, TEXT("KITE SCHOOL"), [this]() { OnSchoolOfferClicked(); });
	}
	// The keys start on the primary button: FREE RIDE, or CAREER once the season is under way.
	Navigator.DefaultIndex = IsCareerLeading() ? 1 : 0;
}

FReply UKiteSurfMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (bIntroPlaying)
	{
		SkipIntro();
		return FReply::Handled();
	}

	const FKey Key = InKeyEvent.GetKey();
	if (GetNavigator().HandleKey(Key))
	{
		return FReply::Handled();
	}
	if ((Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right) && KiteSurfMenuLayout::ShouldShowQuit())
	{
		OnQuitClicked();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}
