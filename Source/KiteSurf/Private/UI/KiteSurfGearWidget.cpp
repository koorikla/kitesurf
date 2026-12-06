#include "UI/KiteSurfGearWidget.h"
#include "KiteGear.h"
#include "KiteSurfUnits.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfMenuStyle.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfHUDStyle.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UI/KiteSurfSaveGame.h"
#include "UI/KiteSurfGearPreview.h"
#include "KiteSurf.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Widgets/Images/SImage.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "WindComponent.h"
#include "KiteSurfSpot.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerGear.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "EngineUtils.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Input/Reply.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const float MinWindKnots = KiteGear::MinWindKnots;
	const float MaxWindKnots = KiteGear::MaxWindKnots;
	// The HUD's palette (KiteHUDPalette), so the menus and the HUD read as one game.
	const FLinearColor& LabelColor = KiteHUDPalette::Ink;
	const FLinearColor& HintColor = KiteHUDPalette::InkDim;
	const FLinearColor& TitleColor = KiteHUDPalette::Gold;
}

UKiteSurfGearWidget::UKiteSurfGearWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UKiteSurfGearWidget::LoadChoices()
{
	if (bChoicesLoaded)
	{
		return;
	}
	bChoicesLoaded = true;

	const UWorld* World = GetWorld();
	if (const UKiteSurfGameInstance* GI = World ? Cast<UKiteSurfGameInstance>(World->GetGameInstance()) : nullptr)
	{
		CurrentRider = GI->RiderCharacter;
		CurrentKiteModel = GI->KiteModel;
		CurrentKiteSizeM2 = GI->KiteSizeM2;
		CurrentBoardSize = GI->BoardSize;
		CurrentWindKnots = GI->PendingWindKnots;
		bIslands = GI->bSpotIslands;
		bSandbars = GI->bSpotSandbars;
		bSharks = GI->bSpotSharks;
		CurrentMapName = GI->PendingMapName;
	}
	CurrentWindKnots = FMath::Clamp(CurrentWindKnots, MinWindKnots, MaxWindKnots);

	// In a career session the stop's default loadout is on loan.
	if (LoanerStopId.IsNone() && World)
	{
		for (TActorIterator<ACareerSessionDirector> It(const_cast<UWorld*>(World)); It; ++It)
		{
			if (It->IsSessionOn())
			{
				LoanerStopId = It->GetStopId();
				break;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Career locks
// ---------------------------------------------------------------------------------------------

UCareerSubsystem* UKiteSurfGearWidget::GetCareer() const
{
	if (CareerOverride)
	{
		return CareerOverride.Get();
	}
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
}

const FCareerLoadout* UKiteSurfGearWidget::GetLoaner() const
{
	const FCareerStopDef* Stop = LoanerStopId.IsNone() ? nullptr : CareerCatalog::Get().FindStop(LoanerStopId);
	return Stop ? &Stop->Loadout : nullptr;
}

bool UKiteSurfGearWidget::IsKiteModelUsableImpl(EKiteModel Model, bool bWithLoaner) const
{
	const UCareerSubsystem* Career = GetCareer();
	const FCareerLoadout* Loaner = bWithLoaner ? GetLoaner() : nullptr;
	return !Career || CareerRules::IsKiteModelUnlocked(Career->GetSave(), Model, CareerCatalog::Get()) || (Loaner && Loaner->Kite == Model);
}

bool UKiteSurfGearWidget::IsKiteSizeUsableImpl(float SizeM2, bool bWithLoaner) const
{
	const UCareerSubsystem* Career = GetCareer();
	const FCareerLoadout* Loaner = bWithLoaner ? GetLoaner() : nullptr;
	return !Career || CareerRules::IsKiteSizeUnlocked(Career->GetSave(), SizeM2, CareerCatalog::Get()) || (Loaner && FMath::IsNearlyEqual(Loaner->KiteSizeM2, SizeM2, 0.05f));
}

bool UKiteSurfGearWidget::IsBoardUsableImpl(EBoardSize Board, bool bWithLoaner) const
{
	const UCareerSubsystem* Career = GetCareer();
	const FCareerLoadout* Loaner = bWithLoaner ? GetLoaner() : nullptr;
	return !Career || CareerRules::IsBoardUnlocked(Career->GetSave(), Board, CareerCatalog::Get()) || (Loaner && Loaner->Board == Board);
}

bool UKiteSurfGearWidget::IsKiteModelUsable(EKiteModel Model) const { return IsKiteModelUsableImpl(Model, true); }
bool UKiteSurfGearWidget::IsBoardUsable(EBoardSize Board) const { return IsBoardUsableImpl(Board, true); }

bool UKiteSurfGearWidget::IsKiteSizeUsable(float SizeM2) const
{
	return SizeM2 <= 0.0f || IsKiteSizeUsableImpl(SizeM2, true);
}

bool UKiteSurfGearWidget::IsRiderUsable(ERiderCharacter Rider) const
{
	const UCareerSubsystem* Career = GetCareer();
	return !Career || CareerRules::IsRiderUnlocked(Career->GetSave(), Rider, CareerCatalog::Get());
}

bool UKiteSurfGearWidget::IsMapUsable(const FString& MapName) const
{
	const UCareerSubsystem* Career = GetCareer();
	return !Career || CareerRules::IsFreeRideMapUnlocked(Career->GetSave(), FName(*MapName), CareerCatalog::Get());
}

FCareerWindRange UKiteSurfGearWidget::GetUsableWindRange() const
{
	FCareerWindRange Range;
	Range.MinKnots = MinWindKnots;
	Range.MaxKnots = MaxWindKnots;
	if (const UCareerSubsystem* Career = GetCareer())
	{
		Range = CareerRules::WindRange(Career->GetSave(), CareerCatalog::Get());
		if (Range.MaxKnots <= Range.MinKnots)
		{
			// No wind unlock in the data: the default wind only, never nothing.
			Range.MinKnots = Range.MaxKnots = UKiteSurfGameInstance::DefaultWindKnots;
		}
		if (const FCareerLoadout* Loaner = GetLoaner())
		{
			Range.MinKnots = FMath::Min(Range.MinKnots, Loaner->WindKnots);
			Range.MaxKnots = FMath::Max(Range.MaxKnots, Loaner->WindKnots);
		}
		Range.MinKnots = FMath::Max(Range.MinKnots, MinWindKnots);
		Range.MaxKnots = FMath::Min(Range.MaxKnots, MaxWindKnots);
	}
	return Range;
}

FString UKiteSurfGearWidget::GetLockedText(ECareerUnlockKind Kind) const
{
	const UCareerSubsystem* Career = GetCareer();
	if (!Career)
	{
		return FString();
	}
	static const FName GearMaps[] = { TEXT("L_OpenWater"), TEXT("L_FlatWater"), TEXT("L_StormWater") };
	return CareerGear::LockedLine(Career->GetSave(), CareerCatalog::Get(), Kind, GearMaps);
}

bool UKiteSurfGearWidget::IsOnLoan() const
{
	return !IsKiteModelUsableImpl(CurrentKiteModel, false) || !IsBoardUsableImpl(CurrentBoardSize, false)
		|| (CurrentKiteSizeM2 > 0.0f && !IsKiteSizeUsableImpl(CurrentKiteSizeM2, false));
}

float UKiteSurfGearWidget::StepKiteSize(int32 Direction) const
{
	const TConstArrayView<float> Sizes = UKiteComponent::GetKiteSizesM2();
	// Position in the cycle: 0 is AUTO, then the sizes.
	const int32 Count = Sizes.Num() + 1;
	int32 Position = Sizes.IndexOfByKey(CurrentKiteSizeM2) + 1;
	const int32 Step = Direction < 0 ? -1 : 1;
	for (int32 Tries = 0; Tries < Count; ++Tries)
	{
		Position = ((Position + Step) % Count + Count) % Count;
		const float Size = Position == 0 ? 0.0f : Sizes[Position - 1];
		if (IsKiteSizeUsable(Size))
		{
			return Size;
		}
	}
	return CurrentKiteSizeM2;
}

void UKiteSurfGearWidget::NativeConstruct()
{
	Super::NativeConstruct();
	LoadChoices();
	SpawnPreview();
	UpdateTexts();
	FocusFirst();
}

void UKiteSurfGearWidget::NativeDestruct()
{
	if (Preview)
	{
		Preview->Destroy();
		Preview = nullptr;
	}
	PreviewBrush.SetResourceObject(nullptr);
	Super::NativeDestruct();
}

void UKiteSurfGearWidget::SpawnPreview()
{
	UWorld* World = GetWorld();
	if (Preview || !World)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Preview = World->SpawnActor<AKiteSurfGearPreview>(AKiteSurfGearPreview::GetStageLocation(), FRotator::ZeroRotator, Params);
	UE_LOG(LogKiteSurf, Log, TEXT("Gear preview %s in %s, picture %s"), Preview ? TEXT("spawned") : TEXT("NOT spawned"), *World->GetMapName(),
		Preview && Preview->GetRenderTarget() ? TEXT("ready") : TEXT("missing"));
	if (Preview && Preview->GetRenderTarget())
	{
		PreviewBrush.SetResourceObject(Preview->GetRenderTarget());
		PreviewBrush.ImageSize = FVector2D(AKiteSurfGearPreview::ImageWidth, AKiteSurfGearPreview::ImageHeight);
		PreviewBrush.DrawAs = ESlateBrushDrawType::Image;
	}
}

void UKiteSurfGearWidget::UpdatePreview()
{
	if (Preview)
	{
		Preview->ShowGear(CurrentRider, CurrentKiteModel, GetEffectiveKiteSizeM2(), CurrentBoardSize);
	}
	auto Set = [](const TSharedPtr<STextBlock>& Block, const FString& Text)
	{
		if (Block.IsValid())
		{
			Block->SetText(FText::FromString(Text));
		}
	};
	Set(PreviewName, RiderCharacter::GetDisplayName(CurrentRider));
	Set(PreviewDescription, RiderCharacter::GetDescription(CurrentRider));
	FString KiteName = KiteGear::GetDisplayName(CurrentKiteModel);
	int32 Space = INDEX_NONE;
	if (KiteName.FindChar(TEXT(' '), Space))
	{
		KiteName.LeftInline(Space); // "LOOP (3 STRUT)" -> "LOOP"
	}
	Set(PreviewRig, FString::Printf(TEXT("%s %.0f m  /  %s"), *KiteName, GetEffectiveKiteSizeM2(), KiteGear::GetDisplayName(CurrentBoardSize)));
}

TSharedRef<SWidget> UKiteSurfGearWidget::BuildPreviewPanel()
{
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	auto Arrow = [&Layout](EKiteMenuIcon Icon, TFunction<void()> OnClicked)
	{
		// A round glass button with a chevron.
		const float Side = Layout.bTouch ? Layout.MinTarget : 40.0f;
		TSharedPtr<SButton> Button;
		const TSharedRef<SWidget> Result = SNew(SBox)
			.WidthOverride(Side)
			.HeightOverride(Side)
			[
				SAssignNew(Button, SButton)
				.IsFocusable(false)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ContentPadding(FMargin(0.0f))
				.OnClicked_Lambda([OnClicked]()
				{
					OnClicked();
					return FReply::Handled();
				})
				[
					KiteSurfMenuStyle::MakeIcon(Icon, Side * 0.38f)
				]
			];
		KiteSurfMenuStyle::StyleButton(Button, EKiteButtonKind::Secondary);
		Button->SetContentPadding(FMargin(-14.0f, -4.0f)); // undo the pill's side padding: this one is round
		return Result;
	};

	const float PreviewWidth = PreviewDisplayWidth;
	const float PreviewHeight = PreviewWidth * AKiteSurfGearPreview::ImageHeight / AKiteSurfGearPreview::ImageWidth;

	return SNew(SVerticalBox)
		// The rider, with arrows to go through them.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 14.0f, 14.0f, 2.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				Arrow(EKiteMenuIcon::Left, [this]() { CycleRiderBack(); })
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SAssignNew(PreviewName, STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
				.ColorAndOpacity(TitleColor)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				Arrow(EKiteMenuIcon::Right, [this]() { CycleRider(); })
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(14.0f, 0.0f, 14.0f, 8.0f)
		[
			SAssignNew(PreviewDescription, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", KiteSurfMenuLayout::IsTouchUI() ? 12 : 11))
			.ColorAndOpacity(HintColor)
		]
		// The stand, turning; drag it to turn it by hand.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(14.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(PreviewWidth)
			.HeightOverride(PreviewHeight)
			[
				SNew(SBorder)
				.BorderImage(KiteSurfMenuStyle::GetCardBrush())
				.BorderBackgroundColor(FLinearColor(0.02f, 0.06f, 0.12f, 1.0f))
				.Padding(6.0f)
				.Cursor(EMouseCursor::GrabHand)
				.OnMouseButtonDown_Lambda([this](const FGeometry&, const FPointerEvent& Event)
				{
					if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
					{
						return FReply::Unhandled();
					}
					bDraggingPreview = true;
					return FReply::Handled();
				})
				.OnMouseButtonUp_Lambda([this](const FGeometry&, const FPointerEvent&)
				{
					bDraggingPreview = false;
					return FReply::Handled();
				})
				.OnMouseMove_Lambda([this](const FGeometry&, const FPointerEvent& Event)
				{
					if (!bDraggingPreview || !Event.IsMouseButtonDown(EKeys::LeftMouseButton))
					{
						bDraggingPreview = false;
						return FReply::Unhandled();
					}
					if (Preview)
					{
						Preview->TurnBy(Event.GetCursorDelta().X * 0.6f);
					}
					return FReply::Handled();
				})
				[
					SNew(SImage)
					.Image_Lambda([this]() -> const FSlateBrush* { return Preview ? &PreviewBrush : nullptr; })
				]
			]
		]
		// What is rigged.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 8.0f, 14.0f, 2.0f)
		.HAlign(HAlign_Center)
		[
			SAssignNew(PreviewRig, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
			.ColorAndOpacity(LabelColor)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 0.0f, 14.0f, 12.0f)
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Drag to turn")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", KiteSurfMenuLayout::IsTouchUI() ? 12 : 10))
			.ColorAndOpacity(HintColor)
		];
}

TSharedRef<SWidget> UKiteSurfGearWidget::BuildChoiceRow(const TCHAR* Label, TSharedPtr<SButton>& OutButton, TSharedPtr<STextBlock>& OutValueText, TSharedPtr<STextBlock>& OutDescriptionText, TFunction<void()> OnClicked, TSharedPtr<STextBlock>* OutLockText)
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(120.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Label))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
					.ColorAndOpacity(LabelColor)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SAssignNew(OutButton, SButton)
				.IsFocusable(false)
				.HAlign(HAlign_Center)
				.OnClicked_Lambda([OnClicked]()
				{
					OnClicked();
					return FReply::Handled();
				})
				[
					SAssignNew(OutValueText, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
					.Margin(FMargin(6.0f, 3.0f))
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(120.0f, 3.0f, 0.0f, 0.0f)
		[
			SAssignNew(OutDescriptionText, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", KiteSurfMenuLayout::IsTouchUI() ? 12 : 10))
			.ColorAndOpacity(HintColor)
			.AutoWrapText(true)
		];
	if (OutLockText)
	{
		Box->AddSlot().AutoHeight()[MakeLockLine(*OutLockText, 120.0f)];
	}
	return Box;
}

TSharedRef<SWidget> UKiteSurfGearWidget::MakeLockLine(TSharedPtr<STextBlock>& OutLockText, float LeftPadding)
{
	// One quiet line under the row, gone when nothing in it is locked.
	return SNew(SBox)
		.Padding(FMargin(LeftPadding, 2.0f, 0.0f, 0.0f))
		[
			SAssignNew(OutLockText, STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", KiteSurfMenuLayout::IsTouchUI() ? 12 : 10))
			.ColorAndOpacity(FLinearColor(KiteHUDPalette::Gold.R, KiteHUDPalette::Gold.G, KiteHUDPalette::Gold.B, 0.8f))
			.AutoWrapText(true)
			.Visibility(EVisibility::Collapsed)
		];
}

TSharedRef<SWidget> UKiteSurfGearWidget::RebuildWidget()
{
	if (WidgetTree && WidgetTree->RootWidget)
	{
		return Super::RebuildWidget();
	}

	LoadChoices();
	SpawnPreview();
	BackgroundTexture = KiteSurfMenuStyle::LoadBackgroundTexture();
	KiteSurfMenuStyle::SetupBackgroundBrush(BackgroundBrush, BackgroundTexture);

	// Sized for the screen (KiteSurfMenuLayout). With room, the gear, the spot and the preview
	// stand side by side as on a desktop; on a short screen (a phone in landscape) the gear and
	// the spot share one list that scrolls by drag, beside the preview and the RIDE button.
	const FKiteMenuLayout Layout = KiteSurfMenuLayout::GetCurrent();
	const bool bSideBySide = !Layout.IsShort() && Layout.ContentSize.X >= SideBySideMinWidth;
	if (bSideBySide)
	{
		PreviewDisplayWidth = 400.0f;
	}
	else
	{
		// The preview's height is what is left beside the list once its captions and the
		// buttons are in; it keeps the picture's shape.
		const float PreviewHeight = static_cast<float>(Layout.ContentSize.Y) - 200.0f - Layout.MinTarget;
		PreviewDisplayWidth = FMath::Clamp(PreviewHeight * AKiteSurfGearPreview::ImageWidth / AKiteSurfGearPreview::ImageHeight, 180.0f, 400.0f);
	}

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox)
		// The title, with DEFAULT GEAR at its right: one tap back to the 9 m in 20 kn.
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, 14.0f, 20.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				KiteSurfMenuStyle::MakeTitle(FText::FromString(TEXT("GEAR")), 28)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				KiteSurfMenuStyle::MakeButton(DefaultGearButton, EKiteButtonKind::Secondary, GetDefaultGearLabel(), EKiteMenuIcon::Restart,
					Layout.bTouch ? 15 : 14, Layout.MinTarget, [this]() { ResetToDefaultGear(); })
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, 0.0f, 20.0f, 12.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Pick the wind, then rig for it. The kite size you pick stays at any wind.")))
			.AutoWrapText(true)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", KiteSurfMenuLayout::IsTouchUI() ? 12 : 11))
			.ColorAndOpacity(HintColor)
		]
		// Wind
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, 8.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(120.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("WIND")))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
					.ColorAndOpacity(LabelColor)
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				// A full touch target tall on a touch screen.
				SNew(SBox)
				.MinDesiredHeight(Layout.bTouch ? Layout.MinTarget : 0.0f)
				[
					SAssignNew(WindSlider, SSlider)
					.IsFocusable(false)
					.Value((CurrentWindKnots - MinWindKnots) / (MaxWindKnots - MinWindKnots))
					.StepSize(1.0f / (MaxWindKnots - MinWindKnots))
					.OnValueChanged_Lambda([this](float Normalised)
					{
						SetWindKnots(MinWindKnots + Normalised * (MaxWindKnots - MinWindKnots));
					})
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(70.0f).HAlign(HAlign_Right)
				[
					SAssignNew(WindText, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
					.ColorAndOpacity(KiteHUDPalette::Accent)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 0.0f)
		[
			MakeLockLine(WindLockText, 120.0f)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("KITE SIZE"), KiteSizeButton, KiteSizeText, KiteSizeDescription, [this]() { CycleKiteSize(); }, &KiteSizeLockText)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("KITE"), KiteModelButton, KiteModelText, KiteModelDescription, [this]() { CycleKiteModel(); }, &KiteModelLockText)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("BOARD"), BoardButton, BoardText, BoardDescription, [this]() { CycleBoardSize(); }, &BoardLockText)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("RIDER"), RiderButton, RiderText, RiderDescription, [this]() { CycleRider(); }, &RiderLockText)
		]
		;

	// RIDE (APPLY over a ride) and BACK: under the rows on a desktop, under the preview at the
	// bottom right on a short screen, where the right thumb is.
	const TSharedRef<SWidget> Actions = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.Padding(0.0f, 0.0f, 6.0f, 0.0f)
		[
			KiteSurfMenuStyle::MakeButton(ConfirmButton, EKiteButtonKind::Primary, FText::FromString(bDuringRide ? TEXT("APPLY") : TEXT("RIDE")),
				bDuringRide ? EKiteMenuIcon::Check : EKiteMenuIcon::Play, 18, Layout.MinTarget, [this]() { Confirm(); })
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			KiteSurfMenuStyle::MakeButton(BackButton, EKiteButtonKind::Quiet, FText::FromString(TEXT("BACK")), EKiteMenuIcon::Back, 18, Layout.MinTarget, [this]() { Cancel(); })
		];

	const TSharedRef<SVerticalBox> SpotRows = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, 14.0f, 20.0f, 4.0f)
		[
			KiteSurfMenuStyle::MakeTitle(FText::FromString(TEXT("SPOT")), 28)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(20.0f, 0.0f, 20.0f, 12.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("What is in the water.")))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", KiteSurfMenuLayout::IsTouchUI() ? 12 : 11))
			.ColorAndOpacity(HintColor)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("MAP"), MapButton, MapText, MapDescription, [this]() { CycleMap(); }, &MapLockText)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("SANDBARS"), SandbarsButton, SandbarsText, SandbarsDescription, [this]() { ToggleSandbars(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f)
		[
			BuildChoiceRow(TEXT("ISLANDS"), IslandsButton, IslandsText, IslandsDescription, [this]() { ToggleIslands(); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(20.0f, 8.0f, 20.0f, 14.0f)
		[
			BuildChoiceRow(TEXT("SHARKS"), SharksButton, SharksText, SharksDescription, [this]() { ToggleSharks(); })
		];

	auto FitHeight = [](const TSharedRef<SWidget>& Content) -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.MaxDesiredHeight_Lambda([]() { return FOptionalSize(static_cast<float>(KiteSurfMenuLayout::GetCurrent().ContentSize.Y)); })
			[
				Content
			];
	};

	TSharedPtr<SWidget> Panel;
	if (bSideBySide)
	{
		Rows->AddSlot()
		.AutoHeight()
		.Padding(20.0f, 18.0f, 20.0f, 14.0f)
		[
			Actions
		];
		const TSharedRef<SScrollBox> RowsScroll = KiteSurfMenuLayout::MakeScrollBox();
		RowsScroll->AddSlot()[Rows];
		const TSharedRef<SScrollBox> SpotScroll = KiteSurfMenuLayout::MakeScrollBox();
		SpotScroll->AddSlot()[SpotRows];
		Navigator.AddScrollBox(RowsScroll);
		Navigator.AddScrollBox(SpotScroll);
		Panel = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Top)
			[
				SNew(SBox)
				.WidthOverride(520.0f)
				[
					FitHeight(KiteSurfMenuStyle::BuildPanel(RowsScroll))
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Top)
			.Padding(18.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SBox)
				.WidthOverride(400.0f)
				[
					FitHeight(KiteSurfMenuStyle::BuildPanel(SpotScroll))
				]
			]
			// Who and what: the rider, kite and board as chosen, turning on a stand.
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Top)
			.Padding(18.0f, 0.0f, 0.0f, 0.0f)
			[
				FitHeight(KiteSurfMenuStyle::BuildPanel(BuildPreviewPanel()))
			];
	}
	else
	{
		Rows->AddSlot()
		.AutoHeight()
		[
			SpotRows
		];
		const TSharedRef<SScrollBox> RowsScroll = KiteSurfMenuLayout::MakeScrollBox();
		RowsScroll->AddSlot()[Rows];
		Navigator.AddScrollBox(RowsScroll);
		Panel = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.MaxWidth(620.0f)
			[
				KiteSurfMenuStyle::BuildPanel(RowsScroll)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(14.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					KiteSurfMenuStyle::BuildPanel(BuildPreviewPanel())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 10.0f, 0.0f, 0.0f)
				[
					Actions
				]
			];
	}

	// Over the paused game the game is dimmed behind; from the main menu the menu art is.
	TSharedRef<SWidget> Root = KiteSurfMenuLayout::WrapScreen(
		SNew(SBox)
		.HAlign(bSideBySide && !bDuringRide ? HAlign_Left : HAlign_Center)
		.VAlign(bSideBySide ? VAlign_Center : VAlign_Fill)
		.Padding(FMargin(bSideBySide && !bDuringRide ? 46.0f : 0.0f, 0.0f, 0.0f, 0.0f))
		[
			Panel.ToSharedRef()
		]);
	if (bDuringRide)
	{
		Root = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(KiteSurfMenuStyle::GetScrimColor())
			.Padding(0.0f)
			[
				Root
			];
	}
	else
	{
		Root = KiteSurfMenuStyle::BuildBackdrop(&BackgroundBrush, BackgroundTexture != nullptr, KiteSurfMenuStyle::MenuLoopBrush(GetGameInstance()), Root);
	}

	for (const TSharedPtr<SButton>& Button : { KiteSizeButton, KiteModelButton, BoardButton, RiderButton, MapButton, SandbarsButton, IslandsButton, SharksButton })
	{
		KiteSurfMenuStyle::StyleButton(Button, EKiteButtonKind::Secondary);
		KiteSurfMenuLayout::PadToTarget(Layout, Button, 24.0f);
	}
	if (WindSlider.IsValid())
	{
		WindSlider->SetStyle(&KiteSurfMenuStyle::GetSliderStyle(Layout.bTouch));
	}

	// A finger that lands on a row's button drags the list (KiteSurfMenuLayout::ButtonsTapNotDrag).
	KiteSurfMenuLayout::ButtonsTapNotDrag(Rows);
	KiteSurfMenuLayout::ButtonsTapNotDrag(SpotRows);

	UpdateTexts();
	return Root;
}

void UKiteSurfGearWidget::CycleMap()
{
	const TArray<FString> Maps = { TEXT("L_OpenWater"), TEXT("L_FlatWater"), TEXT("L_StormWater") };
	int32 Index = Maps.IndexOfByKey(CurrentMapName);
	if (Index == INDEX_NONE) Index = 0;
	for (int32 Step = 1; Step < Maps.Num(); ++Step)
	{
		const FString& Next = Maps[(Index + Step) % Maps.Num()];
		if (IsMapUsable(Next))
		{
			CurrentMapName = Next;
			break;
		}
	}
	UpdateTexts();
}

void UKiteSurfGearWidget::ToggleIslands()
{
	bIslands = !bIslands;
	UpdateTexts();
}

void UKiteSurfGearWidget::ToggleSandbars()
{
	bSandbars = !bSandbars;
	UpdateTexts();
}

void UKiteSurfGearWidget::ToggleSharks()
{
	bSharks = !bSharks;
	UpdateTexts();
}

void UKiteSurfGearWidget::CycleRider()
{
	ERiderCharacter Rider = CurrentRider;
	for (int32 Step = 0; Step < static_cast<int32>(ERiderCharacter::Count); ++Step)
	{
		Rider = RiderCharacter::Next(Rider);
		if (IsRiderUsable(Rider))
		{
			CurrentRider = Rider;
			break;
		}
	}
	UpdateTexts();
}

void UKiteSurfGearWidget::CycleRiderBack()
{
	const int32 Count = static_cast<int32>(ERiderCharacter::Count);
	int32 Index = static_cast<int32>(CurrentRider);
	for (int32 Step = 0; Step < Count; ++Step)
	{
		Index = (Index + Count - 1) % Count;
		if (IsRiderUsable(RiderCharacter::FromIndex(Index)))
		{
			CurrentRider = RiderCharacter::FromIndex(Index);
			break;
		}
	}
	UpdateTexts();
}

void UKiteSurfGearWidget::CycleKiteModel()
{
	EKiteModel Model = CurrentKiteModel;
	for (int32 Step = 0; Step < static_cast<int32>(EKiteModel::Count); ++Step)
	{
		Model = KiteGear::Next(Model);
		if (IsKiteModelUsable(Model))
		{
			CurrentKiteModel = Model;
			break;
		}
	}
	UpdateTexts();
}

void UKiteSurfGearWidget::CycleKiteSize()
{
	// AUTO, then smallest to biggest of the usable sizes, then back to AUTO.
	CurrentKiteSizeM2 = StepKiteSize(1);
	UpdateTexts();
}

void UKiteSurfGearWidget::SetKiteSizeM2(float SizeM2)
{
	CurrentKiteSizeM2 = UKiteComponent::GetKiteSizesM2().Contains(SizeM2) ? SizeM2 : 0.0f;
	UpdateTexts();
}

FKiteMenuNavigator::FItem UKiteSurfGearWidget::MakeKiteSizeItem()
{
	// Accept steps on to the next size as a click does; left and right step either way through
	// recommended, 5 m ... 17 m.
	FKiteMenuNavigator::FItem Item;
	Item.Activate = [this]() { CycleKiteSize(); };
	Item.Adjust = [this](int32 Direction)
	{
		SetKiteSizeM2(StepKiteSize(Direction));
	};
	const TWeakPtr<SButton> WeakButton = KiteSizeButton;
	Item.Highlight = [WeakButton](bool bSelected)
	{
		const TSharedPtr<SButton> Pinned = WeakButton.Pin();
		if (Pinned.IsValid() && !KiteSurfMenuStyle::SetButtonSelected(Pinned, bSelected))
		{
			Pinned->SetBorderBackgroundColor(bSelected ? KiteHUDPalette::Accent : FLinearColor::White);
		}
	};
	return Item;
}

void UKiteSurfGearWidget::CycleBoardSize()
{
	EBoardSize Board = CurrentBoardSize;
	for (int32 Step = 0; Step < static_cast<int32>(EBoardSize::Count); ++Step)
	{
		Board = KiteGear::Next(Board);
		if (IsBoardUsable(Board))
		{
			CurrentBoardSize = Board;
			break;
		}
	}
	UpdateTexts();
}

void UKiteSurfGearWidget::SetWindKnots(float Knots)
{
	const FCareerWindRange Range = GetUsableWindRange();
	CurrentWindKnots = FMath::Clamp(FMath::RoundToFloat(Knots), Range.MinKnots, Range.MaxKnots);
	UpdateTexts();
}

void UKiteSurfGearWidget::ResetToDefaultGear()
{
	CurrentWindKnots = FMath::Clamp(UKiteSurfGameInstance::DefaultWindKnots, MinWindKnots, MaxWindKnots);
	CurrentKiteSizeM2 = UKiteSurfGameInstance::DefaultKiteSizeM2;
	CurrentKiteModel = UKiteSurfGameInstance::DefaultKiteModel;
	CurrentBoardSize = UKiteSurfGameInstance::DefaultBoardSize;
	CurrentMapName = UKiteSurfGameInstance::DefaultMapName;
	UpdateTexts();
}

bool UKiteSurfGearWidget::IsDefaultGear() const
{
	return FMath::IsNearlyEqual(CurrentWindKnots, UKiteSurfGameInstance::DefaultWindKnots) && CurrentKiteSizeM2 == UKiteSurfGameInstance::DefaultKiteSizeM2
		&& CurrentKiteModel == UKiteSurfGameInstance::DefaultKiteModel && CurrentBoardSize == UKiteSurfGameInstance::DefaultBoardSize
		&& CurrentMapName == UKiteSurfGameInstance::DefaultMapName;
}

FText UKiteSurfGearWidget::GetDefaultGearLabel()
{
	return FText::FromString(FString::Printf(TEXT("DEFAULT  %.0f m · %.0f kn"), UKiteSurfGameInstance::DefaultKiteSizeM2, UKiteSurfGameInstance::DefaultWindKnots));
}

float UKiteSurfGearWidget::GetEffectiveKiteSizeM2() const
{
	if (CurrentKiteSizeM2 > 0.0f)
	{
		return CurrentKiteSizeM2;
	}
	// AUTO rigs the recommended size, or the usable size nearest to it.
	const float Recommended = UKiteComponent::RecommendKiteSizeM2(CurrentWindKnots);
	if (IsKiteSizeUsableImpl(Recommended, true))
	{
		return Recommended;
	}
	float Best = Recommended;
	float BestGap = TNumericLimits<float>::Max();
	for (const float Size : UKiteComponent::GetKiteSizesM2())
	{
		if (IsKiteSizeUsableImpl(Size, true) && FMath::Abs(Size - Recommended) < BestGap)
		{
			Best = Size;
			BestGap = FMath::Abs(Size - Recommended);
		}
	}
	return Best;
}

FString UKiteSurfGearWidget::GetKiteSizeText() const
{
	const float Recommended = UKiteComponent::RecommendKiteSizeM2(CurrentWindKnots);
	if (CurrentKiteSizeM2 <= 0.0f)
	{
		return FString::Printf(TEXT("AUTO: %.0f m"), GetEffectiveKiteSizeM2());
	}
	return FString::Printf(TEXT("%.0f m"), CurrentKiteSizeM2);
}

FString UKiteSurfGearWidget::GetPowerText() const
{
	const float Recommended = UKiteComponent::RecommendKiteSizeM2(CurrentWindKnots);
	const float Ratio = GetEffectiveKiteSizeM2() / FMath::Max(Recommended, 1.0f);
	if (CurrentKiteSizeM2 <= 0.0f)
	{
		return FString::Printf(TEXT("The size a rider would rig for %.0f kn. Click to choose your own."), CurrentWindKnots);
	}
	if (Ratio < 0.8f)
	{
		return FString::Printf(TEXT("Small for %.0f kn (%.0f m recommended): easy to hold, quick to loop, less lift."), CurrentWindKnots, Recommended);
	}
	if (Ratio > 1.25f)
	{
		return FString::Printf(TEXT("Big for %.0f kn (%.0f m recommended): huge pull and lift, hard to hold down."), CurrentWindKnots, Recommended);
	}
	return FString::Printf(TEXT("Well powered for %.0f kn (%.0f m recommended)."), CurrentWindKnots, Recommended);
}

void UKiteSurfGearWidget::UpdateTexts()
{
	auto Set = [](const TSharedPtr<STextBlock>& Block, const FString& Text)
	{
		if (Block.IsValid())
		{
			Block->SetText(FText::FromString(Text));
		}
	};
	Set(WindText, FString::Printf(TEXT("%.0f kn"), CurrentWindKnots));
	if (WindSlider.IsValid())
	{
		const float Normalised = (CurrentWindKnots - MinWindKnots) / (MaxWindKnots - MinWindKnots);
		if (!FMath::IsNearlyEqual(WindSlider->GetValue(), Normalised, 0.001f))
		{
			WindSlider->SetValue(Normalised); // moved by the keys rather than the mouse
		}
	}
	Set(KiteSizeText, GetKiteSizeText());
	Set(KiteSizeDescription, GetPowerText());
	Set(KiteModelText, KiteGear::GetDisplayName(CurrentKiteModel));
	Set(KiteModelDescription, KiteGear::GetDescription(CurrentKiteModel));
	Set(BoardText, KiteGear::GetDisplayName(CurrentBoardSize));
	Set(BoardDescription, KiteGear::GetDescription(CurrentBoardSize));
	Set(RiderText, RiderCharacter::GetDisplayName(CurrentRider));
	Set(RiderDescription, TEXT("Who is on the board."));
	
	const FString MapDisplayName = UKiteSurfGameInstance::GetMapDisplayName(CurrentMapName);
	FString MapDesc = TEXT("Deep blue water rolling with the wind.");
	if (CurrentMapName == TEXT("L_FlatWater")) { MapDesc = TEXT("Smooth glassy water, perfect for freestyle."); }
	else if (CurrentMapName == TEXT("L_StormWater")) { MapDesc = TEXT("Huge swell, moody lighting and challenging conditions."); }
	Set(MapText, MapDisplayName);
	Set(MapDescription, MapDesc);

	Set(SandbarsText, bSandbars ? TEXT("ON") : TEXT("OFF"));
	Set(SandbarsDescription, TEXT("Strips of sand across your reach. Jump them: riding onto one is a crash."));
	Set(IslandsText, bIslands ? TEXT("ON") : TEXT("OFF"));
	Set(IslandsDescription, TEXT("Sand islands with palms, further out. Something to ride round."));
	Set(SharksText, bSharks ? TEXT("ON") : TEXT("OFF"));
	Set(SharksDescription, TEXT("They patrol in circles, and come for a rider who is down in the water."));

	// What is locked, row by row, and where it comes from.
	auto SetLock = [](const TSharedPtr<STextBlock>& Block, const FString& Locked)
	{
		if (Block.IsValid())
		{
			Block->SetText(Locked.IsEmpty() ? FText::GetEmpty() : FText::FromString(FString::Printf(TEXT("LOCKED  %s"), *Locked)));
			Block->SetVisibility(Locked.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
		}
	};
	SetLock(WindLockText, GetLockedText(ECareerUnlockKind::WindRange));
	SetLock(KiteSizeLockText, GetLockedText(ECareerUnlockKind::KiteSize));
	SetLock(KiteModelLockText, GetLockedText(ECareerUnlockKind::KiteModel));
	SetLock(BoardLockText, GetLockedText(ECareerUnlockKind::Board));
	SetLock(RiderLockText, GetLockedText(ECareerUnlockKind::Rider));
	SetLock(MapLockText, GetLockedText(ECareerUnlockKind::FreeRideMap));
	// Mags's loaner: the stop's own gear, lent for its sessions.
	auto Loan = [](const TSharedPtr<STextBlock>& Block, bool bOnLoan)
	{
		if (Block.IsValid() && bOnLoan)
		{
			Block->SetText(FText::FromString(Block->GetText().ToString() + TEXT("  ·  LOANER")));
		}
	};
	Loan(KiteModelText, !IsKiteModelUsableImpl(CurrentKiteModel, false));
	Loan(KiteSizeText, CurrentKiteSizeM2 > 0.0f && !IsKiteSizeUsableImpl(CurrentKiteSizeM2, false));
	Loan(BoardText, !IsBoardUsableImpl(CurrentBoardSize, false));
	UpdatePreview();
}

void UKiteSurfGearWidget::Confirm()
{
	if (UWorld* World = GetWorld())
	{
		if (UKiteSurfGameInstance* GI = Cast<UKiteSurfGameInstance>(World->GetGameInstance()))
		{
			// The loaner rigs this ride only: free ride keeps its own choice of what is on loan.
			const UCareerSubsystem* Career = GetCareer();
			const FCareerWindRange OwnedWind = Career ? CareerRules::WindRange(Career->GetSave(), CareerCatalog::Get()) : FCareerWindRange{ MinWindKnots, MaxWindKnots };
			const bool bWindOwned = !Career || CareerRules::HasEverything(Career->GetSave()) || (CurrentWindKnots >= OwnedWind.MinKnots && CurrentWindKnots <= OwnedWind.MaxKnots);
			if (bWindOwned || LoanerStopId.IsNone())
			{
				GI->SetPendingWindKnots(CurrentWindKnots);
			}
			GI->SetRiderCharacter(CurrentRider);
			if (IsKiteModelUsableImpl(CurrentKiteModel, false))
			{
				GI->SetKiteModel(CurrentKiteModel);
			}
			// AUTO stays AUTO unless the size it would rig is locked; then the usable one is stored.
			const bool bAutoLocked = CurrentKiteSizeM2 <= 0.0f && !FMath::IsNearlyEqual(GetEffectiveKiteSizeM2(), UKiteComponent::RecommendKiteSizeM2(CurrentWindKnots));
			const float StoredSize = bAutoLocked ? GetEffectiveKiteSizeM2() : CurrentKiteSizeM2;
			if (StoredSize <= 0.0f || IsKiteSizeUsableImpl(StoredSize, false))
			{
				GI->SetKiteSizeM2(StoredSize);
			}
			if (IsBoardUsableImpl(CurrentBoardSize, false))
			{
				GI->SetBoardSize(CurrentBoardSize);
			}
			GI->SetSpotFeatures(bIslands, bSandbars, bSharks);
			GI->SetPendingMapName(CurrentMapName);
			GI->SaveSettingsToDisk();
		}

		// A ride that is already under way is re-rigged on the spot.
		const APlayerController* PC = World->GetFirstPlayerController();
		if (AKiteRiderPawn* Rider = PC ? Cast<AKiteRiderPawn>(PC->GetPawn()) : nullptr)
		{
			if (UWindComponent* Wind = Rider->GetWind())
			{
				const FVector Direction = Wind->BaseWind.IsNearlyZero() ? FVector::ForwardVector : Wind->BaseWind.GetSafeNormal();
				Wind->BaseWind = Direction * KiteUnits::KnotsToCmS(CurrentWindKnots);
			}
			if (UKiteComponent* Kite = Rider->GetKite())
			{
				Kite->SetKiteModel(CurrentKiteModel);
				Kite->SetKiteSize(GetEffectiveKiteSizeM2());
			}
			if (UBoardMovementComponent* Board = Rider->GetBoardMovement())
			{
				Board->SetBoardSize(CurrentBoardSize);
			}
			Rider->SetRiderCharacter(CurrentRider);
		}

		// The spot keeps its layout; features switch on and off where they are.
		if (const TActorIterator<AKiteSurfSpot> Spot(World); Spot)
		{
			Spot->SetFeatures(bIslands, bSandbars, bSharks);
		}
	}

	OnConfirmedDelegate.Broadcast();
	RemoveFromParent();
}

void UKiteSurfGearWidget::Cancel()
{
	OnCancelledDelegate.Broadcast();
	RemoveFromParent();
}

void UKiteSurfGearWidget::FocusFirst()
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

FKiteMenuNavigator& UKiteSurfGearWidget::GetNavigator()
{
	if (Navigator.Num() == 0)
	{
		BuildNavigation();
		Navigator.Select(Navigator.DefaultIndex);
	}
	return Navigator;
}

void UKiteSurfGearWidget::BuildNavigation()
{
	Navigator.Reset();
	Navigator.OnAction = [this](FKiteMenuNavigator::EAction Action)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, Action == FKiteMenuNavigator::EAction::Activated ? EKiteMenuSound::Select : EKiteMenuSound::Move);
	};
	Navigator.AddButton(DefaultGearButton, [this]() { ResetToDefaultGear(); });
	Navigator.AddSlider(WindSlider, [this](int32 Direction) { SetWindKnots(CurrentWindKnots + Direction); });
	Navigator.AddItem(MakeKiteSizeItem());
	Navigator.AddButton(KiteModelButton, [this]() { CycleKiteModel(); }, true);
	Navigator.AddButton(BoardButton, [this]() { CycleBoardSize(); }, true);
	Navigator.AddButton(RiderButton, [this]() { CycleRider(); }, true);
	Navigator.AddButton(MapButton, [this]() { CycleMap(); }, true);
	Navigator.AddButton(SandbarsButton, [this]() { ToggleSandbars(); }, true);
	Navigator.AddButton(IslandsButton, [this]() { ToggleIslands(); }, true);
	Navigator.AddButton(SharksButton, [this]() { ToggleSharks(); }, true);
	Navigator.DefaultIndex = Navigator.AddButton(ConfirmButton, [this]() { Confirm(); });
	Navigator.AddButton(BackButton, [this]() { Cancel(); });
}

FReply UKiteSurfGearWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (GetNavigator().HandleKey(Key))
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		KiteSurfMenuStyle::PlayMenuSound(this, EKiteMenuSound::Back);
		Cancel();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}
