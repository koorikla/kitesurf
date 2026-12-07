#include "UI/KiteSurfCareerMapWidget.h"
#include "Career/CareerCards.h"
#include "UI/KiteSurfCareerArt.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerHUD.h"
#include "Career/CareerRules.h"
#include "Career/CareerSubsystem.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfMenuStyle.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Reply.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KiteSurfCareerMapWidget"

namespace KiteSurfCareerMapPrivate
{
	/** The outline of the node or session in focus: the HUD's cyan while its row is selected, pale otherwise. */
	const FLinearColor FocusColor(0.8f, 0.85f, 0.9f, 0.55f);

	int32 MaxGoalsPerSession()
	{
		int32 Max = 0;
		for (const FCareerStopDef& Stop : CareerCatalog::Get().Stops)
		{
			for (const FCareerSessionDef& Session : Stop.Sessions)
			{
				Max = FMath::Max(Max, Session.Goals.Num());
			}
		}
		return Max;
	}

	/** A small round dot, tinted by Color. */
	TSharedRef<SWidget> MakeDot(float Size, TAttribute<FSlateColor> Color)
	{
		return SNew(SBox)
			.WidthOverride(Size)
			.HeightOverride(Size)
			[
				SNew(SBorder)
				.BorderImage(KiteSurfMenuStyle::GetPillBrush())
				.BorderBackgroundColor(MoveTemp(Color))
			];
	}
}

UKiteSurfCareerMapWidget::UKiteSurfCareerMapWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UKiteSurfCareerMapWidget::SetCareerSubsystem(UCareerSubsystem* InCareer)
{
	CareerOverride = InCareer;
	FocusedStopId = NAME_None;
	FocusedSessionId = NAME_None;
	Refresh();
}

UCareerSubsystem* UKiteSurfCareerMapWidget::GetCareer() const
{
	if (CareerOverride)
	{
		return CareerOverride.Get();
	}
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
}

const FCareerSave& UKiteSurfCareerMapWidget::GetSave() const
{
	// A world with no career (a bare test world) shows a new save's map.
	static const FCareerSave Empty;
	const UCareerSubsystem* Career = GetCareer();
	return Career ? Career->GetSave() : Empty;
}

void UKiteSurfCareerMapWidget::Refresh()
{
	// The postcard that arrived, once per opening of the map.
	if (!bPostcardTaken)
	{
		bPostcardTaken = true;
		const UCareerSubsystem* PostcardCareer = GetCareer();
		const FCareerPostcard* Postcard = PostcardCareer ? PostcardCareer->GetArrivalPostcard() : nullptr;
		ArrivalPostcardId = Postcard ? Postcard->Id : NAME_None;
	}
	bRefreshed = true;
	const FCareerData& Data = CareerCatalog::Get();
	Nodes = CareerMap::BuildNodes(GetSave(), Data);
	if (!Data.FindStop(FocusedStopId))
	{
		FName Stop = GetContinueStopId();
		if (Stop.IsNone() && Nodes.Num() > 0)
		{
			Stop = Nodes[0].StopId;
		}
		FocusStop(Stop);
	}
}

const FCareerMapNode* UKiteSurfCareerMapWidget::FindNode(FName StopId) const
{
	return Nodes.FindByPredicate([StopId](const FCareerMapNode& Node) { return Node.StopId == StopId; });
}

const FCareerStopDef* UKiteSurfCareerMapWidget::GetFocusedStop() const
{
	return CareerCatalog::Get().FindStop(FocusedStopId);
}

const FCareerSessionDef* UKiteSurfCareerMapWidget::GetFocusedStopSession(int32 Index) const
{
	const FCareerStopDef* Stop = GetFocusedStop();
	return Stop && Stop->Sessions.IsValidIndex(Index) ? &Stop->Sessions[Index] : nullptr;
}

void UKiteSurfCareerMapWidget::FocusStop(FName StopId)
{
	const FCareerData& Data = CareerCatalog::Get();
	if (!Data.FindStop(StopId))
	{
		return;
	}
	FocusedStopId = StopId;
	FocusedSessionId = CareerMap::ContinueSession(GetSave(), StopId, Data);
}

void UKiteSurfCareerMapWidget::FocusSession(FName SessionId)
{
	const FCareerStopDef* Stop = GetFocusedStop();
	if (Stop && Stop->Sessions.ContainsByPredicate([SessionId](const FCareerSessionDef& S) { return S.Id == SessionId; }))
	{
		FocusedSessionId = SessionId;
	}
}

bool UKiteSurfCareerMapWidget::CanStartFocused() const
{
	return CareerMap::CanStartSession(GetSave(), FocusedStopId, FocusedSessionId, CareerCatalog::Get());
}

bool UKiteSurfCareerMapWidget::StartFocusedSession()
{
	return StartSession(FocusedStopId, FocusedSessionId);
}

bool UKiteSurfCareerMapWidget::CanStartFocusedChallenge() const
{
	const UCareerSubsystem* Career = GetCareer();
	return Career && Career->CanStartChallenge(FocusedStopId);
}

bool UKiteSurfCareerMapWidget::StartFocusedChallenge()
{
	UCareerSubsystem* Career = GetCareer();
	if (!Career || !CanStartFocusedChallenge() || !Career->StartChallenge(FocusedStopId))
	{
		KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Back);
		return false;
	}
	const FCareerStopDef* Stop = GetFocusedStop();
	OnSessionStartedDelegate.Broadcast(FocusedStopId, Stop ? CareerCatalog::ChallengeSessionId(*Stop) : NAME_None);
	RemoveFromParent();
	return true;
}

FText UKiteSurfCareerMapWidget::GetChallengeLabel() const
{
	const FCareerStopDef* Stop = GetFocusedStop();
	return Stop && CanStartFocusedChallenge() ? FText::FromString(FString::Printf(TEXT("RACE  ·  %s"), *Stop->Challenge.Title.ToString())) : FText::GetEmpty();
}

FName UKiteSurfCareerMapWidget::GetContinueStopId() const
{
	return CareerRules::ContinueStop(GetSave(), CareerCatalog::Get());
}

FName UKiteSurfCareerMapWidget::GetContinueSessionId() const
{
	return CareerMap::ContinueSession(GetSave(), GetContinueStopId(), CareerCatalog::Get());
}

bool UKiteSurfCareerMapWidget::Continue()
{
	return StartSession(GetContinueStopId(), GetContinueSessionId());
}

bool UKiteSurfCareerMapWidget::StartSession(FName StopId, FName SessionId)
{
	UCareerSubsystem* Career = GetCareer();
	// The map's own check first: a locked or coming-soon stop never reaches the subsystem.
	if (!Career || !CareerMap::CanStartSession(GetSave(), StopId, SessionId, CareerCatalog::Get()) || !Career->StartSession(StopId, SessionId))
	{
		KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Back);
		return false;
	}
	OnSessionStartedDelegate.Broadcast(StopId, SessionId);
	RemoveFromParent();
	return true;
}

void UKiteSurfCareerMapWidget::DismissPostcard()
{
	if (ArrivalPostcardId.IsNone())
	{
		return;
	}
	if (UCareerSubsystem* Career = GetCareer())
	{
		Career->MarkPostcardSeen(ArrivalPostcardId);
	}
	ArrivalPostcardId = NAME_None;
}

void UKiteSurfCareerMapWidget::Close()
{
	OnClosedDelegate.Broadcast();
	RemoveFromParent();
}

// ---------------------------------------------------------------------------------------------
// What the screen shows
// ---------------------------------------------------------------------------------------------

FText UKiteSurfCareerMapWidget::GetHeaderStatsText() const
{
	const FCareerData& Data = CareerCatalog::Get();
	const UCareerSubsystem* Career = GetCareer();
	const int32 Followers = Career ? Career->GetFollowers() : 0;
	const FCareerTier* Tier = CareerRules::TierFor(Followers, Data);
	return FText::FromString(FString::Printf(TEXT("STAMPS %d / %d  ·  %s followers%s%s"), CareerRules::Stamps(GetSave(), Data), CareerMap::StampsOnRoad(Data),
		*CareerHUD::FormatCount(Followers), Tier ? TEXT("  ·  ") : TEXT(""), Tier ? *Tier->Title.ToString() : TEXT("")));
}

FText UKiteSurfCareerMapWidget::GetStopTitleText() const
{
	const FCareerStopDef* Stop = GetFocusedStop();
	return Stop ? Stop->Title : FText::GetEmpty();
}

FText UKiteSurfCareerMapWidget::GetStopCrewText() const
{
	const FCareerStopDef* Stop = GetFocusedStop();
	return Stop ? FText::FromString(FString::Printf(TEXT("%s  ·  %s"), *Stop->Crew.ToString(), *Stop->Lead.ToString())) : FText::GetEmpty();
}

FText UKiteSurfCareerMapWidget::GetStopLoadoutText() const
{
	const FCareerStopDef* Stop = GetFocusedStop();
	return Stop ? CareerMap::LoadoutText(Stop->Loadout) : FText::GetEmpty();
}

FText UKiteSurfCareerMapWidget::GetStopStatusText() const
{
	return CareerMap::StopStatus(GetSave(), FocusedStopId, CareerCatalog::Get());
}

FText UKiteSurfCareerMapWidget::GetChallengeText() const
{
	return CareerMap::ChallengeStatus(GetSave(), FocusedStopId, CareerCatalog::Get());
}

FText UKiteSurfCareerMapWidget::GetSessionTitleText(int32 Index) const
{
	const FCareerSessionDef* Session = GetFocusedStopSession(Index);
	return Session ? FText::FromString(FString::Printf(TEXT("%d  %s"), Index + 1, *Session->Title.ToString())) : FText::GetEmpty();
}

FText UKiteSurfCareerMapWidget::GetSessionStatusText(int32 Index) const
{
	const FCareerSessionDef* Session = GetFocusedStopSession(Index);
	if (!Session)
	{
		return FText::GetEmpty();
	}
	FString Line = FString::Printf(TEXT("%d / %d goals"), CareerMap::SessionGoalsBanked(GetSave(), *Session, CareerCatalog::Get()), Session->Goals.Num());
	const FCareerStopRecord* Stop = GetSave().FindStop(FocusedStopId);
	const FCareerSessionRecord* Record = Stop ? Stop->FindSession(Session->Id) : nullptr;
	if (Record && Record->BestScore > 0.0f)
	{
		Line += FString::Printf(TEXT("  ·  best %.1f"), Record->BestScore);
	}
	return FText::FromString(Line);
}

FText UKiteSurfCareerMapWidget::GetStartLabel() const
{
	if (!CanStartFocused())
	{
		return FText::GetEmpty();
	}
	const FCareerSessionDef* Session = CareerCatalog::Get().FindSession(FocusedSessionId);
	const bool bContinue = CareerMap::HasStarted(GetSave()) && FocusedStopId == GetContinueStopId() && FocusedSessionId == GetContinueSessionId();
	return FText::FromString(FString::Printf(TEXT("%s  ·  %s"), bContinue ? TEXT("CONTINUE") : TEXT("START"), Session ? *Session->Title.ToString() : TEXT("")));
}

int32 UKiteSurfCareerMapWidget::MaxSessionsPerStop()
{
	int32 Max = 0;
	for (const FCareerStopDef& Stop : CareerCatalog::Get().Stops)
	{
		Max = FMath::Max(Max, Stop.Sessions.Num());
	}
	return Max;
}

// ---------------------------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------------------------

void UKiteSurfCareerMapWidget::SelectItem(int32 Index)
{
	if (Index != INDEX_NONE)
	{
		Navigator.Select(Index);
	}
}

void UKiteSurfCareerMapWidget::FocusFirst()
{
	if (!bRefreshed)
	{
		Refresh();
	}
	BuildNavigation();
	SelectItem(Navigator.DefaultIndex);
	if (const TSharedPtr<SWidget> Widget = GetCachedWidget())
	{
		FSlateApplication::Get().SetKeyboardFocus(Widget);
	}
}

FKiteMenuNavigator& UKiteSurfCareerMapWidget::GetNavigator()
{
	if (Navigator.Num() == 0)
	{
		if (!bRefreshed)
		{
			Refresh();
		}
		BuildNavigation();
		SelectItem(Navigator.DefaultIndex);
	}
	return Navigator;
}

void UKiteSurfCareerMapWidget::BuildNavigation()
{
	Navigator.Reset();
	bRoadSelected = bSessionsSelected = false;
	Navigator.OnAction = [this](FKiteMenuNavigator::EAction Action)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, Action == FKiteMenuNavigator::EAction::Activated ? EKiteMenuSound::Select : EKiteMenuSound::Move);
	};

	// The road: left and right walk along the stops, locked ones too, so their panel can be read.
	FKiteMenuNavigator::FItem Road;
	Road.Adjust = [this](int32 Direction)
	{
		if (Nodes.Num() == 0)
		{
			return;
		}
		const int32 Here = Nodes.IndexOfByPredicate([this](const FCareerMapNode& Node) { return Node.StopId == FocusedStopId; });
		FocusStop(Nodes[FMath::Clamp((Here == INDEX_NONE ? 0 : Here) + Direction, 0, Nodes.Num() - 1)].StopId);
	};
	Road.Activate = [this]() { StartFocusedSession(); };
	Road.Highlight = [this](bool bSelected) { bRoadSelected = bSelected; };
	Road.Widget = RoadWidget;
	RoadItem = Navigator.AddItem(MoveTemp(Road));

	FKiteMenuNavigator::FItem Sessions;
	Sessions.Adjust = [this](int32 Direction)
	{
		const FCareerStopDef* Stop = GetFocusedStop();
		if (!Stop || Stop->Sessions.Num() == 0)
		{
			return;
		}
		const int32 Here = Stop->Sessions.IndexOfByPredicate([this](const FCareerSessionDef& S) { return S.Id == FocusedSessionId; });
		FocusSession(Stop->Sessions[FMath::Clamp((Here == INDEX_NONE ? 0 : Here) + Direction, 0, Stop->Sessions.Num() - 1)].Id);
	};
	Sessions.Activate = [this]() { StartFocusedSession(); };
	Sessions.Highlight = [this](bool bSelected) { bSessionsSelected = bSelected; };
	Sessions.Widget = SessionsWidget;
	SessionsItem = Navigator.AddItem(MoveTemp(Sessions));

	ChallengeItem = Navigator.AddButton(ChallengeButton, [this]() { StartFocusedChallenge(); });
	StartItem = Navigator.AddButton(StartButton, [this]() { StartFocusedSession(); });
	BackItem = Navigator.AddButton(BackButton, [this]() { Close(); });
	// One press continues the season; on a stop that cannot start, the road is where the keys begin.
	Navigator.DefaultIndex = CanStartFocused() ? StartItem : RoadItem;
}

void UKiteSurfCareerMapWidget::NativeConstruct()
{
	Super::NativeConstruct();
	FocusFirst();
}

FReply UKiteSurfCareerMapWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	// A postcard is up: any key puts it away, and does nothing else.
	if (!ArrivalPostcardId.IsNone())
	{
		KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Select);
		DismissPostcard();
		return FReply::Handled();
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

// ---------------------------------------------------------------------------------------------
// Slate
// ---------------------------------------------------------------------------------------------

TSharedRef<SWidget> UKiteSurfCareerMapWidget::BuildHeader()
{
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 16.0f, 0.0f)
		[
			SNew(SBox)
			.MinDesiredWidth(FMath::Max(Layout.MinTarget * 2.0f, 110.0f))
			[
				KiteSurfMenuStyle::MakeButton(BackButton, EKiteButtonKind::Quiet, LOCTEXT("Back", "BACK"), EKiteMenuIcon::Back, 16, Layout.MinTarget, [this]() { Close(); })
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				KiteSurfMenuStyle::MakeTitle(LOCTEXT("Title", "STORM SEASON"), 24)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return GetHeaderStatsText(); })
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				.ColorAndOpacity(KiteHUDPalette::InkDim)
				.AutoWrapText(true)
			]
			// The Storm Pass (CR5): a slot per stamp.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 3.0f, 0.0f, 0.0f)
			[
				KiteSurfCareerArt::BuildStormPass(GetSave(), Layout.bTouch)
			]
		];
}

TSharedRef<SWidget> UKiteSurfCareerMapWidget::BuildArrivalPostcard()
{
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	const FCareerPostcard* Postcard = CareerCards::FindPostcard(ArrivalPostcardId);
	if (!Postcard)
	{
		return SNullWidget::NullWidget;
	}
	ArrivalPostcardTexture = KiteSurfCareerArt::LoadPostcardPicture(*Postcard);
	// As large as the screen takes with its two lines under it: the picture is 16:9.
	const float Width = FMath::Clamp(FMath::Min(static_cast<float>(Layout.ContentSize.X) * 0.62f, (static_cast<float>(Layout.ContentSize.Y) - 150.0f) * 16.0f / 9.0f), 220.0f, 640.0f);
	return SNew(SBorder)
		.Visibility_Lambda([this]() { return ArrivalPostcardId.IsNone() ? EVisibility::Collapsed : EVisibility::Visible; })
		.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
		.BorderBackgroundColor(FLinearColor(0.0f, 0.02f, 0.05f, 0.72f))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent&)
		{
			DismissPostcard();
			return FReply::Handled();
		})
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.06f, 0.11f, 0.96f))
			.Padding(FMargin(12.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					KiteSurfCareerArt::BuildPostcard(*Postcard, ArrivalPostcardTexture, Width, false, true, false, Layout.bTouch)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 8.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(Layout.bTouch ? LOCTEXT("PostcardTap", "Tap to keep it") : LOCTEXT("PostcardKey", "Any key to keep it"))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.ColorAndOpacity(KiteHUDPalette::InkDim)
				]
			]
		];
}

TSharedRef<SWidget> UKiteSurfCareerMapWidget::BuildNode(int32 NodeIndex)
{
	using namespace KiteSurfCareerMapPrivate;
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	const FName StopId = Nodes[NodeIndex].StopId;
	const bool bOpen = Nodes[NodeIndex].State == ECareerStopState::Open;
	TSharedPtr<SButton>& Button = NodeButtons[NodeIndex];

	const TSharedRef<SWidget> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("%d  %s"), Nodes[NodeIndex].Number, *Nodes[NodeIndex].Title.ToString())))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			.Justification(ETextJustify::Center)
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(0.0f, 2.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			// The stamp: an empty ring's place until it is earned, then gold. The van's stop has the HUD's cyan.
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				MakeDot(9.0f, TAttribute<FSlateColor>::CreateLambda([this, StopId]()
				{
					const FCareerMapNode* Node = FindNode(StopId);
					if (Node && Node->bStamp)
					{
						return FSlateColor(KiteHUDPalette::Gold);
					}
					return FSlateColor(Node && Node->bCurrent ? KiteHUDPalette::Accent : KiteHUDPalette::Track);
				}))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text_Lambda([this, StopId]()
				{
					const FCareerMapNode* Node = FindNode(StopId);
					return Node ? CareerMap::NodeStatus(*Node) : FText::GetEmpty();
				})
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
				.ColorAndOpacity(KiteHUDPalette::InkDim)
			]
		];

	const TSharedRef<SWidget> Node = SNew(SBorder)
		.BorderImage(KiteSurfMenuStyle::GetCardBrush())
		.Padding(3.0f)
		.BorderBackgroundColor_Lambda([this, StopId]()
		{
			if (FocusedStopId != StopId)
			{
				return FSlateColor(FLinearColor::Transparent);
			}
			return FSlateColor(bRoadSelected ? KiteHUDPalette::Accent : FocusColor);
		})
		[
			SNew(SBox)
			.MinDesiredHeight(FMath::Max(Layout.MinTarget, 58.0f))
			[
				SAssignNew(Button, SButton)
				.IsFocusable(false)
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Center)
				.OnClicked_Lambda([this, StopId]()
				{
					FocusStop(StopId);
					SelectItem(RoadItem);
					KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Move);
					return FReply::Handled();
				})
				[
					SNew(SBox)
					.Padding(FMargin(4.0f, 4.0f))
					[
						Content
					]
				]
			]
		];
	// A stop that can be played is glass; one that cannot is the quietest kind of button.
	KiteSurfMenuStyle::StyleButton(Button, bOpen ? EKiteButtonKind::Secondary : EKiteButtonKind::Quiet);
	return Node;
}

TSharedRef<SWidget> UKiteSurfCareerMapWidget::BuildRoad()
{
	NodeButtons.Reset();
	NodeButtons.SetNum(Nodes.Num());
	// The road: a short, thin segment in each gap between the stops. Not one line behind the row:
	// the stops are glass, so a line behind them struck through their names (seen on an iPhone-size
	// window, 2026-12-07).
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		if (Index > 0)
		{
			Row->AddSlot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(6.0f)
					.HeightOverride(3.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(KiteHUDPalette::Track)
					]
				];
		}
		Row->AddSlot()
			.FillWidth(1.0f)
			[
				BuildNode(Index)
			];
	}
	return Row;
}

TSharedRef<SWidget> UKiteSurfCareerMapWidget::BuildSession(int32 Index)
{
	using namespace KiteSurfCareerMapPrivate;
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	TSharedPtr<SButton>& Button = SessionButtons[Index];

	// One pip per goal, gold once banked.
	const TSharedRef<SHorizontalBox> Pips = SNew(SHorizontalBox);
	for (int32 Goal = 0; Goal < MaxGoalsPerSession(); ++Goal)
	{
		Pips->AddSlot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SBox)
				.Visibility_Lambda([this, Index, Goal]()
				{
					const FCareerSessionDef* Session = GetFocusedStopSession(Index);
					return Session && Session->Goals.IsValidIndex(Goal) ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					MakeDot(9.0f, TAttribute<FSlateColor>::CreateLambda([this, Index, Goal]()
					{
						const FCareerSessionDef* Session = GetFocusedStopSession(Index);
						const bool bBanked = Session && Session->Goals.IsValidIndex(Goal) && CareerRules::IsGoalBanked(GetSave(), Session->Goals[Goal].Id, CareerCatalog::Get());
						return FSlateColor(bBanked ? KiteHUDPalette::Gold : KiteHUDPalette::Track);
					}))
				]
			];
	}

	const TSharedRef<SWidget> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(STextBlock)
			.Text_Lambda([this, Index]() { return GetSessionTitleText(Index); })
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 3.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				Pips
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text_Lambda([this, Index]() { return GetSessionStatusText(Index); })
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
				.ColorAndOpacity(KiteHUDPalette::InkDim)
				.AutoWrapText(true)
			]
		];

	const TSharedRef<SWidget> Session = SNew(SBorder)
		.BorderImage(KiteSurfMenuStyle::GetCardBrush())
		.Padding(3.0f)
		.Visibility_Lambda([this, Index]() { return GetFocusedStopSession(Index) ? EVisibility::Visible : EVisibility::Collapsed; })
		.BorderBackgroundColor_Lambda([this, Index]()
		{
			const FCareerSessionDef* Def = GetFocusedStopSession(Index);
			if (!Def || Def->Id != FocusedSessionId)
			{
				return FSlateColor(FLinearColor::Transparent);
			}
			return FSlateColor(bSessionsSelected ? KiteHUDPalette::Accent : FocusColor);
		})
		[
			SNew(SBox)
			.MinDesiredHeight(FMath::Max(Layout.MinTarget, 58.0f))
			[
				SAssignNew(Button, SButton)
				.IsFocusable(false)
				.HAlign(HAlign_Fill)
				.VAlign(VAlign_Center)
				.OnClicked_Lambda([this, Index]()
				{
					if (const FCareerSessionDef* Def = GetFocusedStopSession(Index))
					{
						FocusSession(Def->Id);
						SelectItem(SessionsItem);
						KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Move);
					}
					return FReply::Handled();
				})
				[
					SNew(SBox)
					.Padding(FMargin(8.0f, 4.0f))
					[
						Content
					]
				]
			]
		];
	KiteSurfMenuStyle::StyleButton(Button, EKiteButtonKind::Secondary);
	return Session;
}

TSharedRef<SWidget> UKiteSurfCareerMapWidget::BuildStopPanel()
{
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	SessionButtons.Reset();
	SessionButtons.SetNum(MaxSessionsPerStop());
	const TSharedRef<SHorizontalBox> Sessions = SNew(SHorizontalBox);
	for (int32 Index = 0; Index < SessionButtons.Num(); ++Index)
	{
		Sessions->AddSlot()
			.FillWidth(1.0f)
			.Padding(0.0f, 0.0f, Index + 1 < SessionButtons.Num() ? 6.0f : 0.0f, 0.0f)
			[
				BuildSession(Index)
			];
	}
	SessionsWidget = Sessions;

	return SNew(SBorder)
		.BorderImage(KiteSurfMenuStyle::GetCardBrush())
		.BorderBackgroundColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.06f))
		.Padding(FMargin(14.0f, 10.0f))
		[
			SNew(SVerticalBox)
			// The stop, its crew, and what it is ridden with.
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 14.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetStopTitleText(); })
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
					.ColorAndOpacity(KiteHUDPalette::Ink)
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetStopCrewText(); })
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
					.ColorAndOpacity(KiteHUDPalette::InkDim)
					.AutoWrapText(true)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(14.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetStopLoadoutText(); })
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.ColorAndOpacity(KiteHUDPalette::InkDim)
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 8.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return GetStopStatusText(); })
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
				.ColorAndOpacity(KiteHUDPalette::InkDim)
				.AutoWrapText(true)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Sessions
			]
			// The stamp's challenge, and the one button that starts something.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 8.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 14.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this]() { return GetChallengeText(); })
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(KiteHUDPalette::InkDim)
					.AutoWrapText(true)
				]
				// The stamp's race, once it is open (CR9).
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 10.0f, 0.0f)
				[
					SNew(SBox)
					.MinDesiredWidth(200.0f)
					.Visibility_Lambda([this]() { return CanStartFocusedChallenge() ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						KiteSurfMenuStyle::MakeButton(ChallengeButton, EKiteButtonKind::Secondary, TAttribute<FText>::CreateLambda([this]() { return GetChallengeLabel(); }),
							EKiteMenuIcon::Play, 15, Layout.MinTarget, [this]() { StartFocusedChallenge(); })
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.MinDesiredWidth(240.0f)
					.Visibility_Lambda([this]() { return CanStartFocused() ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						KiteSurfMenuStyle::MakeButton(StartButton, EKiteButtonKind::Primary, TAttribute<FText>::CreateLambda([this]() { return GetStartLabel(); }),
							EKiteMenuIcon::Play, 15, Layout.MinTarget, [this]() { StartFocusedSession(); })
					]
				]
			]
		];
}

TSharedRef<SWidget> UKiteSurfCareerMapWidget::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}
	if (!bRefreshed)
	{
		Refresh();
	}
	BackgroundTexture = KiteSurfMenuStyle::LoadBackgroundTexture();
	KiteSurfMenuStyle::SetupBackgroundBrush(BackgroundBrush, BackgroundTexture);

	// One panel as wide as the screen allows: the header, the road, the stop in focus. It scrolls
	// if a screen is shorter than it, which no targeted one is.
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	RoadWidget = BuildRoad();
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(16.0f, 4.0f, 16.0f, 10.0f)
		[
			RoadWidget.ToSharedRef()
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(16.0f, 0.0f, 16.0f, 14.0f)
		[
			BuildStopPanel()
		];
	Scroll = KiteSurfMenuLayout::MakeScrollBox();
	Scroll->AddSlot()[Box];
	KiteSurfMenuLayout::ButtonsTapNotDrag(Box);
	Navigator.AddScrollBox(Scroll);

	const TSharedRef<SWidget> Panel = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 10.0f, 20.0f, 8.0f)
		[
			BuildHeader()
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			Scroll.ToSharedRef()
		];

	const TSharedRef<SWidget> Root = KiteSurfMenuLayout::WrapScreen(
		SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.WidthOverride(FMath::Min(static_cast<float>(Layout.ContentSize.X), 1180.0f))
			.MaxDesiredHeight_Lambda([]() { return FOptionalSize(static_cast<float>(KiteSurfMenuLayout::GetCurrent().ContentSize.Y)); })
			[
				KiteSurfMenuStyle::BuildPanel(Panel)
			]
		]);
	// The postcard of a stop that has just opened (taken by Refresh), over everything.
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			KiteSurfMenuStyle::BuildBackdrop(&BackgroundBrush, BackgroundTexture != nullptr, KiteSurfMenuStyle::MenuLoopBrush(GetGameInstance()), Root)
		]
		+ SOverlay::Slot()
		[
			BuildArrivalPostcard()
		];
}

#undef LOCTEXT_NAMESPACE
