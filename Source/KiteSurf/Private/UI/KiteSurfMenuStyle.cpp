#include "UI/KiteSurfMenuStyle.h"
#include "Engine/GameInstance.h"
#include "UI/KiteSurfMenuVideo.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "UI/KiteSurfGameInstance.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateTypes.h"
#include "Types/ISlateMetaData.h"
#include "UI/KiteSurfHUDStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

UTexture2D* KiteSurfMenuStyle::LoadBackgroundTexture()
{
	return LoadObject<UTexture2D>(nullptr, TEXT("/Game/Textures/T_MenuBackground"));
}

void KiteSurfMenuStyle::SetupBackgroundBrush(FSlateBrush& Brush, UTexture2D* Texture)
{
	Brush = FSlateBrush();
	if (Texture)
	{
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		Brush.DrawAs = ESlateBrushDrawType::Image;
	}
}

TSharedRef<SWidget> KiteSurfMenuStyle::BuildBackdrop(const FSlateBrush* BackgroundBrush, bool bHasTexture, const TSharedRef<SWidget>& Content)
{
	return BuildBackdrop(BackgroundBrush, bHasTexture, TAttribute<const FSlateBrush*>(), Content);
}

TAttribute<const FSlateBrush*> KiteSurfMenuStyle::MenuLoopBrush(UGameInstance* GameInstance)
{
	TWeakObjectPtr<UKiteSurfMenuVideoSubsystem> Videos = GameInstance ? GameInstance->GetSubsystem<UKiteSurfMenuVideoSubsystem>() : nullptr;
	if (!Videos.IsValid())
	{
		return TAttribute<const FSlateBrush*>();
	}
	return TAttribute<const FSlateBrush*>::CreateLambda([Videos]() -> const FSlateBrush*
	{
		// Waits for the intro: the loop starts when it is over.
		UKiteSurfMenuVideoSubsystem* Subsystem = Videos.Get();
		if (!Subsystem || !Subsystem->HasPlayedIntro())
		{
			return nullptr;
		}
		const UKiteSurfVideoPlayer* Loop = Subsystem->GetLoop();
		return Loop ? Loop->GetBrush() : nullptr;
	});
}

TSharedRef<SWidget> KiteSurfMenuStyle::BuildBackdrop(const FSlateBrush* BackgroundBrush, bool bHasTexture, TAttribute<const FSlateBrush*> VideoBrush, const TSharedRef<SWidget>& Content)
{
	TSharedRef<SOverlay> Overlay = SNew(SOverlay);

	// A solid colour underneath in any case, so nothing behind the menu shows through.
	Overlay->AddSlot()
	[
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.01f, 0.03f, 0.08f, 1.0f))
	];
	if (bHasTexture && BackgroundBrush)
	{
		// Stretched to the screen. The art is 16:9, so on a 16:9 screen that is its own shape.
		Overlay->AddSlot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SImage).Image(BackgroundBrush)
		];
	}
	if (VideoBrush.IsBound() || VideoBrush.Get(nullptr))
	{
		// Transparent until its first frame, so the still above shows through while it starts.
		Overlay->AddSlot()
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		[
			SNew(SImage).Image(VideoBrush)
		];
	}
	Overlay->AddSlot()
	[
		Content
	];
	return Overlay;
}

TSharedRef<SWidget> KiteSurfMenuStyle::BuildPanel(const TSharedRef<SWidget>& Content)
{
	return SNew(SBorder)
		.BorderImage(GetPanelBrush())
		.Padding(FMargin(10.0f, 12.0f))
		[
			Content
		];
}

USoundBase* KiteSurfMenuStyle::GetMenuSound(EKiteMenuSound Sound)
{
	switch (Sound)
	{
	case EKiteMenuSound::Move:
		return LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SW_UIMove"));
	case EKiteMenuSound::Back:
		return LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SW_UIBack"));
	default:
		return LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SW_UISelect"));
	}
}

void KiteSurfMenuStyle::PlayMenuSound(const UObject* WorldContext, EKiteMenuSound Sound)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UKiteSurfGameInstance* GI = World ? Cast<UKiteSurfGameInstance>(World->GetGameInstance()) : nullptr;
	const float Volume = 0.7f * (GI ? GI->EffectsVolume : 1.0f);
	if (USoundBase* Asset = World && Volume > 0.0f ? GetMenuSound(Sound) : nullptr)
	{
		UGameplayStatics::PlaySound2D(WorldContext, Asset, Volume);
	}
}

// ---------------------------------------------------------------------------------------------
// The look: glass panels, pill buttons, eased motion, line icons.

void FKiteButtonMotion::Step(float DeltaSeconds, bool bHovered, bool bPressed)
{
	Hover = KiteHUDEase::Towards(Hover, bHovered ? 1.0f : 0.0f, DeltaSeconds, HalfLifeSeconds);
	Press = KiteHUDEase::Towards(Press, bPressed ? 1.0f : 0.0f, DeltaSeconds, HalfLifeSeconds);
	Select = KiteHUDEase::Towards(Select, bSelected ? 1.0f : 0.0f, DeltaSeconds, HalfLifeSeconds);
}

float FKiteButtonMotion::GetScale() const
{
	return 1.0f + GrowBy * FMath::Max(Hover, Select) - PressShrinkBy * Press;
}

float FKiteButtonMotion::GetHighlight() const
{
	return FMath::Clamp(FMath::Max(Select, 0.7f * Hover) + 0.3f * Press, 0.0f, 1.0f);
}

bool FKiteButtonMotion::IsSettled(bool bHovered, bool bPressed) const
{
	constexpr float Tolerance = 0.002f;
	return FMath::IsNearlyEqual(Hover, bHovered ? 1.0f : 0.0f, Tolerance)
		&& FMath::IsNearlyEqual(Press, bPressed ? 1.0f : 0.0f, Tolerance)
		&& FMath::IsNearlyEqual(Select, bSelected ? 1.0f : 0.0f, Tolerance);
}

namespace KiteSurfMenuStylePrivate
{
	/** The dark navy the primary button's label is printed in. */
	const FLinearColor PrimaryInk(0.03f, 0.08f, 0.14f, 1.0f);

	/** What StyleButton hangs on a button: its kind and its motion. */
	class FKiteButtonMeta : public ISlateMetaData
	{
	public:
		SLATE_METADATA_TYPE(FKiteButtonMeta, ISlateMetaData)

		explicit FKiteButtonMeta(EKiteButtonKind InKind) : Kind(InKind) {}

		EKiteButtonKind Kind;
		FKiteButtonMotion Motion;
		/** The motion has been applied to the button at least once. */
		bool bApplied = false;
	};

	/** Points round an ellipse from StartDeg to EndDeg (0 up, clockwise), centre and radii in the unit square. */
	TArray<FVector2D> Arc(const FVector2D& Centre, float RadiusX, float RadiusY, float StartDeg, float EndDeg, int32 Segments)
	{
		TArray<FVector2D> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Deg = FMath::Lerp(StartDeg, EndDeg, static_cast<float>(Index) / Segments);
			const float Rad = FMath::DegreesToRadians(Deg);
			Points.Add(Centre + FVector2D(FMath::Sin(Rad) * RadiusX, -FMath::Cos(Rad) * RadiusY));
		}
		return Points;
	}

	/** A line icon: the strokes of GetIconStrokes, scaled to the widget and drawn anti-aliased. */
	class SKiteMenuIcon : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SKiteMenuIcon)
			: _Icon(EKiteMenuIcon::None)
			, _Size(20.0f)
		{}
			SLATE_ARGUMENT(EKiteMenuIcon, Icon)
			SLATE_ARGUMENT(float, Size)
			SLATE_ATTRIBUTE(FSlateColor, Color)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Size = InArgs._Size;
			Color = InArgs._Color;
			Strokes = KiteSurfMenuStyle::GetIconStrokes(InArgs._Icon);
		}

		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(Size, Size);
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const FVector2D Local = AllottedGeometry.GetLocalSize();
			const float Side = FMath::Min(Local.X, Local.Y);
			const FVector2D Origin = (Local - FVector2D(Side, Side)) * 0.5f;
			// Inset so the outer strokes stay inside the box.
			const float Thickness = FMath::Max(Side * 0.11f, 1.5f);
			const float Inset = Thickness * 0.5f;
			const float Span = Side - 2.0f * Inset;
			const FLinearColor Tint = (Color.IsSet() ? Color.Get().GetColor(InWidgetStyle) : InWidgetStyle.GetForegroundColor()) * InWidgetStyle.GetColorAndOpacityTint();
			for (const TArray<FVector2D>& Stroke : Strokes)
			{
				TArray<FVector2f> Points;
				Points.Reserve(Stroke.Num());
				for (const FVector2D& Point : Stroke)
				{
					Points.Add(FVector2f(Origin + FVector2D(Inset, Inset) + Point * Span));
				}
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint, true, Thickness);
			}
			return LayerId;
		}

	private:
		float Size = 20.0f;
		TAttribute<FSlateColor> Color;
		TArray<TArray<FVector2D>> Strokes;
	};

	/** Content that fades and slides into place when it first appears. */
	class SKiteScreenIntro : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SKiteScreenIntro) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			ChildSlot
			[
				InArgs._Content.Widget
			];
			SetRenderOpacity(0.0f);
			SetRenderTransform(FSlateRenderTransform(FVector2f(0.0f, KiteSurfMenuStyle::IntroSlide)));
			RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SKiteScreenIntro::Animate));
		}

	private:
		EActiveTimerReturnType Animate(double, float DeltaSeconds)
		{
			// The first frame's delta can include a load; count at most a frame of it.
			Age += FMath::Min(DeltaSeconds, 1.0f / 30.0f);
			SetRenderOpacity(KiteSurfMenuStyle::ScreenIntroAlpha(Age));
			SetRenderTransform(FSlateRenderTransform(FVector2f(0.0f, KiteSurfMenuStyle::ScreenIntroOffset(Age))));
			return Age >= KiteSurfMenuStyle::IntroSeconds ? EActiveTimerReturnType::Stop : EActiveTimerReturnType::Continue;
		}

		float Age = 0.0f;
	};
}

const FSlateBrush* KiteSurfMenuStyle::GetPanelBrush()
{
	// KiteHUDPalette::GlassStrong, denser, as menus hold more text than a HUD card.
	static const FSlateRoundedBoxBrush Brush(FLinearColor(0.012f, 0.04f, 0.08f, 0.80f), PanelRadius);
	return &Brush;
}

const FSlateBrush* KiteSurfMenuStyle::GetCardBrush()
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor::White, CardRadius);
	return &Brush;
}

const FSlateBrush* KiteSurfMenuStyle::GetPillBrush()
{
	static const FSlateRoundedBoxBrush Brush(FLinearColor::White);
	return &Brush;
}

FLinearColor KiteSurfMenuStyle::GetScrimColor()
{
	return FLinearColor(0.01f, 0.03f, 0.07f, 0.78f);
}

FLinearColor KiteSurfMenuStyle::GetButtonFill(EKiteButtonKind Kind, float Highlight)
{
	const float T = FMath::Clamp(Highlight, 0.0f, 1.0f);
	switch (Kind)
	{
	case EKiteButtonKind::Primary:
		// Warm gold, brighter when selected.
		return FMath::Lerp(FLinearColor::FromSRGBColor(FColor(255, 178, 44)), FLinearColor::FromSRGBColor(FColor(255, 206, 84)), T);
	case EKiteButtonKind::Quiet:
		return FMath::Lerp(FLinearColor(1.0f, 1.0f, 1.0f, 0.07f), KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.34f), T);
	case EKiteButtonKind::Danger:
		return FMath::Lerp(KiteHUDPalette::Fade(KiteHUDPalette::Danger, 0.24f), KiteHUDPalette::Fade(KiteHUDPalette::Danger, 0.55f), T);
	case EKiteButtonKind::Secondary:
	default:
		// Glass, turning the HUD's cyan when selected.
		return FMath::Lerp(FLinearColor(1.0f, 1.0f, 1.0f, 0.13f), KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.42f), T);
	}
}

FLinearColor KiteSurfMenuStyle::GetButtonInk(EKiteButtonKind Kind)
{
	return Kind == EKiteButtonKind::Primary ? KiteSurfMenuStylePrivate::PrimaryInk : KiteHUDPalette::Ink;
}

const FButtonStyle& KiteSurfMenuStyle::GetButtonStyle(EKiteButtonKind Kind)
{
	auto Make = [](EKiteButtonKind ForKind)
	{
		// White pills: the fill is the tint the button's motion sets (GetButtonFill), so it can glow.
		const FLinearColor Ink = GetButtonInk(ForKind);
		FButtonStyle Style;
		Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor::White));
		Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor::White));
		Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.88f, 0.88f, 0.88f, 1.0f)));
		Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.4f)));
		Style.SetNormalForeground(Ink);
		Style.SetHoveredForeground(Ink);
		Style.SetPressedForeground(Ink);
		Style.SetDisabledForeground(KiteHUDPalette::Fade(Ink, 0.5f));
		Style.SetNormalPadding(FMargin(14.0f, 4.0f));
		Style.SetPressedPadding(FMargin(14.0f, 4.0f));
		return Style;
	};
	static const FButtonStyle Styles[] = {
		Make(EKiteButtonKind::Primary),
		Make(EKiteButtonKind::Secondary),
		Make(EKiteButtonKind::Quiet),
		Make(EKiteButtonKind::Danger),
	};
	return Styles[FMath::Clamp(static_cast<int32>(Kind), 0, static_cast<int32>(UE_ARRAY_COUNT(Styles)) - 1)];
}

const FComboBoxStyle& KiteSurfMenuStyle::GetComboBoxStyle()
{
	static const FComboBoxStyle Style = []()
	{
		FComboBoxStyle Combo = FCoreStyle::Get().GetWidgetStyle<FComboBoxStyle>("ComboBox");
		// A drop-down is not animated, so its colours are in its brushes.
		FButtonStyle Button = Combo.ComboButtonStyle.ButtonStyle;
		Button.SetNormal(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.13f), 12.0f));
		Button.SetHovered(FSlateRoundedBoxBrush(KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.32f), 12.0f));
		Button.SetPressed(FSlateRoundedBoxBrush(KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.45f), 12.0f));
		Button.SetNormalForeground(KiteHUDPalette::Ink);
		Button.SetHoveredForeground(KiteHUDPalette::Ink);
		Button.SetPressedForeground(KiteHUDPalette::Ink);
		Combo.ComboButtonStyle.ButtonStyle = Button;
		Combo.ComboButtonStyle.MenuBorderBrush = FSlateRoundedBoxBrush(FLinearColor(0.03f, 0.07f, 0.13f, 0.97f), 12.0f);
		Combo.ComboButtonStyle.MenuBorderPadding = FMargin(4.0f, 6.0f);
		return Combo;
	}();
	return Style;
}

const FSliderStyle& KiteSurfMenuStyle::GetSliderStyle(bool bTouch)
{
	auto Make = [](bool bForTouch)
	{
		FSliderStyle Slider = FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
		const FSlateRoundedBoxBrush Track(KiteHUDPalette::Track);
		Slider.SetNormalBarImage(Track);
		Slider.SetHoveredBarImage(FSlateRoundedBoxBrush(KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.45f)));
		Slider.SetDisabledBarImage(Track);
		// A square box rounded to half its height is a circle.
		const FVector2D Thumb = bForTouch ? FVector2D(34.0f, 34.0f) : FVector2D(18.0f, 18.0f);
		Slider.SetNormalThumbImage(FSlateRoundedBoxBrush(KiteHUDPalette::Ink, Thumb));
		Slider.SetHoveredThumbImage(FSlateRoundedBoxBrush(FLinearColor::White, Thumb));
		Slider.SetDisabledThumbImage(FSlateRoundedBoxBrush(KiteHUDPalette::Fade(KiteHUDPalette::Ink, 0.4f), Thumb));
		Slider.SetBarThickness(bForTouch ? 8.0f : 6.0f);
		return Slider;
	};
	static const FSliderStyle Desktop = Make(false);
	static const FSliderStyle Touch = Make(true);
	return bTouch ? Touch : Desktop;
}

void KiteSurfMenuStyle::StyleButton(const TSharedPtr<SButton>& Button, EKiteButtonKind Kind)
{
	using namespace KiteSurfMenuStylePrivate;
	if (!Button.IsValid() || Button->GetMetaData<FKiteButtonMeta>().IsValid())
	{
		return;
	}
	Button->SetButtonStyle(&GetButtonStyle(Kind));
	Button->SetBorderBackgroundColor(GetButtonFill(Kind, 0.0f));
	Button->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	const TSharedRef<FKiteButtonMeta> Meta = MakeShared<FKiteButtonMeta>(Kind);
	Button->AddMetadata(Meta);
	const TWeakPtr<SButton> WeakButton = Button;
	Button->RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([WeakButton, Meta](double, float DeltaSeconds)
	{
		const TSharedPtr<SButton> Pinned = WeakButton.Pin();
		if (!Pinned.IsValid())
		{
			return EActiveTimerReturnType::Stop;
		}
		const bool bHovered = Pinned->IsHovered() && Pinned->IsEnabled();
		const bool bPressed = Pinned->IsPressed();
		if (Meta->bApplied && Meta->Motion.IsSettled(bHovered, bPressed))
		{
			return EActiveTimerReturnType::Continue;
		}
		Meta->Motion.Step(FMath::Min(DeltaSeconds, 0.1f), bHovered, bPressed);
		Pinned->SetRenderTransform(FSlateRenderTransform(Meta->Motion.GetScale()));
		Pinned->SetBorderBackgroundColor(GetButtonFill(Meta->Kind, Meta->Motion.GetHighlight()));
		Meta->bApplied = true;
		return EActiveTimerReturnType::Continue;
	}));
}

bool KiteSurfMenuStyle::SetButtonSelected(const TSharedPtr<SButton>& Button, bool bSelected)
{
	using namespace KiteSurfMenuStylePrivate;
	const TSharedPtr<FKiteButtonMeta> Meta = Button.IsValid() ? Button->GetMetaData<FKiteButtonMeta>() : nullptr;
	if (!Meta.IsValid())
	{
		return false;
	}
	Meta->Motion.bSelected = bSelected;
	return true;
}

TOptional<EKiteButtonKind> KiteSurfMenuStyle::GetButtonKind(const TSharedPtr<SWidget>& Widget)
{
	using namespace KiteSurfMenuStylePrivate;
	const TSharedPtr<FKiteButtonMeta> Meta = Widget.IsValid() ? Widget->GetMetaData<FKiteButtonMeta>() : nullptr;
	return Meta.IsValid() ? TOptional<EKiteButtonKind>(Meta->Kind) : TOptional<EKiteButtonKind>();
}

TSharedRef<SWidget> KiteSurfMenuStyle::MakeIcon(EKiteMenuIcon Icon, float Size, TAttribute<FSlateColor> Color)
{
	return SNew(KiteSurfMenuStylePrivate::SKiteMenuIcon)
		.Icon(Icon)
		.Size(Size)
		.Color(Color);
}

TSharedRef<SWidget> KiteSurfMenuStyle::MakeButtonContent(TAttribute<FText> Label, EKiteMenuIcon Icon, int32 FontSize)
{
	const TSharedRef<STextBlock> Text = SNew(STextBlock)
		.Text(Label)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", FontSize));
	if (Icon == EKiteMenuIcon::None)
	{
		return Text;
	}
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, FontSize * 0.55f, 0.0f)
		[
			MakeIcon(Icon, FontSize * 1.25f)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			Text
		];
}

TSharedRef<SWidget> KiteSurfMenuStyle::MakeButton(TSharedPtr<SButton>& OutButton, EKiteButtonKind Kind, TAttribute<FText> Label, EKiteMenuIcon Icon, int32 FontSize, float MinHeight, TFunction<void()> OnClicked)
{
	const TSharedRef<SWidget> Result = SNew(SBox)
		.MinDesiredHeight(MinHeight)
		[
			SAssignNew(OutButton, SButton)
			.IsFocusable(false)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.OnClicked_Lambda([OnClicked]()
			{
				if (OnClicked)
				{
					OnClicked();
				}
				return FReply::Handled();
			})
			[
				SNew(SBox)
				.Padding(FMargin(6.0f, 6.0f))
				[
					MakeButtonContent(Label, Icon, FontSize)
				]
			]
		];
	StyleButton(OutButton, Kind);
	return Result;
}

TSharedRef<SWidget> KiteSurfMenuStyle::MakeTitle(TAttribute<FText> Text, int32 FontSize)
{
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FontSize);
	Font.LetterSpacing = 40;
	return SNew(STextBlock)
		.Text(Text)
		.Font(Font)
		.ColorAndOpacity(KiteHUDPalette::Gold)
		.ShadowOffset(FVector2D(0.0f, FMath::Max(2.0f, FontSize * 0.08f)))
		.ShadowColorAndOpacity(FLinearColor(0.0f, 0.03f, 0.08f, 0.55f));
}

TSharedRef<SWidget> KiteSurfMenuStyle::MakeChip(TAttribute<FText> Text, int32 FontSize, const FLinearColor& Ink, const FLinearColor& Fill)
{
	return SNew(SBorder)
		.BorderImage(GetPillBrush())
		.BorderBackgroundColor(Fill)
		.Padding(FMargin(FontSize * 0.9f, FontSize * 0.25f))
		[
			SNew(STextBlock)
			.Text(Text)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", FontSize))
			.ColorAndOpacity(Ink)
		];
}

TSharedRef<SWidget> KiteSurfMenuStyle::MakeScreenIntro(const TSharedRef<SWidget>& Content)
{
	return SNew(KiteSurfMenuStylePrivate::SKiteScreenIntro)
		[
			Content
		];
}

float KiteSurfMenuStyle::ScreenIntroAlpha(float AgeSeconds)
{
	const float T = FMath::Clamp(AgeSeconds / IntroSeconds, 0.0f, 1.0f);
	return T * T * (3.0f - 2.0f * T);
}

float KiteSurfMenuStyle::ScreenIntroOffset(float AgeSeconds)
{
	// Ease out (cubic): quick at first, settling into place.
	const float T = FMath::Clamp(AgeSeconds / IntroSeconds, 0.0f, 1.0f);
	const float Remaining = 1.0f - T;
	return IntroSlide * Remaining * Remaining * Remaining;
}

TArray<TArray<FVector2D>> KiteSurfMenuStyle::GetIconStrokes(EKiteMenuIcon Icon)
{
	using KiteSurfMenuStylePrivate::Arc;
	using FStroke = TArray<FVector2D>;
	switch (Icon)
	{
	case EKiteMenuIcon::Back:
	case EKiteMenuIcon::Left:
		return { FStroke{ FVector2D(0.66, 0.12), FVector2D(0.30, 0.5), FVector2D(0.66, 0.88) } };
	case EKiteMenuIcon::Right:
		return { FStroke{ FVector2D(0.34, 0.12), FVector2D(0.70, 0.5), FVector2D(0.34, 0.88) } };
	case EKiteMenuIcon::Play:
		return { FStroke{ FVector2D(0.28, 0.14), FVector2D(0.84, 0.5), FVector2D(0.28, 0.86), FVector2D(0.28, 0.14) } };
	case EKiteMenuIcon::Close:
		return { FStroke{ FVector2D(0.18, 0.18), FVector2D(0.82, 0.82) }, FStroke{ FVector2D(0.82, 0.18), FVector2D(0.18, 0.82) } };
	case EKiteMenuIcon::Check:
		return { FStroke{ FVector2D(0.12, 0.52), FVector2D(0.40, 0.80), FVector2D(0.88, 0.22) } };
	case EKiteMenuIcon::Settings:
		// Three sliders, each with its knob.
		return {
			FStroke{ FVector2D(0.06, 0.20), FVector2D(0.94, 0.20) }, FStroke{ FVector2D(0.30, 0.06), FVector2D(0.30, 0.34) },
			FStroke{ FVector2D(0.06, 0.50), FVector2D(0.94, 0.50) }, FStroke{ FVector2D(0.68, 0.36), FVector2D(0.68, 0.64) },
			FStroke{ FVector2D(0.06, 0.80), FVector2D(0.94, 0.80) }, FStroke{ FVector2D(0.44, 0.66), FVector2D(0.44, 0.94) },
		};
	case EKiteMenuIcon::School:
		// An open book.
		return {
			FStroke{ FVector2D(0.50, 0.24), FVector2D(0.28, 0.14), FVector2D(0.04, 0.18), FVector2D(0.04, 0.80), FVector2D(0.28, 0.76), FVector2D(0.50, 0.88) },
			FStroke{ FVector2D(0.50, 0.24), FVector2D(0.72, 0.14), FVector2D(0.96, 0.18), FVector2D(0.96, 0.80), FVector2D(0.72, 0.76), FVector2D(0.50, 0.88) },
			FStroke{ FVector2D(0.50, 0.24), FVector2D(0.50, 0.88) },
		};
	case EKiteMenuIcon::Help:
		// "i" in a ring.
		return { Arc(FVector2D(0.5, 0.5), 0.46f, 0.46f, 0.0f, 360.0f, 28), FStroke{ FVector2D(0.5, 0.44), FVector2D(0.5, 0.74) }, FStroke{ FVector2D(0.5, 0.26), FVector2D(0.5, 0.29) } };
	case EKiteMenuIcon::Quit:
		return { Arc(FVector2D(0.5, 0.54), 0.40f, 0.40f, 35.0f, 325.0f, 24), FStroke{ FVector2D(0.5, 0.06), FVector2D(0.5, 0.48) } };
	case EKiteMenuIcon::Restart:
	{
		const FStroke Circle = Arc(FVector2D(0.5, 0.52), 0.38f, 0.38f, 60.0f, 350.0f, 24);
		const FVector2D Tip = Circle.Last();
		return { Circle, FStroke{ Tip + FVector2D(-0.20, -0.04), Tip, Tip + FVector2D(0.02, 0.20) } };
	}
	case EKiteMenuIcon::Home:
		return { FStroke{ FVector2D(0.06, 0.50), FVector2D(0.50, 0.10), FVector2D(0.94, 0.50) }, FStroke{ FVector2D(0.20, 0.40), FVector2D(0.20, 0.90), FVector2D(0.80, 0.90), FVector2D(0.80, 0.40) } };
	case EKiteMenuIcon::Kite:
	{
		// A canopy and its lines down to the bar.
		const FStroke Canopy = Arc(FVector2D(0.5, 0.50), 0.46f, 0.40f, -80.0f, 80.0f, 16);
		const FVector2D LeftTip = Canopy[0];
		const FVector2D RightTip = Canopy.Last();
		return { Canopy, FStroke{ LeftTip, FVector2D(0.40, 0.92) }, FStroke{ RightTip, FVector2D(0.60, 0.92) }, FStroke{ FVector2D(0.30, 0.92), FVector2D(0.70, 0.92) } };
	}
	case EKiteMenuIcon::Timer:
		return { Arc(FVector2D(0.5, 0.58), 0.38f, 0.38f, 0.0f, 360.0f, 28), FStroke{ FVector2D(0.5, 0.58), FVector2D(0.5, 0.36) }, FStroke{ FVector2D(0.36, 0.06), FVector2D(0.64, 0.06) }, FStroke{ FVector2D(0.5, 0.06), FVector2D(0.5, 0.20) } };
	case EKiteMenuIcon::Trophy:
		return {
			FStroke{ FVector2D(0.24, 0.10), FVector2D(0.76, 0.10), FVector2D(0.72, 0.42), FVector2D(0.50, 0.58), FVector2D(0.28, 0.42), FVector2D(0.24, 0.10) },
			FStroke{ FVector2D(0.24, 0.18), FVector2D(0.06, 0.20), FVector2D(0.12, 0.38), FVector2D(0.28, 0.42) },
			FStroke{ FVector2D(0.76, 0.18), FVector2D(0.94, 0.20), FVector2D(0.88, 0.38), FVector2D(0.72, 0.42) },
			FStroke{ FVector2D(0.50, 0.58), FVector2D(0.50, 0.76) },
			FStroke{ FVector2D(0.28, 0.90), FVector2D(0.72, 0.90) },
		};
	case EKiteMenuIcon::None:
	default:
		return {};
	}
}
