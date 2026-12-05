#include "UI/KiteSurfControlsWidget.h"
#include "UI/KiteSurfControlsLegend.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfMenuStyle.h"
#include "Engine/Texture2D.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KiteSurfControls"

namespace KiteSurfControlsWidgetPrivate
{
	FAutoConsoleCommand OpenControlsCommand(
		TEXT("kitesurf.OpenControls"),
		TEXT("Opens the CONTROLS (HOW TO PLAY on a touch screen) screen from whichever menu is on screen."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			for (TObjectIterator<UKiteSurfPauseMenuWidget> It; It; ++It)
			{
				if (It->IsInViewport())
				{
					It->OnControlsClicked();
					return;
				}
			}
			for (TObjectIterator<UKiteSurfMainMenuWidget> It; It; ++It)
			{
				if (It->IsInViewport())
				{
					It->OnControlsClicked();
					return;
				}
			}
		}));
}

UKiteSurfControlsWidget::UKiteSurfControlsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

FText UKiteSurfControlsWidget::GetTitle(bool bTouch)
{
	return bTouch ? LOCTEXT("HowToPlay", "HOW TO PLAY") : LOCTEXT("Controls", "CONTROLS");
}

TSharedRef<SWidget> UKiteSurfControlsWidget::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	bTouchNotes = !Layout.ShowsKeyBindings();
	const float NoteWidth = FMath::Clamp(static_cast<float>(Layout.ContentSize.X) - 40.0f, 300.0f, 820.0f);

	ScrollBox = KiteSurfMenuLayout::MakeScrollBox();
	ScrollBox->AddSlot()
	.Padding(FMargin(4.0f, 8.0f, 16.0f, 8.0f))
	[
		bTouchNotes ? KiteSurfControlsLegend::BuildTouchNotes(NoteWidth) : KiteSurfControlsLegend::Build()
	];

	const TSharedRef<SWidget> Screen = SNew(SBox)
		.HAlign(HAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 10.0f)
			[
				KiteSurfMenuLayout::MakeHeader(Layout, GetTitle(bTouchNotes), BackButton, [this]() { Close(); })
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				KiteSurfMenuStyle::BuildPanel(ScrollBox.ToSharedRef())
			]
		];

	BuildNavigation();
	// Over the paused game, dimmed; from the main menu (which hides itself), over the menu art and video.
	TSharedRef<SWidget> Root = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(bDuringRide ? KiteSurfMenuStyle::GetScrimColor() : FLinearColor(0.01f, 0.03f, 0.07f, 0.35f))
		.Padding(0.0f)
		[
			KiteSurfMenuLayout::WrapScreen(Screen)
		];
	if (!bDuringRide)
	{
		BackgroundTexture = KiteSurfMenuStyle::LoadBackgroundTexture();
		KiteSurfMenuStyle::SetupBackgroundBrush(BackgroundBrush, BackgroundTexture);
		Root = KiteSurfMenuStyle::BuildBackdrop(&BackgroundBrush, BackgroundTexture != nullptr, KiteSurfMenuStyle::MenuLoopBrush(GetGameInstance()), Root);
	}
	return Root;
}

void UKiteSurfControlsWidget::Close()
{
	OnClosedDelegate.Broadcast();
	RemoveFromParent();
}

void UKiteSurfControlsWidget::FocusFirst()
{
	BuildNavigation();
	Navigator.Select(Navigator.DefaultIndex);
	if (const TSharedPtr<SWidget> Widget = GetCachedWidget())
	{
		FSlateApplication::Get().SetKeyboardFocus(Widget);
	}
}

FKiteMenuNavigator& UKiteSurfControlsWidget::GetNavigator()
{
	if (Navigator.Num() == 0)
	{
		BuildNavigation();
		Navigator.Select(Navigator.DefaultIndex);
	}
	return Navigator;
}

void UKiteSurfControlsWidget::BuildNavigation()
{
	Navigator.Reset();
	Navigator.OnAction = [this](FKiteMenuNavigator::EAction Action)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, Action == FKiteMenuNavigator::EAction::Activated ? EKiteMenuSound::Back : EKiteMenuSound::Move);
	};
	Navigator.AddButton(BackButton, [this]() { Close(); });
}

FReply UKiteSurfControlsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	// One item (BACK): up and down scroll the list instead of moving a selection.
	const bool bUp = Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::PageUp;
	const bool bDown = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::PageDown;
	if ((bUp || bDown) && ScrollBox.IsValid())
	{
		const float Step = (Key == EKeys::PageUp || Key == EKeys::PageDown) ? 400.0f : 80.0f;
		ScrollBox->SetScrollOffset(FMath::Clamp(ScrollBox->GetScrollOffset() + (bUp ? -Step : Step), 0.0f, ScrollBox->GetScrollOffsetOfEnd()));
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Back);
		Close();
		return FReply::Handled();
	}
	if (GetNavigator().HandleKey(Key))
	{
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

#undef LOCTEXT_NAMESPACE
