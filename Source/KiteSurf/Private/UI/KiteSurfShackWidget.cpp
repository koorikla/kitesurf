#include "UI/KiteSurfShackWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerGear.h"
#include "Career/CareerHUD.h"
#include "Career/CareerSubsystem.h"
#include "Widgets/Layout/SBorder.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfMenuStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Reply.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KiteSurfShackWidget"

UKiteSurfShackWidget::UKiteSurfShackWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UKiteSurfShackWidget::OnTipsClicked()
{
	OnTipsDelegate.Broadcast();
}

void UKiteSurfShackWidget::OnGearClicked()
{
	OnGearDelegate.Broadcast();
}

void UKiteSurfShackWidget::Close()
{
	OnClosedDelegate.Broadcast();
	RemoveFromParent();
}

void UKiteSurfShackWidget::FocusFirst()
{
	BuildNavigation();
	Navigator.Select(Navigator.DefaultIndex);
	if (const TSharedPtr<SWidget> Widget = GetCachedWidget())
	{
		FSlateApplication::Get().SetKeyboardFocus(Widget);
	}
}

FKiteMenuNavigator& UKiteSurfShackWidget::GetNavigator()
{
	if (Navigator.Num() == 0)
	{
		BuildNavigation();
		Navigator.Select(Navigator.DefaultIndex);
	}
	return Navigator;
}

void UKiteSurfShackWidget::BuildNavigation()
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
	Add(TipsButton, TEXT("TIPS"), [this]() { OnTipsClicked(); });
	Add(GearButton, TEXT("GEAR"), [this]() { OnGearClicked(); });
	Add(BackButton, TEXT("BACK"), [this]() { Close(); });
}

void UKiteSurfShackWidget::NativeConstruct()
{
	Super::NativeConstruct();
	FocusFirst();
}

FReply UKiteSurfShackWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (GetNavigator().HandleKey(Key))
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Back);
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

TSharedRef<SWidget> UKiteSurfShackWidget::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}
	BackgroundTexture = KiteSurfMenuStyle::LoadBackgroundTexture();
	KiteSurfMenuStyle::SetupBackgroundBrush(BackgroundBrush, BackgroundTexture);

	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	auto Caption = [](TAttribute<FText> Text) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock)
			.Text(MoveTemp(Text))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
			.ColorAndOpacity(KiteHUDPalette::InkDim)
			.Justification(ETextJustify::Center)
			.AutoWrapText(true);
	};

	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 6.0f, 30.0f, 2.0f)
		[
			KiteSurfMenuStyle::MakeButton(TipsButton, EKiteButtonKind::Primary, LOCTEXT("Tips", "TIPS"), EKiteMenuIcon::School, 18, Layout.MinTarget, [this]() { OnTipsClicked(); })
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 0.0f, 30.0f, 8.0f)
		[
			Caption(LOCTEXT("TipsCaption", "Mags's lessons: the kite school"))
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 6.0f, 30.0f, 2.0f)
		[
			KiteSurfMenuStyle::MakeButton(GearButton, EKiteButtonKind::Secondary, LOCTEXT("Gear", "GEAR"), EKiteMenuIcon::Kite, 18, Layout.MinTarget, [this]() { OnGearClicked(); })
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 0.0f, 30.0f, 16.0f)
		[
			Caption(TAttribute<FText>::CreateLambda([this]()
			{
				const UWorld* World = GetWorld();
				const UKiteSurfGameInstance* GI = World ? Cast<UKiteSurfGameInstance>(World->GetGameInstance()) : nullptr;
				return GI ? FText::FromString(GI->GetLoadoutSummary()) : LOCTEXT("GearCaption", "Wind, kite, board and rider");
			}))
		];

	// The sponsor's tier cards (docs/story.md section 5): reached ones, the next with the followers to
	// go, the rest dimmed. Read-only: tiers give looks, and the looks arrive with their art.
	const UGameInstance* GameInstance = GetGameInstance();
	const UCareerSubsystem* Career = GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
	const int32 Followers = Career ? Career->GetFollowers() : 0;
	Column->AddSlot()
		.AutoHeight()
		.Padding(30.0f, 4.0f, 30.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("SPONSOR  ·  %s followers"), *CareerHUD::FormatCount(Followers))))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
			.ColorAndOpacity(KiteHUDPalette::Gold)
		];
	for (const FCareerTierCard& Card : CareerGear::TierCards(Followers, CareerCatalog::Get()))
	{
		const FLinearColor Ink = Card.bReached || Card.bNext ? KiteHUDPalette::Ink : KiteHUDPalette::InkDim;
		const FString Right = Card.bNext ? FString::Printf(TEXT("%s to go"), *CareerHUD::FormatCount(Card.ToGo))
			: (Card.bReached ? FString(TEXT("reached")) : CareerHUD::FormatCount(Card.Followers));
		Column->AddSlot()
			.AutoHeight()
			.Padding(30.0f, 2.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(Card.bNext ? FLinearColor(KiteHUDPalette::Gold.R, KiteHUDPalette::Gold.G, KiteHUDPalette::Gold.B, 0.16f)
					: FLinearColor(1.0f, 1.0f, 1.0f, Card.bReached ? 0.08f : 0.03f))
				.Padding(FMargin(10.0f, 5.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.FillWidth(1.0f)
						[
							SNew(STextBlock)
							.Text(Card.Title)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", Layout.bTouch ? 14 : 12))
							.ColorAndOpacity(Ink)
						]
						+ SHorizontalBox::Slot()
						.AutoWidth()
						[
							SNew(STextBlock)
							.Text(FText::FromString(Right))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", Layout.bTouch ? 13 : 11))
							.ColorAndOpacity(Card.bNext ? KiteHUDPalette::Gold : KiteHUDPalette::InkDim)
						]
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Card.Gifts))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", Layout.bTouch ? 12 : 10))
						.ColorAndOpacity(KiteHUDPalette::InkDim)
						.AutoWrapText(true)
					]
				]
			];
	}

	const TSharedRef<SScrollBox> Scroll = KiteSurfMenuLayout::MakeScrollBox();
	Scroll->AddSlot()[Column];
	KiteSurfMenuLayout::ButtonsTapNotDrag(Column);
	Navigator.AddScrollBox(Scroll);

	const TSharedRef<SWidget> Panel = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 10.0f, 20.0f, 8.0f)
		[
			KiteSurfMenuLayout::MakeHeader(Layout, LOCTEXT("Title", "KITE SHACK"), BackButton, [this]() { Close(); })
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			Scroll
		];

	const TSharedRef<SWidget> Root = KiteSurfMenuLayout::WrapScreen(
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(Layout.bTouch ? 480.0f : 440.0f)
			.MaxDesiredHeight_Lambda([]() { return FOptionalSize(static_cast<float>(KiteSurfMenuLayout::GetCurrent().ContentSize.Y)); })
			[
				KiteSurfMenuStyle::BuildPanel(Panel)
			]
		]);
	return KiteSurfMenuStyle::BuildBackdrop(&BackgroundBrush, BackgroundTexture != nullptr, KiteSurfMenuStyle::MenuLoopBrush(GetGameInstance()), Root);
}

#undef LOCTEXT_NAMESPACE
