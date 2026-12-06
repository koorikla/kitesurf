#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfCareerMapWidget.h"
#include "UI/KiteSurfControlsWidget.h"
#include "UI/KiteSurfShackWidget.h"
#include "UI/KiteSurfGearWidget.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "UI/KiteSurfSchoolWidget.h"
#include "UI/KiteSurfSettingsWidget.h"
#include "Blueprint/UserWidget.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Children.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * The menus laid out as Slate lays them out on a device, without a window: each screen is built
 * for a pretend device (KiteSurfMenuLayout::SetInputOverride), given that device's size, and its
 * widgets arranged. What is checked is where every control ended up.
 */
namespace KiteSurfMenuFitTests
{
	struct FScreen
	{
		const TCHAR* Name;
		double Width;
		double Height;
		bool bTouch;
		/** The viewport's height in points; 0 is unknown (a desktop, or a nominal device). */
		float HeightPoints;
		/** Unsafe edges in points: left, top, right, bottom. */
		FMargin InsetPoints;
	};

	// The render surface at the device profile's 1.5 content scale (Config/DefaultDeviceProfiles.ini).
	// An iPhone in landscape has the Dynamic Island on one side and iOS mirrors its inset on the other.
	const FScreen IPhone17Pro = { TEXT("iPhone 17 Pro"), 1311.0, 603.0, true, 402.0f, FMargin(62.0f, 0.0f, 62.0f, 21.0f) };
	const FScreen IPhone15Pro = { TEXT("iPhone 15 Pro"), 1278.0, 590.0, true, 393.0f, FMargin(59.0f, 0.0f, 59.0f, 21.0f) };
	const FScreen IPhone17ProMax = { TEXT("iPhone 17 Pro Max"), 1434.0, 660.0, true, 440.0f, FMargin(62.0f, 0.0f, 62.0f, 21.0f) };
	const FScreen IPadPro13 = { TEXT("iPad Pro 13 inch"), 2064.0, 1548.0, true, 1032.0f, FMargin(0.0f, 24.0f, 0.0f, 20.0f) };
	const FScreen IPadAir11 = { TEXT("iPad Air 11 inch"), 1770.0, 1230.0, true, 820.0f, FMargin(0.0f, 24.0f, 0.0f, 20.0f) };
	const FScreen TabletWindow = { TEXT("1366x1024 as a tablet"), 1366.0, 1024.0, true, 0.0f, FMargin(0.0f) };
	const FScreen Desktop900 = { TEXT("desktop 1600x900"), 1600.0, 900.0, false, 0.0f, FMargin(0.0f) };
	const FScreen Desktop1080 = { TEXT("desktop 1920x1080"), 1920.0, 1080.0, false, 0.0f, FMargin(0.0f) };
	const FScreen Desktop4By3 = { TEXT("desktop 1366x1024"), 1366.0, 1024.0, false, 0.0f, FMargin(0.0f) };

	const FScreen* const AllScreens[] = { &IPhone17Pro, &IPhone15Pro, &IPhone17ProMax, &IPadPro13, &IPadAir11, &TabletWindow, &Desktop900, &Desktop1080, &Desktop4By3 };
	const FScreen* const Phones[] = { &IPhone17Pro, &IPhone15Pro, &IPhone17ProMax };

	FKiteMenuLayoutInput ToInput(const FScreen& Screen)
	{
		FKiteMenuLayoutInput Input;
		Input.ViewportPixels = FVector2D(Screen.Width, Screen.Height);
		Input.DPIScale = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(Screen.Width), FMath::RoundToInt(Screen.Height)));
		Input.bTouch = Screen.bTouch;
		Input.ViewportHeightPoints = Screen.HeightPoints;
		const float NominalPoints = KiteSurfMenuLayout::ChooseFormFactor(Input.ViewportPixels, Screen.bTouch) == EKiteMenuFormFactor::Phone
			? KiteSurfMenuLayout::NominalPhoneHeightPoints : KiteSurfMenuLayout::NominalTabletHeightPoints;
		const float PixelsPerPoint = static_cast<float>(Screen.Height) / (Screen.HeightPoints > 0.0f ? Screen.HeightPoints : NominalPoints);
		Input.SafeInsetPixels = FMargin(Screen.InsetPoints.Left * PixelsPerPoint, Screen.InsetPoints.Top * PixelsPerPoint,
			Screen.InsetPoints.Right * PixelsPerPoint, Screen.InsetPoints.Bottom * PixelsPerPoint);
		return Input;
	}

	/** Lays the menus out for a screen until it goes out of scope. */
	struct FScopedScreen
	{
		explicit FScopedScreen(const FScreen& Screen) { KiteSurfMenuLayout::SetInputOverride(ToInput(Screen)); }
		~FScopedScreen() { KiteSurfMenuLayout::SetInputOverride(TOptional<FKiteMenuLayoutInput>()); }
	};

	/** Something on a laid-out screen, in Slate units from the screen's top left. */
	struct FPlaced
	{
		FString Type;
		FString Label;
		FSlateRect Rect;
		/** What it is clipped to: the screen, or the view of the scrolling list it is in. */
		FSlateRect Clip;
		bool bInScroll = false;
		/** Which of the screen's scrolling lists it is in (an index into FLaidOut::ScrollViews), if any. */
		int32 ScrollIndex = INDEX_NONE;
		/** The widget and where it was put, for the tests that press it. */
		TSharedPtr<SWidget> Widget;
		FGeometry Geometry;
		/** The width it wants and the width it got, in its own units (a text that got less is cut off). */
		float DesiredWidth = 0.0f;
		float GivenWidth = 0.0f;
		/** A text that wraps onto more lines when it is given less width than one line of it wants. */
		bool bWraps = false;
		/** A text's font height in Slate units on the screen (its size x 96 / 72 x every scale above it). */
		float FontUnits = 0.0f;
	};

	struct FLaidOut
	{
		FVector2D Size = FVector2D::ZeroVector;
		/** The screen less its unsafe edges. */
		FSlateRect Safe;
		/** Slate units per point; 0 on a desktop. */
		float UnitsPerPoint = 0.0f;
		/** Buttons, sliders and check boxes. */
		TArray<FPlaced> Controls;
		TArray<FPlaced> Texts;
		/** The views of the scrolling lists, and how tall their content wants to be. */
		TArray<FSlateRect> ScrollViews;
		TArray<float> ScrollContentHeights;

		float ToPoints(float Units) const { return UnitsPerPoint > 0.0f ? Units / UnitsPerPoint : 0.0f; }
	};

	FString FirstText(const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetType() == FName(TEXT("STextBlock")))
		{
			return StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString();
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
		{
			const FString Found = FirstText(Children->GetChildAt(Index));
			if (!Found.IsEmpty())
			{
				return Found;
			}
		}
		return FString();
	}

	bool Contains(const FSlateRect& Outer, const FSlateRect& Inner, float Tolerance = 0.75f)
	{
		return Inner.Left >= Outer.Left - Tolerance && Inner.Top >= Outer.Top - Tolerance
			&& Inner.Right <= Outer.Right + Tolerance && Inner.Bottom <= Outer.Bottom + Tolerance;
	}

	FSlateRect Intersect(const FSlateRect& A, const FSlateRect& B)
	{
		return FSlateRect(FMath::Max(A.Left, B.Left), FMath::Max(A.Top, B.Top), FMath::Min(A.Right, B.Right), FMath::Min(A.Bottom, B.Bottom));
	}

	/** Whether the parts of two things that are drawn (inside what clips them) lie over one another. */
	bool Overlaps(const FPlaced& First, const FPlaced& Second)
	{
		const FSlateRect A = Intersect(First.Rect, First.Clip);
		const FSlateRect B = Intersect(Second.Rect, Second.Clip);
		return A.Left < B.Right - 0.75f && B.Left < A.Right - 0.75f && A.Top < B.Bottom - 0.75f && B.Top < A.Bottom - 0.75f;
	}

	void Walk(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, FSlateRect Clip, bool bInScroll, FLaidOut& Out, int32 ScrollIndex = INDEX_NONE)
	{
		const FName Type = Widget->GetType();
		const FSlateRect Rect = Geometry.GetLayoutBoundingRect();
		static const FName ScrollBoxType(TEXT("SScrollBox"));
		static const FName TextType(TEXT("STextBlock"));
		static const FName ButtonType(TEXT("SButton"));
		static const FName SliderType(TEXT("SSlider"));
		static const FName CheckBoxType(TEXT("SCheckBox"));

		if (Type == ScrollBoxType)
		{
			bInScroll = true;
			Clip = FSlateRect(FMath::Max(Clip.Left, Rect.Left), FMath::Max(Clip.Top, Rect.Top), FMath::Min(Clip.Right, Rect.Right), FMath::Min(Clip.Bottom, Rect.Bottom));
			ScrollIndex = Out.ScrollViews.Add(Rect);
			// The list's own slots: what it scrolls. Its wanted height is the sum of theirs.
			const TSharedRef<SScrollBox> ScrollBox = StaticCastSharedRef<SScrollBox>(Widget);
			Out.ScrollContentHeights.Add(ScrollBox->GetDesiredSize().Y * Geometry.Scale);
		}

		const bool bControl = Type == ButtonType || Type == SliderType || Type == CheckBoxType;
		if (bControl || Type == TextType)
		{
			FPlaced Placed;
			Placed.Type = Type.ToString();
			Placed.Label = FirstText(Widget);
			Placed.Rect = Rect;
			Placed.Clip = Clip;
			Placed.bInScroll = bInScroll;
			Placed.ScrollIndex = ScrollIndex;
			Placed.Widget = Widget;
			Placed.Geometry = Geometry;
			Placed.DesiredWidth = Widget->GetDesiredSize().X;
			Placed.GivenWidth = Geometry.GetLocalSize().X;
			if (Type == TextType)
			{
				const TSharedRef<STextBlock> TextBlock = StaticCastSharedRef<STextBlock>(Widget);
				Placed.FontUnits = TextBlock->GetFont().Size * 96.0f / 72.0f * Geometry.Scale;
				Placed.bWraps = TextBlock->GetAutoWrapText();
				Out.Texts.Add(Placed);
				return;
			}
			Out.Controls.Add(Placed);
		}

		FArrangedChildren Children(EVisibility::All);
		Widget->ArrangeChildren(Geometry, Children);
		for (int32 Index = 0; Index < Children.Num(); ++Index)
		{
			const FArrangedWidget& Child = Children[Index];
			const EVisibility Visibility = Child.Widget->GetVisibility();
			if (Visibility == EVisibility::Collapsed || Visibility == EVisibility::Hidden)
			{
				continue;
			}
			// A control that cannot be hit is decoration: its text still counts.
			Walk(Child.Widget, Child.Geometry, Clip, bInScroll, Out, ScrollIndex);
		}
	}

	/** Lays a built screen out at the device's size. */
	FLaidOut LayOut(const FScreen& Screen, const TSharedRef<SWidget>& Content)
	{
		const FKiteMenuLayoutInput Input = ToInput(Screen);
		const FKiteMenuLayout Layout = KiteSurfMenuLayout::Compute(Input);
		FLaidOut Out;
		Out.Size = Input.ViewportPixels / Input.DPIScale;
		Out.UnitsPerPoint = Layout.UnitsPerPoint;
		Out.Safe = FSlateRect(Input.SafeInsetPixels.Left / Input.DPIScale, Input.SafeInsetPixels.Top / Input.DPIScale,
			Out.Size.X - Input.SafeInsetPixels.Right / Input.DPIScale, Out.Size.Y - Input.SafeInsetPixels.Bottom / Input.DPIScale);

		const TSharedRef<SBox> Root = SNew(SBox)
			.WidthOverride(static_cast<float>(Out.Size.X))
			.HeightOverride(static_cast<float>(Out.Size.Y))
			[
				Content
			];
		Root->SlatePrepass(1.0f);
		const FGeometry RootGeometry = FGeometry::MakeRoot(Out.Size, FSlateLayoutTransform());
		Walk(Root, RootGeometry, FSlateRect(0.0f, 0.0f, Out.Size.X, Out.Size.Y), false, Out);
		return Out;
	}

	enum class EMenu : uint8 { Main, Pause, Settings, Gear, GearInRide, School, Controls, CareerMap, Shack };
	const EMenu AllMenus[] = { EMenu::Main, EMenu::Pause, EMenu::Settings, EMenu::Gear, EMenu::GearInRide, EMenu::School, EMenu::Controls, EMenu::CareerMap, EMenu::Shack };

	// The devices' own pixels (content scale 1), as the career map's layout test asks for them.
	const FScreen IPhone17ProNative = { TEXT("iPhone 17 Pro 2622x1206"), 2622.0, 1206.0, true, 402.0f, FMargin(62.0f, 0.0f, 62.0f, 21.0f) };
	const FScreen IPadPro13Native = { TEXT("iPad Pro 13 inch 2752x2064"), 2752.0, 2064.0, true, 1032.0f, FMargin(0.0f, 24.0f, 0.0f, 20.0f) };

	const TCHAR* MenuName(EMenu Menu)
	{
		switch (Menu)
		{
		case EMenu::Main: return TEXT("main menu");
		case EMenu::Pause: return TEXT("pause menu");
		case EMenu::Settings: return TEXT("settings");
		case EMenu::Gear: return TEXT("gear");
		case EMenu::GearInRide: return TEXT("gear over a ride");
		case EMenu::School: return TEXT("school");
		case EMenu::CareerMap: return TEXT("career map");
		case EMenu::Shack: return TEXT("kite shack");
		default: return TEXT("how to play");
		}
	}

	UUserWidget* CreateMenu(UWorld* World, EMenu Menu)
	{
		switch (Menu)
		{
		case EMenu::Main: return CreateWidget<UKiteSurfMainMenuWidget>(World, UKiteSurfMainMenuWidget::StaticClass());
		case EMenu::Pause: return CreateWidget<UKiteSurfPauseMenuWidget>(World, UKiteSurfPauseMenuWidget::StaticClass());
		case EMenu::Settings: return CreateWidget<UKiteSurfSettingsWidget>(World, UKiteSurfSettingsWidget::StaticClass());
		case EMenu::Gear:
		case EMenu::GearInRide:
		{
			UKiteSurfGearWidget* Gear = CreateWidget<UKiteSurfGearWidget>(World, UKiteSurfGearWidget::StaticClass());
			if (Gear)
			{
				Gear->bDuringRide = Menu == EMenu::GearInRide;
			}
			return Gear;
		}
		case EMenu::School: return CreateWidget<UKiteSurfSchoolWidget>(World, UKiteSurfSchoolWidget::StaticClass());
		case EMenu::CareerMap: return CreateWidget<UKiteSurfCareerMapWidget>(World, UKiteSurfCareerMapWidget::StaticClass());
		case EMenu::Shack: return CreateWidget<UKiteSurfShackWidget>(World, UKiteSurfShackWidget::StaticClass());
		default: return CreateWidget<UKiteSurfControlsWidget>(World, UKiteSurfControlsWidget::StaticClass());
		}
	}

	/** The screens built by a test, held while they are laid out as the viewport holds a screen that is up. */
	using FHeldScreens = TArray<TSharedRef<SWidget>>;

	/** Builds a menu for a screen and lays it out. False if it could not be built. */
	bool BuildAndLayOut(UWorld* World, const FScreen& Screen, EMenu Menu, FLaidOut& Out, FHeldScreens& Held, UUserWidget** OutWidget = nullptr)
	{
		UUserWidget* Widget = CreateMenu(World, Menu);
		if (!Widget)
		{
			return false;
		}
		Held.Add(Widget->TakeWidget());
		Out = LayOut(Screen, Held.Last());
		if (OutWidget)
		{
			*OutWidget = Widget;
		}
		return true;
	}

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenusFitSafeAreaTest, "KiteSurf.UI.MenusFitInsideSafeArea", KiteSurfMenuFitTests::Flags)

bool FKiteSurfMenusFitSafeAreaTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuFitTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}
	// A gear screen that goes takes its preview actor with it, and the bare test world has no
	// engine context, which destroying an actor in it warns about (as in KiteSurf.Gear's tests).
	AddExpectedMessage(TEXT("World has no context"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	FHeldScreens Held;
	for (const FScreen* Screen : AllScreens)
	{
		FScopedScreen Scoped(*Screen);
		for (const EMenu Menu : AllMenus)
		{
			FLaidOut Out;
			if (!TestTrue(FString::Printf(TEXT("%s, %s: built"), Screen->Name, MenuName(Menu)), BuildAndLayOut(World, *Screen, Menu, Out, Held)))
			{
				continue;
			}
			const FString Where = FString::Printf(TEXT("%s, %s"), Screen->Name, MenuName(Menu));
			TestTrue(Where + TEXT(": has controls"), Out.Controls.Num() >= 1);

			// A scrolling list's view is inside the safe area; what is in it may be scrolled to.
			for (const FSlateRect& View : Out.ScrollViews)
			{
				TestTrue(FString::Printf(TEXT("%s: a list's view (%.0f,%.0f)-(%.0f,%.0f) is inside the safe area (%.0f,%.0f)-(%.0f,%.0f)"), *Where,
					View.Left, View.Top, View.Right, View.Bottom, Out.Safe.Left, Out.Safe.Top, Out.Safe.Right, Out.Safe.Bottom), Contains(Out.Safe, View));
			}
			for (const FPlaced& Control : Out.Controls)
			{
				const FString What = FString::Printf(TEXT("%s: %s \"%s\" (%.0f,%.0f)-(%.0f,%.0f)"), *Where, *Control.Type, *Control.Label,
					Control.Rect.Left, Control.Rect.Top, Control.Rect.Right, Control.Rect.Bottom);
				// Across, nothing scrolls: every control is inside the safe area and its list.
				TestTrue(What + TEXT(" is inside the safe area across"), Control.Rect.Left >= Out.Safe.Left - 0.75f && Control.Rect.Right <= Out.Safe.Right + 0.75f);
				TestTrue(What + TEXT(" is not cut off at the side"), Control.Rect.Left >= Control.Clip.Left - 0.75f && Control.Rect.Right <= Control.Clip.Right + 0.75f);
				if (!Control.bInScroll)
				{
					TestTrue(What + TEXT(" is inside the safe area"), Contains(Out.Safe, Control.Rect));
				}
				if (Screen->bTouch)
				{
					TestTrue(FString::Printf(TEXT("%s is at least 44 pt tall (%.1f pt)"), *What, Out.ToPoints(Control.Rect.GetSize().Y)), Out.ToPoints(Control.Rect.GetSize().Y) >= 43.5f);
					TestTrue(FString::Printf(TEXT("%s is at least 44 pt wide (%.1f pt)"), *What, Out.ToPoints(Control.Rect.GetSize().X)), Out.ToPoints(Control.Rect.GetSize().X) >= 43.5f);
				}
			}
			// Controls do not lie over one another.
			for (int32 A = 0; A < Out.Controls.Num(); ++A)
			{
				for (int32 B = A + 1; B < Out.Controls.Num(); ++B)
				{
					TestFalse(FString::Printf(TEXT("%s: \"%s\" and \"%s\" overlap"), *Where, *Out.Controls[A].Label, *Out.Controls[B].Label),
						Overlaps(Out.Controls[A], Out.Controls[B]));
				}
			}
			// Text: inside the safe area unless it scrolls, never cut off at the side.
			for (const FPlaced& Text : Out.Texts)
			{
				if (Text.Label.IsEmpty())
				{
					continue;
				}
				const FString What = FString::Printf(TEXT("%s: text \"%s\" (%.0f,%.0f)-(%.0f,%.0f)"), *Where, *Text.Label.Left(40), Text.Rect.Left, Text.Rect.Top, Text.Rect.Right, Text.Rect.Bottom);
				TestTrue(What + TEXT(" is inside the safe area across"), Text.Rect.Left >= Out.Safe.Left - 0.75f && Text.Rect.Right <= Out.Safe.Right + 0.75f);
				TestTrue(What + TEXT(" is not cut off at the side"), Text.Rect.Left >= Text.Clip.Left - 0.75f && Text.Rect.Right <= Text.Clip.Right + 0.75f);
				// Given less width than it wants, a line of text is cut off (one that wraps takes more lines instead).
				if (!Text.bWraps)
				{
					TestTrue(FString::Printf(TEXT("%s has the width it wants (%.1f of %.1f)"), *What, Text.GivenWidth, Text.DesiredWidth), Text.GivenWidth >= Text.DesiredWidth - 0.5f);
				}
				if (!Text.bInScroll)
				{
					TestTrue(What + TEXT(" is inside the safe area"), Contains(Out.Safe, Text.Rect));
				}
				if (Screen->bTouch)
				{
					// Nothing smaller than a caption can be (9.5 pt: an 11 pt Slate font on the phone;
					// the body text is 14 pt Slate, 12 pt on the phone).
					TestTrue(FString::Printf(TEXT("%s is at least 9.5 pt (%.1f pt)"), *What, Out.ToPoints(Text.FontUnits)), Out.ToPoints(Text.FontUnits) >= 9.45f);
				}
			}
		}
	}
	Held.Empty();
	World->DestroyWorld(false);
	return true;
}

// The career map on an iPhone (2622x1206, Dynamic Island and home indicator) and an iPad Pro 13
// (2752x2064): the six stops in one row in road order, the stop's three sessions in a row under
// it, START and BACK, all inside the safe area, thumb-sized, readable, not overlapping, and all in
// view without scrolling. The main menu's four entries and the shack's two are in view there too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerMapLayoutTest, "KiteSurf.UI.CareerMapLayoutOnIPhoneAndIPad", KiteSurfMenuFitTests::Flags)

bool FKiteSurfCareerMapLayoutTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuFitTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}
	FHeldScreens Held;
	for (const FScreen* Screen : { &IPhone17ProNative, &IPadPro13Native, &IPhone17Pro, &IPadPro13 })
	{
		FScopedScreen Scoped(*Screen);
		const FString Where = Screen->Name;
		auto Find = [](const FLaidOut& Out, const TCHAR* LabelStart) -> const FPlaced*
		{
			return Out.Controls.FindByPredicate([LabelStart](const FPlaced& C) { return C.Label.StartsWith(LabelStart); });
		};
		auto CheckControl = [this, &Where](const FLaidOut& Out, const FPlaced* Control, const TCHAR* Name)
		{
			if (!TestNotNull(FString::Printf(TEXT("%s: %s is on the screen"), *Where, Name), Control))
			{
				return;
			}
			const FString What = FString::Printf(TEXT("%s: %s (%.0f,%.0f)-(%.0f,%.0f)"), *Where, Name, Control->Rect.Left, Control->Rect.Top, Control->Rect.Right, Control->Rect.Bottom);
			TestTrue(What + TEXT(" is inside the safe area"), Contains(Out.Safe, Control->Rect));
			TestTrue(What + TEXT(" is in view without scrolling"), Contains(Control->Clip, Control->Rect));
			TestTrue(FString::Printf(TEXT("%s is at least 44 pt tall (%.1f pt)"), *What, Out.ToPoints(Control->Rect.GetSize().Y)), Out.ToPoints(Control->Rect.GetSize().Y) >= 43.5f);
			TestTrue(FString::Printf(TEXT("%s is at least 44 pt wide (%.1f pt)"), *What, Out.ToPoints(Control->Rect.GetSize().X)), Out.ToPoints(Control->Rect.GetSize().X) >= 43.5f);
		};

		FLaidOut Map;
		if (!TestTrue(Where + TEXT(": career map built"), BuildAndLayOut(World, *Screen, EMenu::CareerMap, Map, Held)))
		{
			continue;
		}
		// The road: six nodes, left to right, on one line.
		const TCHAR* Stops[] = { TEXT("1  Shack Bay"), TEXT("2  Mirror Lagoon"), TEXT("3  Tradewind Channel"), TEXT("4  Pier Point"), TEXT("5  Loop Reef"), TEXT("6  Stormbreak") };
		const FPlaced* Before = nullptr;
		for (const TCHAR* Stop : Stops)
		{
			const FPlaced* Node = Find(Map, Stop);
			CheckControl(Map, Node, Stop);
			if (Node && Before)
			{
				TestTrue(FString::Printf(TEXT("%s: %s is to the right of the stop before it"), *Where, Stop), Node->Rect.Left >= Before->Rect.Right - 0.75f);
				TestTrue(FString::Printf(TEXT("%s: %s is on the road's line"), *Where, Stop), FMath::Abs(Node->Rect.GetCenter().Y - Before->Rect.GetCenter().Y) < 1.0f);
			}
			Before = Node ? Node : Before;
		}
		// The stop panel: Mirror Lagoon's three sessions in a row under the road, then START.
		const FPlaced* Road = Find(Map, Stops[1]);
		const FPlaced* Start = Find(Map, TEXT("START"));
		CheckControl(Map, Start, TEXT("START"));
		const FPlaced* PrevSession = nullptr;
		for (const TCHAR* Session : { TEXT("1  "), TEXT("2  "), TEXT("3  ") })
		{
			const FPlaced* Found = Map.Controls.FindByPredicate([Session, Road](const FPlaced& C) { return C.Label.StartsWith(Session) && Road && C.Rect.Top >= Road->Rect.Bottom; });
			CheckControl(Map, Found, *FString::Printf(TEXT("session %s"), Session));
			if (Found && PrevSession)
			{
				TestTrue(FString::Printf(TEXT("%s: session %s is beside the one before it"), *Where, Session),
					Found->Rect.Left >= PrevSession->Rect.Right - 0.75f && FMath::Abs(Found->Rect.GetCenter().Y - PrevSession->Rect.GetCenter().Y) < 1.0f);
			}
			if (Found && Start)
			{
				TestTrue(FString::Printf(TEXT("%s: START is under session %s"), *Where, Session), Start->Rect.Top >= Found->Rect.Bottom - 0.75f);
			}
			PrevSession = Found ? Found : PrevSession;
		}
		const FPlaced* Back = Find(Map, TEXT("BACK"));
		CheckControl(Map, Back, TEXT("BACK"));
		if (Back)
		{
			TestTrue(Where + TEXT(": BACK is in the top left"), Back->Rect.Right < Map.Size.X * 0.5f && Back->Rect.Bottom < Map.Size.Y * 0.5f);
		}
		TestEqual(Where + TEXT(": six stops, three sessions, START and BACK"), Map.Controls.Num(), 11);
		for (int32 List = 0; List < Map.ScrollViews.Num(); ++List)
		{
			TestTrue(FString::Printf(TEXT("%s: the map fits its view (%.0f of %.0f)"), *Where, Map.ScrollContentHeights[List], Map.ScrollViews[List].GetSize().Y),
				Map.ScrollContentHeights[List] <= Map.ScrollViews[List].GetSize().Y + 1.0f);
		}
		for (int32 A = 0; A < Map.Controls.Num(); ++A)
		{
			for (int32 B = A + 1; B < Map.Controls.Num(); ++B)
			{
				TestFalse(FString::Printf(TEXT("%s: \"%s\" and \"%s\" overlap"), *Where, *Map.Controls[A].Label, *Map.Controls[B].Label), Overlaps(Map.Controls[A], Map.Controls[B]));
			}
		}
		for (const FPlaced& Text : Map.Texts)
		{
			if (Text.Label.IsEmpty())
			{
				continue;
			}
			const FString What = FString::Printf(TEXT("%s: text \"%s\""), *Where, *Text.Label.Left(40));
			TestTrue(What + TEXT(" is inside the safe area"), Contains(Map.Safe, Text.Rect));
			TestTrue(What + TEXT(" is in view"), Contains(Text.Clip, Text.Rect));
			TestTrue(FString::Printf(TEXT("%s is at least 9.5 pt (%.1f pt)"), *What, Map.ToPoints(Text.FontUnits)), Map.ToPoints(Text.FontUnits) >= 9.45f);
			if (!Text.bWraps)
			{
				TestTrue(FString::Printf(TEXT("%s has the width it wants (%.1f of %.1f)"), *What, Text.GivenWidth, Text.DesiredWidth), Text.GivenWidth >= Text.DesiredWidth - 0.5f);
			}
		}

		// The main menu's four entries and the shack's two, in view on the same screens.
		FLaidOut Main;
		if (TestTrue(Where + TEXT(": main menu built"), BuildAndLayOut(World, *Screen, EMenu::Main, Main, Held)))
		{
			for (const TCHAR* Entry : { TEXT("FREE RIDE"), TEXT("CAREER"), TEXT("KITE SHACK"), TEXT("SETTINGS") })
			{
				CheckControl(Main, Find(Main, Entry), Entry);
			}
			const FPlaced* FreeRide = Find(Main, TEXT("FREE RIDE"));
			const FPlaced* Career = Find(Main, TEXT("CAREER"));
			TestTrue(Where + TEXT(": CAREER is beside FREE RIDE"), FreeRide && Career && Career->Rect.Left >= FreeRide->Rect.Right - 0.75f
				&& FMath::Abs(Career->Rect.GetCenter().Y - FreeRide->Rect.GetCenter().Y) < 1.0f);
		}
		FLaidOut Shack;
		if (TestTrue(Where + TEXT(": shack built"), BuildAndLayOut(World, *Screen, EMenu::Shack, Shack, Held)))
		{
			for (const TCHAR* Entry : { TEXT("TIPS"), TEXT("GEAR"), TEXT("BACK") })
			{
				CheckControl(Shack, Find(Shack, Entry), Entry);
			}
		}
	}
	Held.Empty();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfPauseMenuVisibleTest, "KiteSurf.UI.PauseMenuButtonsFullyVisible", KiteSurfMenuFitTests::Flags)

bool FKiteSurfPauseMenuVisibleTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuFitTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}
	FHeldScreens Held;
	// The pause menu and the main menu show every item at once on every targeted screen: nothing
	// to scroll to, nothing off the side (the report: half of SETTINGS was off the screen).
	for (const FScreen* Screen : AllScreens)
	{
		FScopedScreen Scoped(*Screen);
		for (const EMenu Menu : { EMenu::Pause, EMenu::Main })
		{
			FLaidOut Out;
			UUserWidget* Widget = nullptr;
			if (!TestTrue(FString::Printf(TEXT("%s, %s: built"), Screen->Name, MenuName(Menu)), BuildAndLayOut(World, *Screen, Menu, Out, Held, &Widget)))
			{
				continue;
			}
			TArray<FString> Names;
			if (Menu == EMenu::Pause)
			{
				Names = CastChecked<UKiteSurfPauseMenuWidget>(Widget)->GetMenuItemNames();
			}
			else
			{
				Names = CastChecked<UKiteSurfMainMenuWidget>(Widget)->GetMenuItemNames();
			}
			TestTrue(FString::Printf(TEXT("%s, %s: every item has a button (%d items, %d buttons)"), Screen->Name, MenuName(Menu), Names.Num(), Out.Controls.Num()),
				Out.Controls.Num() >= Names.Num());
			TestTrue(FString::Printf(TEXT("%s, %s: has SETTINGS"), Screen->Name, MenuName(Menu)), Out.Controls.ContainsByPredicate([](const FPlaced& C) { return C.Label == TEXT("SETTINGS"); }));
			for (const FPlaced& Control : Out.Controls)
			{
				const FString What = FString::Printf(TEXT("%s, %s: \"%s\" (%.0f,%.0f)-(%.0f,%.0f)"), Screen->Name, MenuName(Menu), *Control.Label,
					Control.Rect.Left, Control.Rect.Top, Control.Rect.Right, Control.Rect.Bottom);
				TestTrue(What + TEXT(" is wholly inside the safe area"), Contains(Out.Safe, Control.Rect));
				TestTrue(What + TEXT(" is wholly in view, without scrolling"), Contains(Control.Clip, Control.Rect));
			}
		}
	}
	// As the phone computed it before the fix (321 pt tall instead of 402) the menu wanted three
	// columns that did not fit across. Whatever the scale, the columns now stay on the screen.
	{
		FScreen TooBig = IPhone17Pro;
		TooBig.HeightPoints = 321.0f;
		TooBig.InsetPoints = FMargin(49.5f, 0.0f, 49.5f, 16.8f);
		FScopedScreen Scoped(TooBig);
		FLaidOut Out;
		if (TestTrue(TEXT("Oversized phone, pause menu: built"), BuildAndLayOut(World, TooBig, EMenu::Pause, Out, Held)))
		{
			for (const FPlaced& Control : Out.Controls)
			{
				TestTrue(FString::Printf(TEXT("Oversized phone: \"%s\" stays on the screen across (%.0f..%.0f of %.0f..%.0f)"), *Control.Label, Control.Rect.Left, Control.Rect.Right, Out.Safe.Left, Out.Safe.Right),
					Control.Rect.Left >= Out.Safe.Left - 0.75f && Control.Rect.Right <= Out.Safe.Right + 0.75f);
			}
		}
	}
	Held.Empty();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSettingsScrollsTest, "KiteSurf.UI.SettingsListScrollsOnPhone", KiteSurfMenuFitTests::Flags)

bool FKiteSurfSettingsScrollsTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuFitTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}
	FHeldScreens Held;
	for (const FScreen* Screen : Phones)
	{
		FScopedScreen Scoped(*Screen);
		FLaidOut Out;
		UUserWidget* Widget = nullptr;
		if (!TestTrue(FString::Printf(TEXT("%s: settings built"), Screen->Name), BuildAndLayOut(World, *Screen, EMenu::Settings, Out, Held, &Widget)))
		{
			continue;
		}
		UKiteSurfSettingsWidget* Settings = CastChecked<UKiteSurfSettingsWidget>(Widget);
		TestTrue(FString::Printf(TEXT("%s: the rows are in a scrolling list"), Screen->Name), Settings->GetScrollBox().IsValid() && Out.ScrollViews.Num() == 1);
		TestTrue(FString::Printf(TEXT("%s: in two columns"), Screen->Name), Settings->UsesTwoColumns());
		if (Out.ScrollViews.Num() != 1)
		{
			continue;
		}
		const FSlateRect View = Out.ScrollViews[0];
		TestTrue(FString::Printf(TEXT("%s: the list's view is inside the safe area"), Screen->Name), Contains(Out.Safe, View));
		TestTrue(FString::Printf(TEXT("%s: the list is at least three rows tall (%.0f pt)"), Screen->Name, Out.ToPoints(View.GetSize().Y)), Out.ToPoints(View.GetSize().Y) >= 3.0f * 44.0f);

		int32 InList = 0;
		int32 InView = 0;
		bool bBackOutside = false;
		for (const FPlaced& Control : Out.Controls)
		{
			if (Control.Label == TEXT("BACK"))
			{
				// BACK does not scroll away: it is above the list, wholly visible, in the top left.
				bBackOutside = !Control.bInScroll && Contains(Out.Safe, Control.Rect);
				TestTrue(FString::Printf(TEXT("%s: BACK is in the top left"), Screen->Name), Control.Rect.Right < Out.Size.X * 0.5f && Control.Rect.Bottom < Out.Size.Y * 0.5f);
				continue;
			}
			InList += Control.bInScroll ? 1 : 0;
			InView += Control.bInScroll && Contains(View, Control.Rect) ? 1 : 0;
			TestTrue(FString::Printf(TEXT("%s: \"%s\" is in the list"), Screen->Name, *Control.Label), Control.bInScroll);
			TestTrue(FString::Printf(TEXT("%s: \"%s\" is inside the list across"), Screen->Name, *Control.Label), Control.Rect.Left >= View.Left - 0.75f && Control.Rect.Right <= View.Right + 0.75f);
		}
		TestTrue(FString::Printf(TEXT("%s: BACK stays on screen above the list"), Screen->Name), bBackOutside);
		TestTrue(FString::Printf(TEXT("%s: the list holds the settings (%d controls)"), Screen->Name, InList), InList >= 12);
		TestTrue(FString::Printf(TEXT("%s: at least eight are in view at once (%d)"), Screen->Name, InView), InView >= 8);

		// Every item the keys and the D-pad can select is a control in the list or BACK, so it is
		// scrolled into view when selected (FKiteMenuNavigator::AddScrollBox).
		FKiteMenuNavigator& Navigator = Settings->GetNavigator();
		TestTrue(FString::Printf(TEXT("%s: the navigator reaches every row (%d items)"), Screen->Name, Navigator.Num()), Navigator.Num() >= InList);
		for (int32 Index = 0; Index < Navigator.Num(); ++Index)
		{
			TestTrue(FString::Printf(TEXT("%s: navigator item %d is on screen"), Screen->Name, Index), Navigator.GetItemWidget(Index).IsValid());
		}
	}

	// One column where the screen is tall enough, as before.
	for (const FScreen* Screen : { &Desktop900, &Desktop1080, &IPadPro13, &TabletWindow })
	{
		FScopedScreen Scoped(*Screen);
		FLaidOut Out;
		UUserWidget* Widget = nullptr;
		if (TestTrue(FString::Printf(TEXT("%s: settings built"), Screen->Name), BuildAndLayOut(World, *Screen, EMenu::Settings, Out, Held, &Widget)))
		{
			TestFalse(FString::Printf(TEXT("%s: one column"), Screen->Name), CastChecked<UKiteSurfSettingsWidget>(Widget)->UsesTwoColumns());
		}
	}
	Held.Empty();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfListsScrollUnderFingerTest, "KiteSurf.UI.ListsScrollUnderAFinger", KiteSurfMenuFitTests::Flags)

/**
 * A list longer than its view must scroll from wherever the finger lands, and most of a Settings row is
 * a button. A Slate button captures the finger unless it is a "precise tap", and then the list never
 * sees the drag. So on a touch screen no button in a list that has to scroll may capture a touch press.
 */
bool FKiteSurfListsScrollUnderFingerTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuFitTests;
	AddExpectedMessage(TEXT("World has no context"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World))
	{
		return false;
	}
	FHeldScreens Held;
	int32 Pressed = 0;
	for (const FScreen* Screen : { &IPhone17Pro, &IPhone15Pro, &IPhone17ProMax, &IPadAir11 })
	{
		FScopedScreen Scoped(*Screen);
		for (const EMenu Menu : AllMenus)
		{
			FLaidOut Out;
			if (!TestTrue(FString::Printf(TEXT("%s: %s built"), Screen->Name, MenuName(Menu)), BuildAndLayOut(World, *Screen, Menu, Out, Held)))
			{
				continue;
			}
			for (const FPlaced& Control : Out.Controls)
			{
				if (Control.Type != TEXT("SButton") || !Out.ScrollViews.IsValidIndex(Control.ScrollIndex) || !Control.Widget.IsValid()
					|| Out.ScrollContentHeights[Control.ScrollIndex] <= Out.ScrollViews[Control.ScrollIndex].GetSize().Y + 1.0f)
				{
					continue; // not a button, or its list fits and has nothing to scroll
				}
				const TSharedRef<SButton> Button = StaticCastSharedRef<SButton>(Control.Widget.ToSharedRef());
				if (!Button->IsEnabled())
				{
					continue;
				}
				const FVector2D Centre = FVector2D(Control.Rect.GetCenter());
				const FPointerEvent Touch(0, 0, Centre, Centre, 1.0f, true);
				const FReply Reply = Button->OnMouseButtonDown(Control.Geometry, Touch);
				TestFalse(FString::Printf(TEXT("%s, %s: a finger on \"%s\" is free to drag the list (the button does not capture it)"),
					Screen->Name, MenuName(Menu), *Control.Label), Reply.GetMouseCaptor().IsValid());
				// The list scrolling lets go of it, so it is not left drawn pressed.
				TestTrue(FString::Printf(TEXT("%s, %s: \"%s\" is pressed while the finger is on it"), Screen->Name, MenuName(Menu), *Control.Label), Button->IsPressed());
				KiteSurfMenuLayout::ReleasePressedButtons(Held.Last());
				TestFalse(FString::Printf(TEXT("%s, %s: \"%s\" is let go when the list scrolls"), Screen->Name, MenuName(Menu), *Control.Label), Button->IsPressed());
				++Pressed;
			}
		}
	}
	// The phone's Settings alone has a dozen: none found means the test looked at nothing.
	TestTrue(FString::Printf(TEXT("Buttons in lists that scroll were pressed (%d)"), Pressed), Pressed >= 10);
	Held.Empty();
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuPointsFromDensityTest, "KiteSurf.UI.Layout.PointsFromIOSDensity", KiteSurfMenuFitTests::Flags)

bool FKiteSurfMenuPointsFromDensityTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	// iPhone 17 Pro: 460 ppi, 3x native, drawn at a 1.5 content scale: the engine reports trunc(460 / 1.5) = 306.
	TestNearlyEqual(TEXT("iPhone 17 Pro at content scale 1.5 is 402 pt tall"), HeightPointsFromDensity(603.0f, 306, 460), 402.0f, 1.5f);
	// The same phone at its native 3x: 460 / 3 = 153.
	TestNearlyEqual(TEXT("and at its native scale"), HeightPointsFromDensity(1206.0f, 153, 460), 402.0f, 1.5f);
	// iPad Air 11 inch: 264 ppi, 2x native, at 1.5: 176.
	TestNearlyEqual(TEXT("iPad Air 11 inch at content scale 1.5 is 820 pt tall"), HeightPointsFromDensity(1230.0f, 176, 264), 820.0f, 2.0f);
	// No device density: the engine reports 163 x the content scale factor.
	TestNearlyEqual(TEXT("An unknown iOS device at content scale 1.5"), HeightPointsFromDensity(603.0f, 244, 0), 402.0f, 1.5f);
	// Android reports the density of the pixels drawn: a 420 dpi phone 1080 px tall.
	TestNearlyEqual(TEXT("A density of the view's own pixels"), HeightPointsFromDensity(1080.0f, 420, 0), 1080.0f * 163.0f / 420.0f, 0.5f);
	TestEqual(TEXT("No density: unknown"), HeightPointsFromDensity(603.0f, 0, 460), 0.0f);

	// What the mistake did: 306 read as pixels per inch made the phone 321 pt tall and the menus a quarter too big.
	FKiteMenuLayoutInput Input = KiteSurfMenuFitTests::ToInput(KiteSurfMenuFitTests::IPhone17Pro);
	const FKiteMenuLayout Right = Compute(Input);
	Input.ViewportHeightPoints = 603.0f * 163.0f / 306.0f;
	const FKiteMenuLayout Wrong = Compute(Input);
	TestTrue(FString::Printf(TEXT("The old reading scaled the menus %.2fx too big"), Wrong.ContentScale / Right.ContentScale), Wrong.ContentScale / Right.ContentScale > 1.2f);
	TestNearlyEqual(TEXT("A touch target is 44 pt on the phone"), Right.LocalToPoints(Right.MinTarget), 44.0f, 0.05f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
