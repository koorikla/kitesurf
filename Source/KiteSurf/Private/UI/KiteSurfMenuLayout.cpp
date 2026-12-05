#include "UI/KiteSurfMenuLayout.h"
#include "KiteSurf.h"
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
#include "UI/KiteSurfMenuStyle.h"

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

	TAutoConsoleVariable<float> CVarMenuHeightPoints(
		TEXT("kitesurf.UI.HeightPoints"),
		0.0f,
		TEXT("Pretends the screen is this many Apple points tall (an iPhone 17 Pro in landscape is 402, an iPad Air 11 inch 820), to see a device's menu sizes on a desktop. 0 uses the platform's."),
		ECVF_Default);

	/** A screen set by SetInputOverride, used instead of the real one. */
	TOptional<FKiteMenuLayoutInput> InputOverride;
	uint32 OverrideSerial = 0;

	/** The last GetCurrent, kept for the frame: the menus ask several times a frame. */
	uint64 CachedFrame = MAX_uint64;
	int32 CachedSwitches = INDEX_NONE;
	FKiteMenuLayout CachedLayout;
	/** The layout last written to the log, so a device's numbers can be read from its log once per change. */
	FString LoggedLayout;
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

float KiteSurfMenuLayout::HeightPointsFromDensity(float HeightPixels, int32 ReportedDensity, int32 DeviceDensity)
{
	if (HeightPixels <= 0.0f || ReportedDensity <= 0)
	{
		return 0.0f;
	}
	if (DeviceDensity > 0)
	{
		// The engine reported the screen's own density divided by the view's content scale factor
		// (pixels per point), so their ratio is that factor.
		const float PixelsPerPoint = static_cast<float>(DeviceDensity) / static_cast<float>(ReportedDensity);
		return HeightPixels / FMath::Max(PixelsPerPoint, 0.01f);
	}
	// No density for the device: the engine reported 163 per inch times the content scale factor.
	return HeightPixels * PointsPerInch / static_cast<float>(ReportedDensity);
}

void KiteSurfMenuLayout::SetInputOverride(const TOptional<FKiteMenuLayoutInput>& Input)
{
	InputOverride = Input;
	++OverrideSerial;
}

bool KiteSurfMenuLayout::IsTouchUI()
{
	if (InputOverride.IsSet())
	{
		return InputOverride->bTouch;
	}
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
	if (InputOverride.IsSet())
	{
		return InputOverride.GetValue();
	}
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
	// The screen's height in points, from the density the engine reports (HeightPointsFromDensity
	// says why that is not simply pixels per inch on iOS).
	int32 Density = 0;
	if (FPlatformApplicationMisc::ComputePhysicalScreenDensity(Density) != EScreenPhysicalAccuracy::Unknown && Density > 0)
	{
		int32 DeviceDensity = 0;
#if PLATFORM_IOS
		if (const IConsoleVariable* DeviceDensityVar = IConsoleManager::Get().FindConsoleVariable(TEXT("ios.PhysicalScreenDensity")))
		{
			DeviceDensity = DeviceDensityVar->GetInt();
		}
#endif
		Input.ViewportHeightPoints = HeightPointsFromDensity(static_cast<float>(Input.ViewportPixels.Y), Density, DeviceDensity);
	}
#endif

	if (const float PretendPoints = CVarMenuHeightPoints.GetValueOnGameThread(); PretendPoints > 0.0f)
	{
		Input.ViewportHeightPoints = PretendPoints;
	}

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
	const int32 Switches = (IsTouchUI() ? 1 : 0) + 2 * CVarMenuFormFactor.GetValueOnGameThread() + 16 * static_cast<int32>(OverrideSerial);
	if (CachedFrame != GFrameCounter || CachedSwitches != Switches)
	{
		const FKiteMenuLayoutInput Input = GatherInput();
		CachedLayout = Compute(Input);
		CachedFrame = GFrameCounter;
		CachedSwitches = Switches;

		// Once per change, so a device's log says what its menus were sized from.
		if (!InputOverride.IsSet())
		{
			const FKiteMenuLayout& L = CachedLayout;
			FString Line = FString::Printf(TEXT("Menu layout: viewport %.0fx%.0f px, DPI scale %.3f, %s, %.0f pt tall (%s), content scale %.3f, target %.1f units = %.1f pt, safe insets px L%.0f T%.0f R%.0f B%.0f, padding L%.0f T%.0f R%.0f B%.0f, content %.0fx%.0f units"),
				Input.ViewportPixels.X, Input.ViewportPixels.Y, Input.DPIScale,
				L.FormFactor == EKiteMenuFormFactor::Phone ? TEXT("phone") : L.FormFactor == EKiteMenuFormFactor::Tablet ? TEXT("tablet") : TEXT("desktop"),
				Input.ViewportHeightPoints, Input.ViewportHeightPoints > 0.0f ? TEXT("measured") : TEXT("nominal"),
				L.ContentScale, L.MinTarget, L.LocalToPoints(L.MinTarget),
				Input.SafeInsetPixels.Left, Input.SafeInsetPixels.Top, Input.SafeInsetPixels.Right, Input.SafeInsetPixels.Bottom,
				L.Padding.Left, L.Padding.Top, L.Padding.Right, L.Padding.Bottom, L.ContentSize.X, L.ContentSize.Y);
			if (Line != LoggedLayout)
			{
				UE_LOG(LogKiteSurf, Log, TEXT("%s"), *Line);
				LoggedLayout = MoveTemp(Line);
			}
		}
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

int32 KiteSurfMenuLayout::ColumnsThatFit(int32 Wanted, float ColumnWidth, float Gap, float AvailableWidth)
{
	const int32 Fit = FMath::FloorToInt((AvailableWidth + Gap) / FMath::Max(ColumnWidth + Gap, 1.0f));
	return FMath::Clamp(Wanted, 1, FMath::Max(Fit, 1));
}

bool KiteSurfMenuLayout::SettingsUseTwoColumns(const FKiteMenuLayout& Layout)
{
	// Two columns of a 170-unit label and a control a thumb can work need about 500 units each.
	return Layout.IsShort() && Layout.ContentSize.X >= 1000.0;
}

TSharedRef<SWidget> KiteSurfMenuLayout::WrapScreen(const TSharedRef<SWidget>& Content)
{
	return SNew(SDPIScaler)
		.DPIScale_Lambda([]() { return GetCurrent().ContentScale; })
		[
			SNew(SBox)
			.Padding_Lambda([]() { return GetCurrent().Padding; })
			[
				// Each screen fades and slides into place as it opens.
				KiteSurfMenuStyle::MakeScreenIntro(Content)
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
	// The list is not made yet when its own event is bound: the event finds it through this.
	const TSharedRef<TWeakPtr<SScrollBox>> Self = MakeShared<TWeakPtr<SScrollBox>>();
	const TSharedRef<SScrollBox> ScrollBox = SNew(SScrollBox)
		.Orientation(Orient_Vertical)
		.ScrollBarAlwaysVisible(false)
		.ScrollBarThickness(FVector2D(bTouch ? 6.0f : 9.0f, bTouch ? 6.0f : 9.0f))
		.AllowOverscroll(bTouch ? EAllowOverscroll::Yes : EAllowOverscroll::No)
		.ConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible)
		.AnimateWheelScrolling(true)
		.OnUserScrolled_Lambda([Self, bTouch](float)
		{
			// The finger that began on a button (ButtonsTapNotDrag) is now dragging the list: the
			// button is told nothing more, and would stay drawn pressed.
			const TSharedPtr<SScrollBox> Pinned = Self->Pin();
			if (bTouch && Pinned.IsValid())
			{
				ReleasePressedButtons(Pinned.ToSharedRef());
			}
		});
	*Self = ScrollBox;
	return ScrollBox;
}

void KiteSurfMenuLayout::ReleasePressedButtons(const TSharedRef<SWidget>& ListContent)
{
	static const FName ButtonType(TEXT("SButton"));
	if (ListContent->GetType() == ButtonType)
	{
		const TSharedRef<SButton> Button = StaticCastSharedRef<SButton>(ListContent);
		if (Button->IsPressed())
		{
			Button->OnMouseCaptureLost(FCaptureLostEvent()); // lets go without a click
		}
	}
	FChildren* Children = ListContent->GetAllChildren();
	for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
	{
		ReleasePressedButtons(Children->GetChildAt(Index));
	}
}

void KiteSurfMenuLayout::ButtonsTapNotDrag(const TSharedRef<SWidget>& ListContent)
{
	static const FName ButtonType(TEXT("SButton"));
	if (ListContent->GetType() == ButtonType)
	{
		StaticCastSharedRef<SButton>(ListContent)->SetTouchMethod(EButtonTouchMethod::PreciseTap);
	}
	// All children, shown or not: a row hidden now may be shown later.
	FChildren* Children = ListContent->GetAllChildren();
	for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
	{
		ButtonsTapNotDrag(Children->GetChildAt(Index));
	}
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
	return &KiteSurfMenuStyle::GetSliderStyle(true);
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
			.MinDesiredWidth(FMath::Max(Layout.MinTarget * 2.0f, 110.0f))
			[
				KiteSurfMenuStyle::MakeButton(OutBackButton, EKiteButtonKind::Quiet, LOCTEXT("Back", "BACK"), EKiteMenuIcon::Back, 16, Layout.MinTarget, MoveTemp(OnBack))
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		.Padding(18.0f, 0.0f, 0.0f, 0.0f)
		[
			KiteSurfMenuStyle::MakeTitle(Title, 26)
		];
}

#undef LOCTEXT_NAMESPACE
