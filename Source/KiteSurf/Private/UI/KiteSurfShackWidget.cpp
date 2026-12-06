#include "UI/KiteSurfShackWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "Career/CareerCards.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerGear.h"
#include "Career/CareerHUD.h"
#include "Career/CareerSubsystem.h"
#include "Widgets/Layout/SBorder.h"
#include "UI/KiteSurfCareerArt.h"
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
#include "Widgets/Layout/SWidgetSwitcher.h"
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

const UCareerSubsystem* UKiteSurfShackWidget::GetCareer() const
{
	if (CareerOverride)
	{
		return CareerOverride;
	}
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
}

FText UKiteSurfShackWidget::GetAlbumText() const
{
	const UCareerSubsystem* Career = GetCareer();
	return CareerCards::AlbumText(Career ? Career->GetSave() : FCareerSave(), CareerCatalog::Get());
}

void UKiteSurfShackWidget::OpenAlbum()
{
	bAlbumOpen = true;
	if (Pages.IsValid())
	{
		Pages->SetActiveWidgetIndex(1);
	}
	BuildNavigation();
	Navigator.Select(Navigator.DefaultIndex);
}

void UKiteSurfShackWidget::CloseAlbum()
{
	bAlbumOpen = false;
	if (Pages.IsValid())
	{
		Pages->SetActiveWidgetIndex(0);
	}
	BuildNavigation();
	Navigator.Select(MenuItemNames.IndexOfByKey(TEXT("POSTCARDS")));
}

void UKiteSurfShackWidget::Close()
{
	if (bAlbumOpen)
	{
		CloseAlbum();
		return;
	}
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
	if (!bAlbumOpen)
	{
		Add(TipsButton, TEXT("TIPS"), [this]() { OnTipsClicked(); });
		Add(GearButton, TEXT("GEAR"), [this]() { OnGearClicked(); });
		Add(AlbumButton, TEXT("POSTCARDS"), [this]() { OpenAlbum(); });
	}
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
	// On the album, up and down scroll the postcards: BACK is its only item.
	if (bAlbumOpen && AlbumScroll.IsValid())
	{
		const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up;
		const bool bDown = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down;
		if (bUp || bDown)
		{
			AlbumScroll->SetScrollOffset(FMath::Clamp(AlbumScroll->GetScrollOffset() + (bDown ? 90.0f : -90.0f), 0.0f, AlbumScroll->GetScrollOffsetOfEnd()));
			return FReply::Handled();
		}
	}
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

TSharedRef<SWidget> UKiteSurfShackWidget::BuildAlbum()
{
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	const UCareerSubsystem* Career = GetCareer();
	const FCareerSave Save = Career ? Career->GetSave() : FCareerSave();
	const TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 4.0f, 30.0f, 6.0f)
		[
			KiteSurfCareerArt::BuildStormPass(Save, Layout.bTouch)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 4.0f, 30.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this]() { return GetAlbumText(); })
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
			.ColorAndOpacity(KiteHUDPalette::Gold)
		];
	AlbumTextures.Reset();
	for (const FCareerAlbumEntry& Entry : CareerCards::BuildAlbum(Save, CareerCatalog::Get()))
	{
		UTexture2D* Picture = Entry.bInAlbum ? KiteSurfCareerArt::LoadPostcardPicture(*Entry.Postcard) : nullptr;
		if (Picture)
		{
			AlbumTextures.Add(Picture);
		}
		Column->AddSlot()
			.AutoHeight()
			.Padding(30.0f, 3.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(FLinearColor(1.0f, 1.0f, 1.0f, Entry.bInAlbum ? 0.08f : 0.03f))
				.Padding(FMargin(8.0f))
				[
					KiteSurfCareerArt::BuildPostcard(*Entry.Postcard, Picture, 150.0f, true, Entry.bInAlbum, Entry.bStamp, Layout.bTouch)
				]
			];
	}
	AlbumScroll = KiteSurfMenuLayout::MakeScrollBox();
	AlbumScroll->AddSlot()[Column];
	return AlbumScroll.ToSharedRef();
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
		.Padding(30.0f, 0.0f, 30.0f, 8.0f)
		[
			Caption(TAttribute<FText>::CreateLambda([this]()
			{
				const UWorld* World = GetWorld();
				const UKiteSurfGameInstance* GI = World ? Cast<UKiteSurfGameInstance>(World->GetGameInstance()) : nullptr;
				return GI ? FText::FromString(GI->GetLoadoutSummary()) : LOCTEXT("GearCaption", "Wind, kite, board and rider");
			}))
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 6.0f, 30.0f, 2.0f)
		[
			KiteSurfMenuStyle::MakeButton(AlbumButton, EKiteButtonKind::Secondary, LOCTEXT("Postcards", "POSTCARDS"), EKiteMenuIcon::None, 18, Layout.MinTarget, [this]() { OpenAlbum(); })
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(30.0f, 0.0f, 30.0f, 16.0f)
		[
			Caption(TAttribute<FText>::CreateLambda([this]()
			{
				const UCareerSubsystem* TheCareer = GetCareer();
				const FCareerSave TheSave = TheCareer ? TheCareer->GetSave() : FCareerSave();
				return FText::FromString(FString::Printf(TEXT("%s  ·  %s"), *CareerCards::PassText(TheSave, CareerCatalog::Get()).ToString(), *GetAlbumText().ToString()));
			}))
		];

	// The sponsor's tier cards (docs/story.md section 5): reached ones, the next with the followers to
	// go, the rest dimmed. Read-only: tiers give looks, and the looks arrive with their art.
	const UCareerSubsystem* Career = GetCareer();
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
			SAssignNew(Pages, SWidgetSwitcher)
			.WidgetIndex(bAlbumOpen ? 1 : 0)
			+ SWidgetSwitcher::Slot()
			[
				Scroll
			]
			+ SWidgetSwitcher::Slot()
			[
				BuildAlbum()
			]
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
