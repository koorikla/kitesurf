#include "UI/KiteSurfMenuLayout.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"

#define LOCTEXT_NAMESPACE "KiteSurfMenuLayout"

namespace KiteSurfMenuLayoutPrivate
{
	TAutoConsoleVariable<int32> CVarMenuTouch(
		TEXT("kitesurf.UI.Touch"),
		-1,
		TEXT("Lays the menus out for touch: -1 chooses (iOS, Android, or the input setting bUseMouseForTouch), 0 never, 1 always. Menus opened after the change use it."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarMenuFormFactor(
		TEXT("kitesurf.UI.FormFactor"),
		0,
		TEXT("Forces the menu form factor: 0 chooses by touch and screen shape, 1 desktop, 2 tablet, 3 phone."),
		ECVF_Default);

	TAutoConsoleVariable<FString> CVarMenuSafeInsets(
		TEXT("kitesurf.UI.SafeInsets"),
		TEXT(""),
		TEXT("Pretends the screen has unsafe edges, in Apple points: \"left top right bottom\", spaces or commas (an iPhone 17 Pro in landscape is \"62 0 62 21\"). Empty uses the platform's."),
		ECVF_Default);

	/** The last GetCurrent, kept for the frame: the menus ask several times a frame. */
	uint64 CachedFrame = MAX_uint64;
	int32 CachedSwitches = INDEX_NONE;
	FKiteMenuLayout CachedLayout;
}

using namespace KiteSurfMenuLayoutPrivate;

EKiteMenuFormFactor KiteSurfMenuLayout::ChooseFormFactor(const FVector2D& ViewportPixels, bool bTouch)
{
	if (!bTouch)
	{
		return EKiteMenuFormFactor::Desktop;
	}
	const double Short = FMath::Max(FMath::Min(ViewportPixels.X, ViewportPixels.Y), 1.0);
	const double Long = FMath::Max(ViewportPixels.X, ViewportPixels.Y);
	return Long / Short >= PhoneMinAspect ? EKiteMenuFormFactor::Phone : EKiteMenuFormFactor::Tablet;
}

FKiteMenuLayout KiteSurfMenuLayout::Compute(const FKiteMenuLayoutInput& Input)
{
	FKiteMenuLayout Layout;
	Layout.bTouch = Input.bTouch;
	Layout.FormFactor = Input.ForcedFormFactor.IsSet() ? Input.ForcedFormFactor.GetValue() : ChooseFormFactor(Input.ViewportPixels, Input.bTouch);

	const float DPIScale = FMath::Max(Input.DPIScale, 0.05f);
	const FVector2D SlateSize = Input.ViewportPixels / DPIScale;

	float Gutter = DesktopGutter;
	if (Layout.FormFactor != EKiteMenuFormFactor::Desktop || Layout.bTouch)
	{
		// Scale from the screen's physical size: one local unit is PointsPerLocalUnit points, but
		// never smaller than on a desktop (a big iPad keeps the desktop's sizes).
		const float HeightPoints = Input.ViewportHeightPoints > 0.0f ? Input.ViewportHeightPoints
			: (Layout.FormFactor == EKiteMenuFormFactor::Phone ? NominalPhoneHeightPoints : NominalTabletHeightPoints);
		Layout.UnitsPerPoint = static_cast<float>(SlateSize.Y) / FMath::Max(HeightPoints, 1.0f);
		Layout.ContentScale = FMath::Clamp(Layout.UnitsPerPoint * PointsPerLocalUnit, 1.0f, 3.0f);
		Layout.MinTarget = TouchTargetPoints * Layout.UnitsPerPoint / Layout.ContentScale;
		Gutter = TouchGutterPoints * Layout.UnitsPerPoint / Layout.ContentScale;
	}

	// Keep clear of the system's edges (the island or notch side, the home indicator), and at
	// least a margin from every edge.
	const float ToLocal = 1.0f / (DPIScale * Layout.ContentScale);
	Layout.Padding = FMargin(
		FMath::Max(Input.SafeInsetPixels.Left * ToLocal, Gutter),
		FMath::Max(Input.SafeInsetPixels.Top * ToLocal, Gutter),
		FMath::Max(Input.SafeInsetPixels.Right * ToLocal, Gutter),
		FMath::Max(Input.SafeInsetPixels.Bottom * ToLocal, Gutter));

	const FVector2D LocalSize = SlateSize / Layout.ContentScale;
	Layout.ContentSize = FVector2D(
		FMath::Max(LocalSize.X - Layout.Padding.Left - Layout.Padding.Right, 0.0),
		FMath::Max(LocalSize.Y - Layout.Padding.Top - Layout.Padding.Bottom, 0.0));
	return Layout;
}

bool KiteSurfMenuLayout::IsTouchUI()
{
	const int32 Forced = CVarMenuTouch.GetValueOnGameThread();
	if (Forced >= 0)
	{
		return Forced > 0;
	}
#if PLATFORM_IOS || PLATFORM_ANDROID
	return true;
#else
	const UInputSettings* InputSettings = GetDefault<UInputSettings>();
	return InputSettings && InputSettings->bUseMouseForTouch;
#endif
}

FKiteMenuLayoutInput KiteSurfMenuLayout::GatherInput()
{
	FKiteMenuLayoutInput Input;
	Input.bTouch = IsTouchUI();

	FVector2D Size = FVector2D::ZeroVector;
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(Size);
	}
	if (Size.X > 1.0 && Size.Y > 1.0)
	{
		Input.ViewportPixels = Size;
	}
	if (const UUserInterfaceSettings* UISettings = GetDefault<UUserInterfaceSettings>())
	{
		Input.DPIScale = UISettings->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(Input.ViewportPixels.X), FMath::RoundToInt(Input.ViewportPixels.Y)));
	}

	switch (CVarMenuFormFactor.GetValueOnGameThread())
	{
	case 1: Input.ForcedFormFactor = EKiteMenuFormFactor::Desktop; break;
	case 2: Input.ForcedFormFactor = EKiteMenuFormFactor::Tablet; break;
	case 3: Input.ForcedFormFactor = EKiteMenuFormFactor::Phone; break;
	default: break;
	}

#if PLATFORM_IOS || PLATFORM_ANDROID
	// The screen's real size: its density is in pixels of the render surface per inch, and a
	// point is 1/163 inch.
	int32 Density = 0;
	if (FPlatformApplicationMisc::ComputePhysicalScreenDensity(Density) != EScreenPhysicalAccuracy::Unknown && Density > 0)
	{
		Input.ViewportHeightPoints = static_cast<float>(Input.ViewportPixels.Y) * 163.0f / static_cast<float>(Density);
	}
#endif

	// The safe area the platform reports (on iOS the notch or island and the home indicator). A
	// desktop window has none of its own (kitesurf.UI.SafeInsets pretends one).
#if PLATFORM_IOS || PLATFORM_ANDROID
	if (FSlateApplication::IsInitialized())
	{
		// The insets are in display pixels; the viewport fills the display on a phone, and is
		// scaled from it if the render surface is smaller (r.MobileContentScaleFactor).
		const FDisplayMetrics& Metrics = FSlateApplication::Get().GetCachedDisplayMetricsByRef();
		if (Metrics.PrimaryDisplayWidth > 0 && Metrics.PrimaryDisplayHeight > 0)
		{
			const float ScaleX = static_cast<float>(Input.ViewportPixels.X) / static_cast<float>(Metrics.PrimaryDisplayWidth);
			const float ScaleY = static_cast<float>(Input.ViewportPixels.Y) / static_cast<float>(Metrics.PrimaryDisplayHeight);
			const FVector4 Padding = Metrics.TitleSafePaddingSize;
			Input.SafeInsetPixels = FMargin(Padding.X * ScaleX, Padding.Y * ScaleY, Padding.Z * ScaleX, Padding.W * ScaleY);
		}
	}
#endif

	// Pretend edges, to see a phone's safe area on a desktop.
	TArray<FString> Parts;
	CVarMenuSafeInsets.GetValueOnGameThread().Replace(TEXT(","), TEXT(" ")).ParseIntoArrayWS(Parts);
	if (Parts.Num() == 4)
	{
		const EKiteMenuFormFactor FormFactor = Input.ForcedFormFactor.IsSet() ? Input.ForcedFormFactor.GetValue() : ChooseFormFactor(Input.ViewportPixels, Input.bTouch);
		const float HeightPoints = Input.ViewportHeightPoints > 0.0f ? Input.ViewportHeightPoints
			: (FormFactor == EKiteMenuFormFactor::Tablet ? NominalTabletHeightPoints : NominalPhoneHeightPoints);
		const float PixelsPerPoint = static_cast<float>(Input.ViewportPixels.Y) / HeightPoints;
		Input.SafeInsetPixels = FMargin(
			FCString::Atof(*Parts[0]) * PixelsPerPoint,
			FCString::Atof(*Parts[1]) * PixelsPerPoint,
			FCString::Atof(*Parts[2]) * PixelsPerPoint,
			FCString::Atof(*Parts[3]) * PixelsPerPoint);
	}
	return Input;
}

FKiteMenuLayout KiteSurfMenuLayout::GetCurrent()
{
	// Also recomputed when a switch changes, so a test or a console command sees it at once.
	const int32 Switches = (IsTouchUI() ? 1 : 0) + 2 * CVarMenuFormFactor.GetValueOnGameThread();
	if (CachedFrame != GFrameCounter || CachedSwitches != Switches)
	{
		CachedLayout = Compute(GatherInput());
		CachedFrame = GFrameCounter;
		CachedSwitches = Switches;
	}
	return CachedLayout;
}

bool KiteSurfMenuLayout::PlatformAllowsQuit(bool bIsIOS)
{
	return !bIsIOS;
}

bool KiteSurfMenuLayout::ShouldShowQuit()
{
	return PlatformAllowsQuit(PLATFORM_IOS != 0);
}

bool KiteSurfMenuLayout::ShowsDisplaySettings()
{
#if PLATFORM_IOS || PLATFORM_ANDROID
	return false;
#else
	return true;
#endif
}

FText KiteSurfMenuLayout::GetStartPrompt(bool bTouch, bool bGamepadAttached)
{
	if (bTouch)
	{
		return LOCTEXT("TapToStart", "Tap to start");
	}
	return bGamepadAttached ? LOCTEXT("PressKeyOrButton", "Press any key or button") : LOCTEXT("PressKey", "Press any key");
}

FText KiteSurfMenuLayout::GetStartPrompt()
{
	const bool bGamepad = FSlateApplication::IsInitialized() && FSlateApplication::Get().IsGamepadAttached();
	return GetStartPrompt(IsTouchUI(), bGamepad);
}

int32 KiteSurfMenuLayout::ColumnsToFit(int32 Items, float ItemHeight, float AvailableHeight)
{
	if (Items <= 0)
	{
		return 1;
	}
	const int32 RowsThatFit = FMath::Max(1, FMath::FloorToInt(AvailableHeight / FMath::Max(ItemHeight, 1.0f)));
	return FMath::Max(1, FMath::DivideAndRoundUp(Items, RowsThatFit));
}

TSharedRef<SWidget> KiteSurfMenuLayout::WrapScreen(const TSharedRef<SWidget>& Content)
{
	return SNew(SDPIScaler)
		.DPIScale_Lambda([]() { return GetCurrent().ContentScale; })
		[
			SNew(SBox)
			.Padding_Lambda([]() { return GetCurrent().Padding; })
			[
				Content
			]
		];
}

TSharedRef<SWidget> KiteSurfMenuLayout::WrapScreen(const FKiteMenuLayout& Layout, const TSharedRef<SWidget>& Content)
{
	return SNew(SDPIScaler)
		.DPIScale(Layout.ContentScale)
		[
			SNew(SBox)
			.Padding(Layout.Padding)
			[
				Content
			]
		];
}

TSharedRef<SScrollBox> KiteSurfMenuLayout::MakeScrollBox()
{
	const bool bTouch = IsTouchUI();
	return SNew(SScrollBox)
		.Orientation(Orient_Vertical)
		.ScrollBarAlwaysVisible(false)
		.ScrollBarThickness(FVector2D(bTouch ? 6.0f : 9.0f, bTouch ? 6.0f : 9.0f))
		.AllowOverscroll(bTouch ? EAllowOverscroll::Yes : EAllowOverscroll::No)
		.ConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible)
		.AnimateWheelScrolling(true);
}

void KiteSurfMenuLayout::PadToTarget(const FKiteMenuLayout& Layout, const TSharedPtr<SButton>& Button, float ContentHeight)
{
	if (!Layout.bTouch || !Button.IsValid())
	{
		return;
	}
	// The button's own frame adds a few units round the padding.
	const float Vertical = FMath::Max(3.0f, (Layout.MinTarget - ContentHeight - 4.0f) * 0.5f);
	Button->SetContentPadding(FMargin(10.0f, Vertical));
}

const FSliderStyle* KiteSurfMenuLayout::GetTouchSliderStyle()
{
	static FSliderStyle Style = []()
	{
		FSliderStyle Touch = FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
		const FVector2D Thumb(34.0f, 34.0f);
		Touch.NormalThumbImage.ImageSize = Thumb;
		Touch.HoveredThumbImage.ImageSize = Thumb;
		Touch.DisabledThumbImage.ImageSize = Thumb;
		Touch.BarThickness = 6.0f;
		return Touch;
	}();
	return &Style;
}

TSharedRef<SWidget> KiteSurfMenuLayout::AtLeastTarget(const FKiteMenuLayout& Layout, const TSharedRef<SWidget>& Control)
{
	return SNew(SBox)
		.MinDesiredHeight(Layout.MinTarget)
		.MinDesiredWidth(Layout.MinTarget)
		[
			Control
		];
}

TSharedRef<SWidget> KiteSurfMenuLayout::MakeHeader(const FKiteMenuLayout& Layout, const FText& Title, TSharedPtr<SButton>& OutBackButton, TFunction<void()> OnBack)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.MinDesiredHeight(Layout.MinTarget)
			.MinDesiredWidth(FMath::Max(Layout.MinTarget * 2.0f, 110.0f))
			[
				SAssignNew(OutBackButton, SButton)
				.IsFocusable(false)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.OnClicked_Lambda([OnBack]()
				{
					OnBack();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(LOCTEXT("Back", "BACK"))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
					.Margin(FMargin(12.0f, 4.0f))
				]
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		.Padding(18.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(Title)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
			.ColorAndOpacity(FLinearColor(1.0f, 0.85f, 0.2f))
		];
}

#undef LOCTEXT_NAMESPACE
