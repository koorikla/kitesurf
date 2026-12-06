#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfControlsLegend.h"
#include "UI/KiteSurfControlsWidget.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "Blueprint/UserWidget.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace KiteSurfMenuLayoutTests
{
	/**
	 * A device as the game sees it: the viewport after r.MobileContentScaleFactor (1.5 on the
	 * targeted iPhones and iPads, Config/DefaultDeviceProfiles.ini), the project's DPI curve for it,
	 * its height in points and its safe-area insets in points (left, top, right, bottom).
	 */
	FKiteMenuLayoutInput Device(double Width, double Height, bool bTouch, float HeightPoints, const FMargin& InsetPoints = FMargin(0.0f))
	{
		FKiteMenuLayoutInput Input;
		Input.ViewportPixels = FVector2D(Width, Height);
		Input.DPIScale = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(FMath::RoundToInt(Width), FMath::RoundToInt(Height)));
		Input.bTouch = bTouch;
		Input.ViewportHeightPoints = HeightPoints;
		const float PixelsPerPoint = HeightPoints > 0.0f ? static_cast<float>(Height) / HeightPoints : 1.0f;
		Input.SafeInsetPixels = FMargin(InsetPoints.Left * PixelsPerPoint, InsetPoints.Top * PixelsPerPoint, InsetPoints.Right * PixelsPerPoint, InsetPoints.Bottom * PixelsPerPoint);
		return Input;
	}

	/** Sets a console variable for the length of a test. */
	struct FScopedCVar
	{
		IConsoleVariable* Var;
		FString Before;
		FScopedCVar(const TCHAR* Name, const TCHAR* Value)
			: Var(IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (Var)
			{
				Before = Var->GetString();
				Var->Set(Value, ECVF_SetByCode);
			}
		}
		~FScopedCVar()
		{
			if (Var)
			{
				Var->Set(*Before, ECVF_SetByCode);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuLayoutFormFactorTest, "KiteSurf.UI.Layout.FormFactorByShape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuLayoutFormFactorTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	TestEqual(TEXT("iPhone 17 Pro in landscape (1311x603) is a phone"), ChooseFormFactor(FVector2D(1311.0, 603.0), true), EKiteMenuFormFactor::Phone);
	TestEqual(TEXT("iPhone 15 Pro (1278x590) is a phone"), ChooseFormFactor(FVector2D(1278.0, 590.0), true), EKiteMenuFormFactor::Phone);
	TestEqual(TEXT("iPad Air 11 inch (1770x1230) is a tablet"), ChooseFormFactor(FVector2D(1770.0, 1230.0), true), EKiteMenuFormFactor::Tablet);
	TestEqual(TEXT("iPad Pro 13 inch, 4:3 (2064x1548) is a tablet"), ChooseFormFactor(FVector2D(2064.0, 1548.0), true), EKiteMenuFormFactor::Tablet);
	TestEqual(TEXT("A portrait phone is still a phone"), ChooseFormFactor(FVector2D(603.0, 1311.0), true), EKiteMenuFormFactor::Phone);
	TestEqual(TEXT("Without touch a 16:9 window is a desktop"), ChooseFormFactor(FVector2D(1600.0, 900.0), false), EKiteMenuFormFactor::Desktop);
	TestEqual(TEXT("and so is a phone-shaped window"), ChooseFormFactor(FVector2D(1311.0, 603.0), false), EKiteMenuFormFactor::Desktop);

	FKiteMenuLayoutInput Forced = KiteSurfMenuLayoutTests::Device(1600.0, 900.0, false, 0.0f);
	Forced.ForcedFormFactor = EKiteMenuFormFactor::Phone;
	TestEqual(TEXT("A forced form factor wins"), Compute(Forced).FormFactor, EKiteMenuFormFactor::Phone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuLayoutPhoneTest, "KiteSurf.UI.Layout.PhoneTouchTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuLayoutPhoneTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	struct FPhone
	{
		const TCHAR* Name;
		double Width;
		double Height;
		float HeightPoints;
	};
	// Landscape, at the 1.5 content scale of the device profile; the safe area is the Dynamic
	// Island's side, mirrored by iOS, and the home indicator.
	const FPhone Phones[] =
	{
		{ TEXT("iPhone 15 Pro"), 1278.0, 589.5, 393.0f },
		{ TEXT("iPhone 17 Pro"), 1311.0, 603.0, 402.0f },
		{ TEXT("iPhone 17 Pro Max"), 1434.0, 660.0, 440.0f },
	};
	for (const FPhone& Phone : Phones)
	{
		const FKiteMenuLayout Layout = Compute(KiteSurfMenuLayoutTests::Device(Phone.Width, Phone.Height, true, Phone.HeightPoints, FMargin(62.0f, 0.0f, 62.0f, 21.0f)));
		TestEqual(FString::Printf(TEXT("%s is laid out as a phone"), Phone.Name), Layout.FormFactor, EKiteMenuFormFactor::Phone);
		TestTrue(FString::Printf(TEXT("%s: the content is scaled up (%.2f)"), Phone.Name, Layout.ContentScale), Layout.ContentScale > 1.5f);
		TestTrue(FString::Printf(TEXT("%s: a control of MinTarget is at least 44 pt (%.1f pt)"), Phone.Name, Layout.LocalToPoints(Layout.MinTarget)),
			Layout.LocalToPoints(Layout.MinTarget) >= 44.0f - 0.01f);
		// A 14 pt Slate font is 14 * 96 / 72 local units tall.
		const float BodyPoints = Layout.LocalToPoints(14.0f * 96.0f / 72.0f);
		TestTrue(FString::Printf(TEXT("%s: 14 pt menu text reads at 11 pt or more (%.1f pt)"), Phone.Name, BodyPoints), BodyPoints >= 11.0f);
		TestTrue(FString::Printf(TEXT("%s: the left edge keeps clear of the island (%.1f pt)"), Phone.Name, Layout.LocalToPoints(Layout.Padding.Left)),
			Layout.LocalToPoints(Layout.Padding.Left) >= 62.0f - 0.01f);
		TestTrue(FString::Printf(TEXT("%s: and so does the right"), Phone.Name), Layout.LocalToPoints(Layout.Padding.Right) >= 62.0f - 0.01f);
		TestTrue(FString::Printf(TEXT("%s: the bottom keeps clear of the home indicator"), Phone.Name), Layout.LocalToPoints(Layout.Padding.Bottom) >= 21.0f - 0.01f);
		TestTrue(FString::Printf(TEXT("%s: the top keeps a margin"), Phone.Name), Layout.LocalToPoints(Layout.Padding.Top) >= TouchGutterPoints - 0.01f);
		TestTrue(FString::Printf(TEXT("%s is short: lists scroll or split"), Phone.Name), Layout.IsShort());
		// Room for the main menu's title and four thumb-sized buttons in one column.
		TestTrue(FString::Printf(TEXT("%s: room for four buttons and the title (%.0f local units)"), Phone.Name, Layout.ContentSize.Y),
			Layout.ContentSize.Y >= 4.0f * (Layout.MinTarget + 12.0f) + 120.0f);
		TestFalse(FString::Printf(TEXT("%s: no key bindings on a touch screen"), Phone.Name), Layout.ShowsKeyBindings());
	}

	// Without the device's size the nominal phone is assumed; the result is still at least 44 pt there.
	const FKiteMenuLayout Unknown = Compute(KiteSurfMenuLayoutTests::Device(1311.0, 603.0, true, 0.0f));
	TestNearlyEqual(TEXT("An unknown phone is taken as 402 pt tall"), Unknown.LocalToPoints(Unknown.MinTarget), 44.0f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuLayoutTabletTest, "KiteSurf.UI.Layout.TabletTouchTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuLayoutTabletTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	struct FTablet
	{
		const TCHAR* Name;
		double Width;
		double Height;
		float HeightPoints;
	};
	const FTablet Tablets[] =
	{
		{ TEXT("iPad Air 11 inch (M2)"), 1770.0, 1230.0, 820.0f },
		{ TEXT("iPad Pro 13 inch (M4)"), 2064.0, 1548.0, 1032.0f },
		{ TEXT("1180x820 window as a tablet"), 1180.0, 820.0, 0.0f },
	};
	for (const FTablet& Tablet : Tablets)
	{
		const FKiteMenuLayout Layout = Compute(KiteSurfMenuLayoutTests::Device(Tablet.Width, Tablet.Height, true, Tablet.HeightPoints, FMargin(0.0f, 24.0f, 0.0f, 20.0f)));
		TestEqual(FString::Printf(TEXT("%s is laid out as a tablet"), Tablet.Name), Layout.FormFactor, EKiteMenuFormFactor::Tablet);
		TestTrue(FString::Printf(TEXT("%s keeps at least the desktop's sizes (%.2f)"), Tablet.Name, Layout.ContentScale), Layout.ContentScale >= 1.0f);
		TestTrue(FString::Printf(TEXT("%s: a control of MinTarget is at least 44 pt (%.1f pt)"), Tablet.Name, Layout.LocalToPoints(Layout.MinTarget)),
			Layout.LocalToPoints(Layout.MinTarget) >= 44.0f - 0.01f);
		TestTrue(FString::Printf(TEXT("%s: the bottom keeps clear of the home indicator"), Tablet.Name), Layout.LocalToPoints(Layout.Padding.Bottom) >= 20.0f - 0.01f);
		TestFalse(FString::Printf(TEXT("%s is tall enough for the desktop's columns"), Tablet.Name), Layout.IsShort());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuLayoutDesktopTest, "KiteSurf.UI.Layout.DesktopKeepsItsLook",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuLayoutDesktopTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	const FVector2D Windows[] = { FVector2D(1920.0, 1080.0), FVector2D(1600.0, 900.0), FVector2D(1311.0, 603.0), FVector2D(1180.0, 820.0) };
	for (const FVector2D& Window : Windows)
	{
		const FKiteMenuLayout Layout = Compute(KiteSurfMenuLayoutTests::Device(Window.X, Window.Y, false, 0.0f));
		const FString Name = FString::Printf(TEXT("%.0fx%.0f"), Window.X, Window.Y);
		TestEqual(Name + TEXT(" without touch is a desktop"), Layout.FormFactor, EKiteMenuFormFactor::Desktop);
		TestNearlyEqual(Name + TEXT(": no extra scale"), Layout.ContentScale, 1.0f, 1e-4f);
		TestNearlyEqual(Name + TEXT(": the desktop margin on the left"), Layout.Padding.Left, DesktopGutter, 1e-3f);
		TestNearlyEqual(Name + TEXT(": and at the bottom"), Layout.Padding.Bottom, DesktopGutter, 1e-3f);
		TestTrue(Name + TEXT(": shows the key bindings"), Layout.ShowsKeyBindings());
		// The DPI curve lays every desktop window out about 1080 units tall.
		TestTrue(Name + TEXT(": tall enough for the desktop's columns"), !Layout.IsShort());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuLayoutSafeAreaTest, "KiteSurf.UI.Layout.SafeAreaPadding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuLayoutSafeAreaTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	FKiteMenuLayoutInput Input;
	Input.ViewportPixels = FVector2D(2000.0, 1000.0);
	Input.DPIScale = 0.5f;
	Input.bTouch = false;

	Input.SafeInsetPixels = FMargin(0.0f);
	FKiteMenuLayout Layout = Compute(Input);
	TestNearlyEqual(TEXT("No unsafe edges: the margin on the left"), Layout.Padding.Left, DesktopGutter, 1e-3f);
	TestNearlyEqual(TEXT("and on the top"), Layout.Padding.Top, DesktopGutter, 1e-3f);
	TestNearlyEqual(TEXT("The content fills the rest across (local units)"), Layout.ContentSize.X, 4000.0 - 2.0 * DesktopGutter, 1e-2);
	TestNearlyEqual(TEXT("and down"), Layout.ContentSize.Y, 2000.0 - 2.0 * DesktopGutter, 1e-2);

	// 100 px on the left at a 0.5 DPI scale is 200 local units; 5 px at the top is less than the margin.
	Input.SafeInsetPixels = FMargin(100.0f, 5.0f, 30.0f, 40.0f);
	Layout = Compute(Input);
	TestNearlyEqual(TEXT("An unsafe left edge pushes the content in by its width"), Layout.Padding.Left, 200.0f, 1e-3f);
	TestNearlyEqual(TEXT("A thin unsafe top edge keeps the margin"), Layout.Padding.Top, DesktopGutter, 1e-3f);
	TestNearlyEqual(TEXT("The right edge's own inset is kept, not the left's"), Layout.Padding.Right, 60.0f, 1e-3f);
	TestNearlyEqual(TEXT("and the bottom's"), Layout.Padding.Bottom, 80.0f, 1e-3f);
	TestNearlyEqual(TEXT("The content shrinks by both sides"), Layout.ContentSize.X, 4000.0 - 260.0, 1e-2);

	// With a content scale the insets are divided by it too.
	FKiteMenuLayoutInput Phone = KiteSurfMenuLayoutTests::Device(1311.0, 603.0, true, 402.0f, FMargin(62.0f, 0.0f, 62.0f, 21.0f));
	const FKiteMenuLayout PhoneLayout = Compute(Phone);
	TestNearlyEqual(TEXT("On the phone a 62 pt inset is 62 pt of padding"), PhoneLayout.LocalToPoints(PhoneLayout.Padding.Left), 62.0f, 0.05f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuLayoutColumnsTest, "KiteSurf.UI.Layout.ColumnsToFit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuLayoutColumnsTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	TestEqual(TEXT("The pause menu's nine items fit one column on a desktop"), ColumnsToFit(9, 56.0f, 940.0f), 1);
	TestEqual(TEXT("Ten thumb-sized items on a phone need two"), ColumnsToFit(10, 78.0f, 492.0f), 2);
	TestEqual(TEXT("Exactly full is still one"), ColumnsToFit(5, 100.0f, 500.0f), 1);
	TestEqual(TEXT("One more is two"), ColumnsToFit(6, 100.0f, 500.0f), 2);
	TestEqual(TEXT("No room at all: one item per column"), ColumnsToFit(3, 100.0f, 10.0f), 3);
	TestEqual(TEXT("No items: one column"), ColumnsToFit(0, 100.0f, 500.0f), 1);

	// The pause menu on the phone, as it is laid out: two columns.
	const FKiteMenuLayout Phone = Compute(KiteSurfMenuLayoutTests::Device(1311.0, 603.0, true, 402.0f, FMargin(62.0f, 0.0f, 62.0f, 21.0f)));
	TestEqual(TEXT("The phone's pause menu (10 items) takes two columns"), ColumnsToFit(10, Phone.MinTarget + 10.0f, static_cast<float>(Phone.ContentSize.Y) - 64.0f), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuQuitTest, "KiteSurf.UI.QuitHiddenOnIOS",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuQuitTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("iOS offers no QUIT (Apple's guidelines)"), KiteSurfMenuLayout::PlatformAllowsQuit(true));
	TestTrue(TEXT("Other platforms do"), KiteSurfMenuLayout::PlatformAllowsQuit(false));
	TestEqual(TEXT("This build follows its platform"), KiteSurfMenuLayout::ShouldShowQuit(), PLATFORM_IOS == 0);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}
	UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(World, UKiteSurfMainMenuWidget::StaticClass());
	UKiteSurfPauseMenuWidget* PauseMenu = CreateWidget<UKiteSurfPauseMenuWidget>(World, UKiteSurfPauseMenuWidget::StaticClass());
	if (MainMenu && PauseMenu)
	{
		TestEqual(TEXT("The main menu has QUIT exactly when the platform allows it"), MainMenu->GetMenuItemNames().Contains(TEXT("QUIT")), KiteSurfMenuLayout::ShouldShowQuit());
		TestEqual(TEXT("and so does the pause menu"), PauseMenu->GetMenuItemNames().Contains(TEXT("QUIT")), KiteSurfMenuLayout::ShouldShowQuit());
	}
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuStartPromptTest, "KiteSurf.UI.StartPromptMatchesInput",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuStartPromptTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuLayout;
	TestEqual(TEXT("Touch: tap"), GetStartPrompt(true, false).ToString(), FString(TEXT("Tap to start")));
	TestEqual(TEXT("Touch with a pad connected: still tap"), GetStartPrompt(true, true).ToString(), FString(TEXT("Tap to start")));
	TestEqual(TEXT("Keyboard: any key"), GetStartPrompt(false, false).ToString(), FString(TEXT("Press any key")));
	TestEqual(TEXT("Keyboard and a gamepad: any key or button"), GetStartPrompt(false, true).ToString(), FString(TEXT("Press any key or button")));

	{
		KiteSurfMenuLayoutTests::FScopedCVar Touch(TEXT("kitesurf.UI.Touch"), TEXT("1"));
		TestEqual(TEXT("With touch forced the intro asks for a tap"), GetStartPrompt().ToString(), FString(TEXT("Tap to start")));
	}
	{
		KiteSurfMenuLayoutTests::FScopedCVar Touch(TEXT("kitesurf.UI.Touch"), TEXT("0"));
		TestNotEqual(TEXT("Without touch it asks for a key"), GetStartPrompt().ToString(), FString(TEXT("Tap to start")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuTouchItemsTest, "KiteSurf.UI.TouchMenusShowHowToPlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuTouchItemsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}

	{
		KiteSurfMenuLayoutTests::FScopedCVar Touch(TEXT("kitesurf.UI.Touch"), TEXT("0"));
		UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(World, UKiteSurfMainMenuWidget::StaticClass());
		if (MainMenu)
		{
			const TArray<FString>& Names = MainMenu->GetMenuItemNames();
			TestTrue(TEXT("Desktop main menu: the bindings are behind CONTROLS"), Names.IsValidIndex(4) && Names[4] == TEXT("CONTROLS"));
			TestEqual(TEXT("PLAY comes first"), Names.IsValidIndex(0) ? Names[0] : FString(), FString(TEXT("PLAY")));
			TestEqual(TEXT("then CAREER beside it"), Names.IsValidIndex(1) ? Names[1] : FString(), FString(TEXT("CAREER")));
		}
		UKiteSurfPauseMenuWidget* PauseMenu = CreateWidget<UKiteSurfPauseMenuWidget>(World, UKiteSurfPauseMenuWidget::StaticClass());
		if (PauseMenu)
		{
			TestFalse(TEXT("Desktop pause menu: the bindings stand beside it, no CONTROLS item"), PauseMenu->GetMenuItemNames().Contains(TEXT("CONTROLS")));
		}
	}

	{
		KiteSurfMenuLayoutTests::FScopedCVar Touch(TEXT("kitesurf.UI.Touch"), TEXT("1"));
		TestTrue(TEXT("Touch forced"), KiteSurfMenuLayout::IsTouchUI());
		UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(World, UKiteSurfMainMenuWidget::StaticClass());
		if (MainMenu)
		{
			const TArray<FString>& Names = MainMenu->GetMenuItemNames();
			TestTrue(TEXT("Touch main menu: HOW TO PLAY instead of the key bindings"), Names.IsValidIndex(4) && Names[4] == TEXT("HOW TO PLAY"));
			TestFalse(TEXT("and no CONTROLS"), Names.Contains(TEXT("CONTROLS")));
			TestEqual(TEXT("FREE RIDE, CAREER, KITE SHACK, SETTINGS, HOW TO PLAY and QUIT where allowed"), Names.Num(), KiteSurfMenuLayout::ShouldShowQuit() ? 6 : 5);
		}
		UKiteSurfPauseMenuWidget* PauseMenu = CreateWidget<UKiteSurfPauseMenuWidget>(World, UKiteSurfPauseMenuWidget::StaticClass());
		if (PauseMenu)
		{
			TestTrue(TEXT("Touch pause menu: HOW TO PLAY is an item"), PauseMenu->GetMenuItemNames().Contains(TEXT("HOW TO PLAY")));
			TestTrue(TEXT("since the bindings do not stand beside it"), PauseMenu->WantsControlsItem());
		}
		TestEqual(TEXT("The touch screen's title"), UKiteSurfControlsWidget::GetTitle(true).ToString(), FString(TEXT("HOW TO PLAY")));
		TestEqual(TEXT("The desktop's"), UKiteSurfControlsWidget::GetTitle(false).ToString(), FString(TEXT("CONTROLS")));
	}

	TestTrue(TEXT("There is a touch note to show"), KiteSurfControlsLegend::GetTouchNotes().Num() >= 3);
	for (const FKiteSurfTouchNote& Note : KiteSurfControlsLegend::GetTouchNotes())
	{
		const FString Text = Note.Text;
		TestFalse(FString::Printf(TEXT("The touch note names no keys: %s"), Note.Heading), Text.Contains(TEXT("Space")) || Text.Contains(TEXT("Esc")) || Text.Contains(TEXT("stick")));
	}

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfControlsScreenTest, "KiteSurf.UI.ControlsScreenOpensAndCloses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfControlsScreenTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}
	KiteSurfMenuLayoutTests::FScopedCVar Touch(TEXT("kitesurf.UI.Touch"), TEXT("0"));
	UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(World, UKiteSurfMainMenuWidget::StaticClass());
	if (MainMenu)
	{
		FKiteMenuNavigator& Navigator = MainMenu->GetNavigator();
		Navigator.Select(MainMenu->GetMenuItemNames().IndexOfByKey(TEXT("CONTROLS")));
		Navigator.HandleKey(EKeys::Enter);
		UKiteSurfControlsWidget* Controls = MainMenu->ActiveControlsWidget;
		TestNotNull(TEXT("Accept on CONTROLS opens the controls screen"), Controls);
		TestEqual(TEXT("and the main menu steps aside"), MainMenu->GetVisibility(), ESlateVisibility::Collapsed);
		if (Controls)
		{
			TestEqual(TEXT("Its one item is BACK"), Controls->GetNavigator().Num(), 1);
			Controls->GetNavigator().HandleKey(EKeys::Gamepad_FaceButton_Bottom);
			TestNull(TEXT("Accept on BACK closes it"), MainMenu->ActiveControlsWidget.Get());
			TestEqual(TEXT("and the main menu comes back"), MainMenu->GetVisibility(), ESlateVisibility::Visible);
			TestEqual(TEXT("on PLAY"), MainMenu->GetNavigator().GetSelected(), 0);
		}
	}
	World->DestroyWorld(false);
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
