#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Career/CareerHUD.h"
#include "School/LessonCatalog.h"
#include "School/LessonHUD.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfInputHints.h"
#include "UI/KiteSurfJumpGuide.h"
#include "UI/KiteSurfTouchInput.h"

#if WITH_DEV_AUTOMATION_TESTS

// The kite school's cards on a phone, a tablet and a desktop: the lesson panel, the tutorial banner and the
// alert pills keep clear of the touch controls' buttons and idle sticks (FKiteHUDLayout::Reserved), and the
// hints name the controls of the device in use (KiteInputHints).

namespace SchoolTouchLayoutTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** An iPhone 17 Pro in landscape, in points (2622 x 1206 px at 3 px per point, 460 ppi). */
	const FVector2D PhoneView(874.0f, 402.0f);
	const float PhoneUnitsPerMm = KiteTouch::UnitsPerMm(460.0f, 3.0f);
	/** A 13-inch iPad in landscape, in points (2752 x 2064 px at 2 px per point, 264 ppi). */
	const FVector2D TabletView(1376.0f, 1032.0f);
	const float TabletUnitsPerMm = KiteTouch::UnitsPerMm(264.0f, 2.0f);

	struct FLayoutCase
	{
		const TCHAR* Name;
		FVector2D View;
		FVector4f Insets;
		float UnitsPerMm;
		float PixelsPerUnit;
		/** The platform draws the HUD inside the safe zone (a phone or tablet); a desktop preview does not. */
		bool bPlatformSafeZone;
		/** The HUD's touch layout; the touch controls show either way (a desktop with mouse-as-touch). */
		bool bTouchLayout;
	};

	const FLayoutCase LayoutCases[] = {
		{ TEXT("phone, island left"), PhoneView, FVector4f(59.0f, 0.0f, 59.0f, 21.0f), PhoneUnitsPerMm, 3.0f, true, true },
		{ TEXT("phone, island right"), PhoneView, FVector4f(0.0f, 0.0f, 59.0f, 21.0f), PhoneUnitsPerMm, 3.0f, true, true },
		{ TEXT("phone, island left only"), PhoneView, FVector4f(59.0f, 0.0f, 0.0f, 21.0f), PhoneUnitsPerMm, 3.0f, true, true },
		{ TEXT("tablet"), TabletView, FVector4f(0.0f, 24.0f, 0.0f, 20.0f), TabletUnitsPerMm, 2.0f, true, true },
		// kitesurf.HUD.TouchLayout 1 at 1311x603 with kitesurf.Touch.ScreenWidthMm 145, SafeInsetsMm "10 0 10 3.5".
		{ TEXT("desktop preview 1311x603"), FVector2D(1311.0, 603.0), FVector4f(90.0f, 0.0f, 90.0f, 32.0f), 1311.0f / 145.0f, 1.0f, false, true },
		// A desktop with mouse-as-touch: the HUD takes the touch layout while the controls show (AKiteSurfHUD::UseTouchLayout).
		{ TEXT("desktop 1600x900, touch controls"), FVector2D(1600.0, 900.0), FVector4f(0.0f, 0.0f, 0.0f, 0.0f), 1600.0f / 345.0f, 1.0f, false, true },
		// The same with the desktop HUD forced (kitesurf.HUD.TouchLayout 0): the cards still keep clear of the buttons.
		{ TEXT("desktop 1600x900, touch controls, desktop HUD"), FVector2D(1600.0, 900.0), FVector4f(0.0f, 0.0f, 0.0f, 0.0f), 1600.0f / 345.0f, 1.0f, false, false },
	};

	/** The lesson card's text measured without a Canvas: a generous estimate is enough, the placement uses the height it gets. */
	FVector2D Measure(const FString& Text, float Scale)
	{
		return KiteHUDDraw::TextSize(Text, 24.0f * Scale, EKiteHUDFont::Regular);
	}

	/** Lesson A2's first step, "Dive the kite to get up", as the HUD reads it from the director. */
	FLessonHUDInput WaterStartStep(const FKiteInputHintContext& Hints)
	{
		const FLessonDef* A2 = LessonCatalog::Find(TEXT("A2"));
		check(A2);
		FLessonHUDInput In;
		In.Phase = ELessonPhase::Step;
		In.LessonId = A2->Id;
		In.Title = A2->Title;
		In.Summary = A2->Summary;
		In.StepIndex = 0;
		In.StepCount = A2->Steps.Num();
		In.StepPrompt = A2->Steps[0].Prompt;
		In.Glyph = A2->Steps[0].InputGlyph;
		In.Cue = A2->Steps[0].Cue;
		In.bHasObjective = true;
		In.Objective = A2->Steps[0].Objective;
		In.Progress = 0.4f;
		In.Hints = Hints;
		return In;
	}

	/** The HUD and touch layouts of a case, with the touch controls' boxes in the HUD's Reserved. */
	struct FScreens
	{
		FKiteHUDLayout HUD;
		FKiteTouchModel Touch;
		FVector2D Canvas;
	};

	FScreens Lay(const FLayoutCase& Case, EKiteTouchKiteMode Mode)
	{
		FScreens S;
		const float P = Case.PixelsPerUnit;
		const FVector4f& In = Case.Insets;
		const FMargin SafePx = Case.bPlatformSafeZone ? FMargin(In.X * P, In.Y * P, In.Z * P, In.W * P) : FMargin(0.0f);
		S.Canvas = Case.View * P - FVector2D(SafePx.Left + SafePx.Right, SafePx.Top + SafePx.Bottom);
		const FKiteHUDLayout First = FKiteHUDLayout::Compute(S.Canvas, SafePx, Case.bTouchLayout);
		// As UKiteSurfTouchControls::UpdateLayout: II and LEVEL go in the HUD's top left corner.
		S.Touch.SetKiteMode(Mode);
		S.Touch.SetLayout(KiteTouch::ComputeLayout(Case.View, In, Case.UnitsPerMm, KiteTouch::HUDCanvasToView(First.Safe.Min, S.Canvas, Case.View, In, P)));
		// As AKiteSurfHUD::ComputeLayout: the gauges keep clear of what the controls can draw.
		TArray<FBox2D> KeepOut;
		for (const FBox2D& Box : KiteTouch::GaugeKeepOutBoxes(S.Touch))
		{
			KeepOut.Add(FBox2D(
				KiteTouch::ViewToHUDCanvas(Box.Min, S.Canvas, Case.View, In, P),
				KiteTouch::ViewToHUDCanvas(Box.Max, S.Canvas, Case.View, In, P)));
		}
		S.HUD = FKiteHUDLayout::Compute(S.Canvas, SafePx, Case.bTouchLayout, 1.0f, KeepOut);
		// As UKiteSurfTouchControls::GetHUDReservedBoxes, which AKiteSurfHUD puts in the layout.

		for (const FBox2D& Box : KiteTouch::ReservedBoxes(S.Touch))
		{
			S.HUD.Reserved.Add(FBox2D(
				KiteTouch::ViewToHUDCanvas(Box.Min, S.Canvas, Case.View, In, P),
				KiteTouch::ViewToHUDCanvas(Box.Max, S.Canvas, Case.View, In, P)));
		}
		return S;
	}

	/** The shortest distance from a point to a box (0 inside). */
	double DistanceToBox(const FVector2D& Point, const FBox2D& Box)
	{
		const FVector2D Nearest(FMath::Clamp(Point.X, Box.Min.X, Box.Max.X), FMath::Clamp(Point.Y, Box.Min.Y, Box.Max.Y));
		return FVector2D::Distance(Point, Nearest);
	}

	const EKiteTouchButton AllButtons[] = { EKiteTouchButton::Jump, EKiteTouchButton::GrabFront, EKiteTouchButton::GrabBack, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass, EKiteTouchButton::Hook, EKiteTouchButton::Pause, EKiteTouchButton::Recentre };
	const TCHAR* ButtonNames[] = { TEXT("JUMP"), TEXT("GRAB F"), TEXT("GRAB B"), TEXT("1 FOOT"), TEXT("PASS"), TEXT("HOOK"), TEXT("II"), TEXT("LEVEL") };
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolCardsClearTouchButtons, "KiteSurf.School.LessonCardsClearTouchButtons", SchoolTouchLayoutTest::Flags)

bool FKiteSurfSchoolCardsClearTouchButtons::RunTest(const FString& Parameters)
{
	using namespace SchoolTouchLayoutTest;
	// Seen on an iPhone 17 Pro: the lesson card spanned the whole gap between the corner gauges, and the
	// touch controls' II and LEVEL buttons, at the two ends of that gap, sat on it. The card must keep clear
	// of every button and idle stick the controls draw, on a phone either way round, a tablet and a desktop.
	const FKiteInputHintContext Touch(EKiteInputDevice::Touch);
	for (const FLayoutCase& Case : LayoutCases)
	{
		for (const EKiteTouchKiteMode Mode : { EKiteTouchKiteMode::Tilt, EKiteTouchKiteMode::Drag })
		{
			const FScreens S = Lay(Case, Mode);
			const FString Where = FString::Printf(TEXT("%s, %s"), Case.Name, Mode == EKiteTouchKiteMode::Tilt ? TEXT("tilt") : TEXT("drag"));
			const FKiteHUDLayout& L = S.HUD;
			auto ToView = [&](const FVector2D& CanvasPoint) { return KiteTouch::HUDCanvasToView(CanvasPoint, S.Canvas, Case.View, Case.Insets, Case.PixelsPerUnit); };
			auto CheckClear = [&](const FString& What, const FBox2D& CanvasBox)
			{
				// In the touch controls' own units, against the drawn circles, not only the reserved boxes.
				const FBox2D Box(ToView(CanvasBox.Min), ToView(CanvasBox.Max));
				for (int32 B = 0; B < UE_ARRAY_COUNT(AllButtons); ++B)
				{
					if (!S.Touch.IsButtonShown(AllButtons[B]))
					{
						continue;
					}
					const FVector2D C = S.Touch.GetLayout().Centre(AllButtons[B]);
					const float R = S.Touch.GetLayout().Radius(AllButtons[B]);
					TestTrue(FString::Printf(TEXT("%s: the %s is clear of the %s button (%.1f from its centre, radius %.1f)"), *Where, *What, ButtonNames[B], DistanceToBox(C, Box), R),
						DistanceToBox(C, Box) >= R);
				}
				TestTrue(FString::Printf(TEXT("%s: the %s is clear of the BOARD stick"), *Where, *What), DistanceToBox(S.Touch.GetLayout().BoardStickHome, Box) >= S.Touch.GetLayout().StickIdleRadius);
				if (Mode == EKiteTouchKiteMode::Drag)
				{
					TestTrue(FString::Printf(TEXT("%s: the %s is clear of the KITE stick"), *Where, *What), DistanceToBox(S.Touch.GetLayout().KiteStickHome, Box) >= S.Touch.GetLayout().StickIdleRadius);
				}
				TestFalse(FString::Printf(TEXT("%s: the %s overlaps no reserved box"), *Where, *What), L.OverlapsReserved(CanvasBox));
				const TArray<FBox2D> Gauges = L.GetGaugeBoxes();
				for (const FBox2D& Gauge : Gauges)
				{
					TestFalse(FString::Printf(TEXT("%s: the %s is clear of the HUD's gauges"), *Where, *What), Gauge.Intersect(CanvasBox) && Gauge.Overlap(CanvasBox).GetArea() > 1.0);
				}
				TestTrue(FString::Printf(TEXT("%s: the %s is on the screen"), *Where, *What), CanvasBox.Min.X >= 0.0 && CanvasBox.Max.X <= L.Screen.X && CanvasBox.Max.Y <= L.Screen.Y);
			};

			// The step panel, and a taller one with a fault line and the drop-back offer.
			FLessonHUDInput Step = WaterStartStep(Touch);
			FLessonHUDLayer Layer;
			Layer.UpdateFromInput(Step, 0.016f);
			const FBox2D Panel = Layer.ComputePanelBox(L, L.TopY, &Measure);
			if (!TestTrue(FString::Printf(TEXT("%s: the step panel is placed"), *Where), Panel.bIsValid))
			{
				continue;
			}
			CheckClear(TEXT("lesson panel"), Panel);
			// Readable: never squeezed below its minimum width (380 design px at the panel's scale).
			const float Ui = FMath::Clamp(static_cast<float>(L.Screen.Y) / 1080.0f, 0.85f, 1.6f);
			TestTrue(FString::Printf(TEXT("%s: the panel keeps its width (%.0f px)"), *Where, Panel.GetSize().X), Panel.GetSize().X >= 380.0f * Ui);

			FLessonHUDInput Tall = Step;
			Tall.Phase = ELessonPhase::Result;
			Tall.Outcome = ELessonOutcome::AttemptFailed;
			Tall.FaultLine = FText::FromString(TEXT("Dive harder: the kite stayed too high to pull you up"));
			Tall.bDropBackOffered = true;
			Tall.DropBackLessonId = TEXT("A1");
			FLessonHUDLayer TallLayer;
			TallLayer.UpdateFromInput(Tall, 0.016f);
			const FBox2D TallPanel = TallLayer.ComputePanelBox(L, L.TopY, &Measure);
			TestTrue(FString::Printf(TEXT("%s: the fault and drop-back lines show"), *Where), !TallLayer.GetView().Fault.IsEmpty() && !TallLayer.GetView().DropBack.IsEmpty());
			CheckClear(TEXT("tall lesson panel"), TallPanel);

			// The tutorial banner ("Kite school: lesson 2 of the basics") under the panel, as AKiteSurfHUD::DrawTutorialHint places it.
			const float BannerUi = FMath::Max(L.Scale, 0.85f);
			const FString Title = TEXT("Kite school: lesson 2 of the basics.");
			const FString Skip = FString::Printf(TEXT("Skip tutorial: %s"), *KiteInputHints::ThroughPauseMenu(TEXT("SKIP TUTORIAL"), Touch));
			const float BannerW = static_cast<float>(FMath::Max(Measure(Title, 1.25f * BannerUi).X, Measure(Skip, 1.05f * BannerUi).X)) + 32.0f * BannerUi;
			const float BannerH = static_cast<float>(Measure(Title, 1.25f * BannerUi).Y + Measure(Skip, 1.05f * BannerUi).Y) + 28.0f * BannerUi;
			const FBox2D Banner = L.PlaceCentred(static_cast<float>(Panel.Max.Y) + L.Px(8.0f), BannerW, BannerH, 360.0f * BannerUi);
			CheckClear(TEXT("tutorial banner"), Banner);
			TestTrue(FString::Printf(TEXT("%s: the banner is under the panel"), *Where), Banner.Min.Y >= Panel.Max.Y);

			// The alert pill's free band at the bottom ("KITE DOWN ..."), as AKiteSurfHUD::DrawAlertStack uses it.
			const float PillH = L.Px(KiteHUDType::Body) * 1.6f;
			const FVector2D AlertBand = L.CentreBand(L.AlertBottomY - PillH, L.AlertBottomY);
			const FBox2D AlertBox(FVector2D(AlertBand.X, L.AlertBottomY - PillH), FVector2D(AlertBand.Y, L.AlertBottomY));
			CheckClear(TEXT("alert pill's band"), AlertBox);
			const float AlertW = static_cast<float>(KiteHUDDraw::TextSize(TEXT("KITE DOWN  ·  relaunch in 3 s or steer"), L.Px(KiteHUDType::Body), EKiteHUDFont::Bold).X);
			TestTrue(FString::Printf(TEXT("%s: the band takes the kite alert (%.0f of %.0f px)"), *Where, AlertW, AlertBand.Y - AlertBand.X), AlertBand.Y - AlertBand.X >= AlertW);
		}
	}

	// A desktop without touch controls: the panel is centred between the gauge columns as before.
	FKiteHUDLayout Desktop = FKiteHUDLayout::Compute(FVector2D(1600.0, 900.0), FMargin(0.0f), false);
	FLessonHUDLayer Layer;
	Layer.UpdateFromInput(WaterStartStep(FKiteInputHintContext(EKiteInputDevice::KeyboardMouse)), 0.016f);
	const FBox2D Panel = Layer.ComputePanelBox(Desktop, Desktop.TopY, &Measure);
	TestTrue(TEXT("Desktop: no reserved areas"), Desktop.Reserved.Num() == 0);
	TestNearlyEqual(TEXT("Desktop: the panel is centred on the screen"), static_cast<float>(Panel.GetCenter().X), 800.0f, 1.0f);
	TestTrue(TEXT("Desktop: the panel is at its full width (760 design px and the stripe)"), FMath::IsNearlyEqual(static_cast<float>(Panel.GetSize().X), 768.0f * 0.85f, 1.0f));
	TestTrue(TEXT("Desktop: inside the band between the gauge columns"), Panel.Min.X >= Desktop.CentreLeft && Panel.Max.X <= Desktop.CentreRight);
	TestNearlyEqual(TEXT("Desktop: at the top"), static_cast<float>(Panel.Min.Y), Desktop.TopY, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCentreBand, "KiteSurf.HUD.CentreBandAvoidsReservedAreas", SchoolTouchLayoutTest::Flags)

bool FKiteSurfHUDCentreBand::RunTest(const FString& Parameters)
{
	using namespace SchoolTouchLayoutTest;
	FKiteHUDLayout L = FKiteHUDLayout::Compute(FVector2D(1600.0, 900.0), FMargin(0.0f), false);
	const FVector2D Free = L.CentreBand(0.0f, 900.0f);
	TestNearlyEqual(TEXT("Nothing reserved: the band is the gap between the gauge columns"), static_cast<float>(Free.X), L.CentreLeft, 1e-3f);
	TestNearlyEqual(TEXT("...on both sides"), static_cast<float>(Free.Y), L.CentreRight, 1e-3f);

	// Two buttons at the ends of the top band, and one low on the right.
	L.Reserved = {
		FBox2D(FVector2D(L.CentreLeft, 20.0), FVector2D(L.CentreLeft + 80.0, 100.0)),
		FBox2D(FVector2D(L.CentreRight - 80.0, 20.0), FVector2D(L.CentreRight, 100.0)),
		FBox2D(FVector2D(1000.0, 700.0), FVector2D(1100.0, 800.0)),
	};
	const FVector2D Top = L.CentreBand(30.0f, 60.0f);
	TestTrue(TEXT("Beside the top buttons the band starts after the left one"), Top.X >= L.CentreLeft + 80.0f);
	TestTrue(TEXT("...and ends before the right one"), Top.Y <= L.CentreRight - 80.0f);
	const FVector2D Middle = L.CentreBand(200.0f, 300.0f);
	TestTrue(TEXT("Below them it is the whole gap again"), FMath::IsNearlyEqual(static_cast<float>(Middle.X), L.CentreLeft) && FMath::IsNearlyEqual(static_cast<float>(Middle.Y), L.CentreRight));
	const FVector2D Low = L.CentreBand(720.0f, 760.0f);
	TestTrue(TEXT("A box right of the middle narrows the right end"), Low.Y <= 1000.0f && FMath::IsNearlyEqual(static_cast<float>(Low.X), L.CentreLeft));

	// A card too wide for the gap beside the buttons goes under them; one that fits stays at the top.
	const float GapBeside = static_cast<float>(Top.Y - Top.X);
	const FBox2D Fits = L.PlaceCentred(30.0f, GapBeside - 10.0f, 50.0f, 100.0f);
	TestNearlyEqual(TEXT("A card that fits beside them stays at the top"), static_cast<float>(Fits.Min.Y), 30.0f, 1e-3f);
	TestFalse(TEXT("...clear of them"), L.OverlapsReserved(Fits));
	const FBox2D Narrowed = L.PlaceCentred(30.0f, 2000.0f, 50.0f, 100.0f);
	TestNearlyEqual(TEXT("A wide card with a small minimum is narrowed to the gap"), static_cast<float>(Narrowed.GetSize().X), GapBeside, 1.0f);
	TestFalse(TEXT("...clear of them"), L.OverlapsReserved(Narrowed));
	const FBox2D Below = L.PlaceCentred(30.0f, 2000.0f, 50.0f, GapBeside + 50.0f);
	TestTrue(TEXT("A card whose minimum does not fit beside them moves under them"), Below.Min.Y >= 100.0);
	TestNearlyEqual(TEXT("...where it gets the whole gap"), static_cast<float>(Below.GetSize().X), L.CentreRight - L.CentreLeft, 1.0f);
	TestFalse(TEXT("...clear of them"), L.OverlapsReserved(Below));

	// The overlay's units and the HUD's Canvas: the conversion goes both ways.
	const FVector2D View(874.0, 402.0);
	const FVector4f Insets(59.0f, 0.0f, 0.0f, 21.0f);
	const FVector2D Canvas = (View - FVector2D(59.0, 21.0)) * 3.0;
	const FVector2D Point(300.0, 120.0);
	const FVector2D There = KiteTouch::HUDCanvasToView(KiteTouch::ViewToHUDCanvas(Point, Canvas, View, Insets, 3.0f), Canvas, View, Insets, 3.0f);
	TestTrue(FString::Printf(TEXT("View to Canvas and back (%.3f, %.3f)"), There.X, There.Y), There.Equals(Point, 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolHintsFollowDevice, "KiteSurf.School.HintsFollowInputDevice", SchoolTouchLayoutTest::Flags)

bool FKiteSurfSchoolHintsFollowDevice::RunTest(const FString& Parameters)
{
	using namespace SchoolTouchLayoutTest;
	// Seen on the phone: "[Left/Right | R stick]" and "Skip tutorial: [Esc | Start], then SKIP TUTORIAL"
	// with touch the only input. The hints name the controls of the device the player uses.
	const FKiteInputHintContext None;
	const FKiteInputHintContext Keys(EKiteInputDevice::KeyboardMouse);
	const FKiteInputHintContext Pad(EKiteInputDevice::Gamepad);
	const FKiteInputHintContext Tilt(EKiteInputDevice::Touch, EKiteTouchKiteMode::Tilt);
	const FKiteInputHintContext Drag(EKiteInputDevice::Touch, EKiteTouchKiteMode::Drag);
	// Settings > TOUCH POWER: TILT, the power on the phone's pitch (the drag stick's, in Drag mode) and the board stick is the rider's weight.
	const FKiteInputHintContext TiltPower(EKiteInputDevice::Touch, EKiteTouchKiteMode::Tilt, EKiteTouchPowerMode::Tilt);
	const FKiteInputHintContext DragTiltPower(EKiteInputDevice::Touch, EKiteTouchKiteMode::Drag, EKiteTouchPowerMode::Tilt);
	TestEqual(TEXT("The hints take the power on the board stick unless told otherwise"), Tilt.TouchPowerMode, EKiteTouchPowerMode::Stick);

	// The step glyphs (A2 step 1 steers, A2 step 2 rides on the edge, A3 step 2 is the bar, B1 step 2 the jump).
	struct FGlyph { const TCHAR* Action; const TCHAR* None; const TCHAR* Keys; const TCHAR* Pad; const TCHAR* Tilt; const TCHAR* Drag; };
	const FGlyph Glyphs[] = {
		{ TEXT("IA_Steer"), TEXT("[Left/Right | R stick]"), TEXT("[Left/Right]"), TEXT("[R stick left/right]"), TEXT("[tilt the phone]"), TEXT("[drag right side]") },
		{ TEXT("IA_Sheet"), TEXT("[Up/Down | R stick]"), TEXT("[Up/Down]"), TEXT("[R stick up/down]"), TEXT("[BOARD stick down/up]"), TEXT("[BOARD stick down/up]") },
		{ TEXT("IA_Edge"), TEXT("[A/D | L stick]"), TEXT("[A/D]"), TEXT("[L stick left/right]"), TEXT("[BOARD stick left/right]"), TEXT("[BOARD stick left/right]") },
		{ TEXT("IA_Jump"), TEXT("[Space | A]"), TEXT("[Space]"), TEXT("[A]"), TEXT("[hold JUMP]"), TEXT("[hold JUMP]") },
		{ TEXT("IA_Pause"), TEXT("[Esc | Start]"), TEXT("[Esc]"), TEXT("[Start]"), TEXT("[tap II]"), TEXT("[tap II]") },
		{ TEXT("Recentre"), TEXT("[Home | R3]"), TEXT("[Home]"), TEXT("[R3]"), TEXT("[tap LEVEL]"), TEXT("") },
	};
	for (const FGlyph& G : Glyphs)
	{
		TestEqual(FString::Printf(TEXT("%s, no device yet: keys and pad"), G.Action), LessonHUD::GlyphText(G.Action, None), FString(G.None));
		TestEqual(FString::Printf(TEXT("%s, keyboard: keys only"), G.Action), LessonHUD::GlyphText(G.Action, Keys), FString(G.Keys));
		TestEqual(FString::Printf(TEXT("%s, gamepad: the pad only"), G.Action), LessonHUD::GlyphText(G.Action, Pad), FString(G.Pad));
		TestEqual(FString::Printf(TEXT("%s, touch with the tilt bar"), G.Action), LessonHUD::GlyphText(G.Action, Tilt), FString(G.Tilt));
		TestEqual(FString::Printf(TEXT("%s, touch with the drag stick"), G.Action), LessonHUD::GlyphText(G.Action, Drag), FString(G.Drag));
	}
	TestEqual(TEXT("TOUCH POWER: TILT: the bar is the phone's pitch"), LessonHUD::GlyphText(TEXT("IA_Sheet"), TiltPower), FString(TEXT("[tip the phone towards you or away]")));
	TestEqual(TEXT("or, flying the kite with the drag stick, that stick"), LessonHUD::GlyphText(TEXT("IA_Sheet"), DragTiltPower), FString(TEXT("[drag right side down/up]")));
	TestEqual(TEXT("and JUMP is held"), LessonHUD::GlyphText(TEXT("IA_Jump"), TiltPower), FString(TEXT("[hold JUMP]")));
	TestEqual(TEXT("with the steering's words unchanged"), LessonHUD::GlyphText(TEXT("IA_Steer"), TiltPower), FString(TEXT("[tilt the phone]")));
	TestEqual(TEXT("The control's name is JUMP either way"), KiteInputHints::Control(TEXT("IA_Jump"), Tilt), FString(TEXT("[JUMP]")));
	TestEqual(TEXT("Touch has no reset button"), LessonHUD::GlyphText(TEXT("IA_Reset"), Tilt), FString());
	TestEqual(TEXT("The default is no device: what the HUD has always shown"), LessonHUD::GlyphText(TEXT("IA_Steer")), FString(TEXT("[Left/Right | R stick]")));

	// Every step of every lesson has a glyph on every device, and no device's glyph names another's controls.
	for (const FLessonDef& L : LessonCatalog::GetAll())
	{
		for (const FLessonStep& S : L.Steps)
		{
			if (S.InputGlyph.IsNone())
			{
				continue;
			}
			for (const FKiteInputHintContext& Ctx : { Keys, Pad, Tilt, Drag, TiltPower })
			{
				const FString Glyph = LessonHUD::GlyphText(S.InputGlyph, Ctx);
				TestFalse(FString::Printf(TEXT("%s %s: a glyph on device %d"), *L.Id.ToString(), *S.InputGlyph.ToString(), static_cast<int32>(Ctx.Device)), Glyph.IsEmpty());
				TestFalse(FString::Printf(TEXT("%s: one device's controls only (%s)"), *L.Id.ToString(), *Glyph), Glyph.Contains(TEXT("|")));
				if (Ctx.IsTouch())
				{
					TestFalse(FString::Printf(TEXT("%s: no stick or key names on touch (%s)"), *L.Id.ToString(), *Glyph), Glyph.Contains(TEXT("R stick")) || Glyph.Contains(TEXT("L stick")) || Glyph.Contains(TEXT("Space"), ESearchCase::CaseSensitive) || Glyph.Contains(TEXT("Left/Right"), ESearchCase::CaseSensitive));
				}
			}
		}
	}

	// The step panel of A2's first step, built as the HUD builds it.
	auto PanelGlyph = [](const FKiteInputHintContext& Ctx)
	{
		return LessonHUD::BuildView(WaterStartStep(Ctx), FLessonHUDTimers()).Glyph;
	};
	TestEqual(TEXT("A2 step 1 on the phone, tilt bar"), PanelGlyph(Tilt), FString(TEXT("[tilt the phone]")));
	TestEqual(TEXT("A2 step 1 on the phone, drag stick"), PanelGlyph(Drag), FString(TEXT("[drag right side]")));
	TestEqual(TEXT("A2 step 1 on a pad"), PanelGlyph(Pad), FString(TEXT("[R stick left/right]")));
	TestEqual(TEXT("A2 step 1 on a keyboard"), PanelGlyph(Keys), FString(TEXT("[Left/Right]")));

	// The result card's actions.
	TestEqual(TEXT("Card on a keyboard"), LessonHUD::FormatCardActions(true, TEXT("A3"), Keys), FString(TEXT("[Space] NEXT: A3    [R] RETRY    [Esc] LESSON MENU")));
	TestEqual(TEXT("Card on a pad"), LessonHUD::FormatCardActions(true, TEXT("A3"), Pad), FString(TEXT("[A] NEXT: A3    [B] RETRY    [Start] LESSON MENU")));
	TestEqual(TEXT("Card on touch: buttons to tap, no keys named"), LessonHUD::FormatCardActions(true, TEXT("A3"), Tilt), FString(TEXT("NEXT: A3    RETRY    LESSON MENU")));
	TestEqual(TEXT("Card on touch after a fail: RETRY works without a reset button"), LessonHUD::FormatCardActions(false, NAME_None, Tilt), FString(TEXT("RETRY    LESSON MENU")));
	TestEqual(TEXT("Card on touch after a fail, with an easier lesson"), LessonHUD::FormatCardActions(false, NAME_None, Tilt, TEXT("A1")), FString(TEXT("RETRY    EASIER: A1    LESSON MENU")));
	TestEqual(TEXT("Card on a keyboard after a fail: F for EASIER"), LessonHUD::FormatCardActions(false, NAME_None, Keys, TEXT("A1")), FString(TEXT("[R] RETRY    [F] EASIER: A1    [Esc] LESSON MENU")));
	TestEqual(TEXT("Card on a pad after a fail: Y for EASIER"), LessonHUD::FormatCardActions(false, NAME_None, Pad, TEXT("A1")), FString(TEXT("[B] RETRY    [Y] EASIER: A1    [Start] LESSON MENU")));

	// The drop-back offer: a hold of reset with keys or a pad; the pause menu on touch.
	FLessonHUDInput Offer = WaterStartStep(Keys);
	Offer.bDropBackOffered = true;
	Offer.DropBackLessonId = TEXT("A1");
	TestEqual(TEXT("Drop back on a keyboard"), LessonHUD::FormatDropBack(Offer), FString(TEXT("Too hard? Hold [R] to drop back to A1  [----------]")));
	Offer.Hints = Pad;
	TestEqual(TEXT("Drop back on a pad"), LessonHUD::FormatDropBack(Offer), FString(TEXT("Too hard? Hold [B] to drop back to A1  [----------]")));
	Offer.Hints = Tilt;
	TestEqual(TEXT("Drop back on touch: the lesson menu"), LessonHUD::FormatDropBack(Offer), FString(TEXT("Too hard? Tap II, then LESSON MENU and try A1")));
	Offer.StepIndex = 1;
	TestEqual(TEXT("Drop back a step on touch: retry the lesson"), LessonHUD::FormatDropBack(Offer), FString(TEXT("Too hard? Tap II, then RETRY LESSON to start over")));

	// The tutorial banner's skip line.
	TestEqual(TEXT("Skip on touch"), KiteInputHints::ThroughPauseMenu(TEXT("SKIP TUTORIAL"), Tilt), FString(TEXT("tap II, then SKIP TUTORIAL")));
	TestEqual(TEXT("Skip on a keyboard"), KiteInputHints::ThroughPauseMenu(TEXT("SKIP TUTORIAL"), Keys), FString(TEXT("[Esc], then SKIP TUTORIAL")));
	TestEqual(TEXT("Skip on a pad"), KiteInputHints::ThroughPauseMenu(TEXT("SKIP TUTORIAL"), Pad), FString(TEXT("[Start], then SKIP TUTORIAL")));
	TestEqual(TEXT("Skip with no device yet"), KiteInputHints::ThroughPauseMenu(TEXT("SKIP TUTORIAL"), None), FString(TEXT("[Esc | Start], then SKIP TUTORIAL")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchActiveInputDevice, "KiteSurf.Touch.ActiveInputDeviceForHints", SchoolTouchLayoutTest::Flags)

bool FKiteSurfTouchActiveInputDevice::RunTest(const FString& Parameters)
{
	using namespace SchoolTouchLayoutTest;
	// One source of truth: the device tracker that shows and hides the touch controls.
	using K = EKiteInputDevice;
	TestEqual(TEXT("A phone before any input: touch"), static_cast<int32>(KiteTouch::ActiveInputDevice(true, K::Unknown, 0)), static_cast<int32>(K::Touch));
	TestEqual(TEXT("A desktop before any input: unknown (keys and pad both)"), static_cast<int32>(KiteTouch::ActiveInputDevice(false, K::Unknown, 0)), static_cast<int32>(K::Unknown));
	TestEqual(TEXT("A phone with a pad in use: the pad"), static_cast<int32>(KiteTouch::ActiveInputDevice(true, K::Gamepad, 0)), static_cast<int32>(K::Gamepad));
	TestEqual(TEXT("A tablet with a keyboard in use: the keys"), static_cast<int32>(KiteTouch::ActiveInputDevice(true, K::KeyboardMouse, 0)), static_cast<int32>(K::KeyboardMouse));
	TestEqual(TEXT("Back to the touch screen: touch"), static_cast<int32>(KiteTouch::ActiveInputDevice(true, K::Touch, 0)), static_cast<int32>(K::Touch));
	TestEqual(TEXT("Controls forced on a desktop, no input yet: touch"), static_cast<int32>(KiteTouch::ActiveInputDevice(false, K::Unknown, 1)), static_cast<int32>(K::Touch));
	TestEqual(TEXT("Controls forced off on a phone, no input yet: unknown"), static_cast<int32>(KiteTouch::ActiveInputDevice(true, K::Unknown, 2)), static_cast<int32>(K::Unknown));
	return true;
}


// The result card's buttons on a phone, a tablet and the desktop preview: each at least 44 pt tall, on the
// card and the screen, apart from each other, clear of the touch controls' buttons and sticks, and found by
// a tap on its middle.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolResultCardButtonsClearTouch, "KiteSurf.School.ResultCardButtonsClearTouchControls", SchoolTouchLayoutTest::Flags)

bool FKiteSurfSchoolResultCardButtonsClearTouch::RunTest(const FString& Parameters)
{
	using namespace SchoolTouchLayoutTest;
	const FLessonDef* A4 = LessonCatalog::Find(TEXT("A4"));
	if (!TestNotNull(TEXT("A4"), A4))
	{
		return false;
	}
	FLessonHUDInput TimeUp;
	TimeUp.Phase = ELessonPhase::Result;
	TimeUp.Outcome = ELessonOutcome::Failed;
	TimeUp.LessonId = A4->Id;
	TimeUp.Title = A4->Title;
	TimeUp.DropBackLessonId = TEXT("A3");
	TimeUp.bHasRecord = true;
	TimeUp.BestStars = 0;
	TimeUp.Hints = FKiteInputHintContext(EKiteInputDevice::Touch);
	FLessonHUDInput Passed = TimeUp;
	Passed.Outcome = ELessonOutcome::Passed;
	Passed.Stars = 2;
	Passed.NextLessonId = TEXT("A5");
	Passed.HigherBarText = FText::FromString(TEXT("Hold it for longer"));

	for (const FLayoutCase& Case : LayoutCases)
	{
		const FScreens S = Lay(Case, EKiteTouchKiteMode::Tilt);
		const FKiteHUDLayout& L = S.HUD;
		// Canvas px per point: the phone and tablet cases are in points, the desktop preview at about 1.5 px per point.
		const float PixelsPerPoint = Case.bPlatformSafeZone ? Case.PixelsPerUnit : 1.5f;
		const float MinH = LessonHUD::CardButtonMinHeight(L.Scale, PixelsPerPoint);
		for (const FLessonHUDInput* In : { &TimeUp, &Passed })
		{
			FLessonHUDLayer Layer;
			Layer.UpdateFromInput(*In, 0.016f);
			const FLessonCardGeometry G = Layer.ComputeResultCard(L, static_cast<float>(L.Screen.Y) * 0.26f, MinH, &Measure);
			const FString Where = FString::Printf(TEXT("%s, %s"), Case.Name, In == &TimeUp ? TEXT("time up") : TEXT("passed"));
			if (!TestTrue(FString::Printf(TEXT("%s: the card is laid out with its three buttons"), *Where), G.IsValid() && G.Buttons.Num() == 3))
			{
				continue;
			}
			TestTrue(FString::Printf(TEXT("%s: the card is on the screen"), *Where), G.Card.Min.X >= 0.0 && G.Card.Min.Y >= 0.0 && G.Card.Max.X <= L.Screen.X && G.Card.Max.Y <= L.Screen.Y);
			for (int32 I = 0; I < G.Buttons.Num(); ++I)
			{
				const FBox2D& B = G.Buttons[I];
				TestTrue(FString::Printf(TEXT("%s: button %d is at least 44 pt tall (%.1f pt)"), *Where, I, B.GetSize().Y / PixelsPerPoint), B.GetSize().Y / PixelsPerPoint >= 44.0 - 0.01);
				TestTrue(FString::Printf(TEXT("%s: button %d is on the card"), *Where, I), G.Card.IsInside(B.Min) && G.Card.IsInside(B.Max));
				TestFalse(FString::Printf(TEXT("%s: button %d overlaps no touch control"), *Where, I), L.OverlapsReserved(B));
				TestEqual(FString::Printf(TEXT("%s: a tap on button %d's middle finds it"), *Where, I), LessonHUD::HitCardButton(G.Buttons, B.GetCenter()), I);
				for (int32 J = I + 1; J < G.Buttons.Num(); ++J)
				{
					TestFalse(FString::Printf(TEXT("%s: buttons %d and %d are apart"), *Where, I, J), B.Intersect(G.Buttons[J]) && B.Overlap(G.Buttons[J]).GetArea() > 0.5);
				}
			}
		}
	}
	return true;
}

// The career session's HUD (docs/story.md CR3) on an iPhone (2622 x 1206, the island either side), an iPad
// Pro 13 (2752 x 2064) and the desktop stand-ins: the battery row and the results card keep clear of every
// touch control, the gauges and the jump guide's pill, and the card's pills are at least 44 pt tall.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCareerClearsTouch, "KiteSurf.HUD.CareerRowAndCardClearTouchControls", SchoolTouchLayoutTest::Flags)

bool FKiteSurfHUDCareerClearsTouch::RunTest(const FString& Parameters)
{
	using namespace SchoolTouchLayoutTest;
	FCareerHUDInput In;
	In.Phase = ECareerSessionPhase::Running;
	In.StopTitle = TEXT("Mirror Lagoon");
	In.SessionTitle = TEXT("Something with a grab");
	In.BatterySeconds = 150.0f;
	In.BatteryLeft = 134.0f;
	In.Score = 112.3f;
	const TCHAR* Titles[] = { TEXT("Jump 3 m"), TEXT("Any grab"), TEXT("Hold a grab 1.5 s"), TEXT("Three different grabs in one battery"), TEXT("Beat Brock's clip") };
	const ECareerTier Tiers[] = { ECareerTier::WarmUp, ECareerTier::WarmUp, ECareerTier::Solid, ECareerTier::Solid, ECareerTier::Sick };
	for (int32 I = 0; I < 5; ++I)
	{
		FCareerHUDGoal& G = In.Goals.AddDefaulted_GetRef();
		G.Id = FName(*FString::Printf(TEXT("G%d"), I));
		G.Title = Titles[I];
		G.Tier = Tiers[I];
		G.bBanked = G.bBankedThisRun = I < 4;
	}
	const FCareerHUDView Running = CareerHUD::BuildView(In);
	// The fullest card: three jumps, four goals banked in the run, a tier, Brock's bar and all three pills.
	In.Phase = ECareerSessionPhase::Finished;
	In.CountingJumps = { TEXT("Backside 1 to blind  12.4 m  48.1"), TEXT("Back roll Indy  9.8 m  36.0"), TEXT("Front roll  8.1 m  28.2") };
	In.bNewBest = true;
	In.FollowersBefore = 11980;
	In.FollowersNow = 13500;
	In.TierBefore = TEXT("Gustline flow rider");
	In.TierNow = TEXT("Gustline team");
	In.bHasRival = true;
	In.RivalValue = 75.0f;
	In.RivalUnit = TEXT("pts");
	In.bHasNext = true;
	const FCareerHUDView Finished = CareerHUD::BuildView(In);

	for (const FLayoutCase& Case : LayoutCases)
	{
		for (const EKiteTouchKiteMode Mode : { EKiteTouchKiteMode::Tilt, EKiteTouchKiteMode::Drag })
		{
			const FScreens S = Lay(Case, Mode);
			const FKiteHUDLayout& L = S.HUD;
			const FString Where = FString::Printf(TEXT("%s, %s"), Case.Name, Mode == EKiteTouchKiteMode::Tilt ? TEXT("tilt") : TEXT("drag"));
			auto ToView = [&](const FVector2D& CanvasPoint) { return KiteTouch::HUDCanvasToView(CanvasPoint, S.Canvas, Case.View, Case.Insets, Case.PixelsPerUnit); };
			auto CheckClear = [&](const FString& What, const FBox2D& CanvasBox)
			{
				const FBox2D Box(ToView(CanvasBox.Min), ToView(CanvasBox.Max));
				for (int32 B = 0; B < UE_ARRAY_COUNT(AllButtons); ++B)
				{
					if (!S.Touch.IsButtonShown(AllButtons[B]))
					{
						continue;
					}
					TestTrue(FString::Printf(TEXT("%s: the %s is clear of the %s button"), *Where, *What, ButtonNames[B]),
						DistanceToBox(S.Touch.GetLayout().Centre(AllButtons[B]), Box) >= S.Touch.GetLayout().Radius(AllButtons[B]));
				}
				TestTrue(FString::Printf(TEXT("%s: the %s is clear of the BOARD stick"), *Where, *What), DistanceToBox(S.Touch.GetLayout().BoardStickHome, Box) >= S.Touch.GetLayout().StickIdleRadius);
				if (Mode == EKiteTouchKiteMode::Drag)
				{
					TestTrue(FString::Printf(TEXT("%s: the %s is clear of the KITE stick"), *Where, *What), DistanceToBox(S.Touch.GetLayout().KiteStickHome, Box) >= S.Touch.GetLayout().StickIdleRadius);
				}
				TestFalse(FString::Printf(TEXT("%s: the %s overlaps no reserved box"), *Where, *What), L.OverlapsReserved(CanvasBox));
				for (const FBox2D& Gauge : L.GetGaugeBoxes())
				{
					TestFalse(FString::Printf(TEXT("%s: the %s is clear of the HUD's gauges"), *Where, *What), Gauge.Intersect(CanvasBox) && Gauge.Overlap(CanvasBox).GetArea() > 1.0);
				}
				TestTrue(FString::Printf(TEXT("%s: the %s is on the screen (%.0f,%.0f to %.0f,%.0f of %.0f x %.0f)"), *Where, *What, CanvasBox.Min.X, CanvasBox.Min.Y, CanvasBox.Max.X, CanvasBox.Max.Y, L.Screen.X, L.Screen.Y),
					CanvasBox.Min.X >= 0.0 && CanvasBox.Min.Y >= 0.0 && CanvasBox.Max.X <= L.Screen.X && CanvasBox.Max.Y <= L.Screen.Y);
			};
			// Where the jump guide's pill goes (PR #156), the lowest thing in the bottom-centre stack.
			const FBox2D Guide = KiteJumpGuide::Place(L, KiteJumpGuide::ContentSize(L, KiteHUDDraw::TextSize(TEXT("SEND"), L.Px(KiteHUDType::Title), EKiteHUDFont::Bold)));

			const FCareerRowGeometry Row = CareerHUD::ComputeRow(Running, L);
			if (TestTrue(FString::Printf(TEXT("%s: the battery row is laid out"), *Where), Row.IsValid()))
			{
				CheckClear(TEXT("battery row"), Row.Box);
				TestTrue(FString::Printf(TEXT("%s: the row is in the top third (%.0f of %.0f)"), *Where, Row.Box.Max.Y, L.Screen.Y), Row.Box.Max.Y <= L.Screen.Y / 3.0);
				TestFalse(FString::Printf(TEXT("%s: the row is clear of the jump guide"), *Where), Guide.Intersect(Row.Box));
				TestEqual(FString::Printf(TEXT("%s: five pips"), *Where), Row.PipCentres.Num(), 5);
			}

			const float PixelsPerPoint = Case.bPlatformSafeZone ? Case.PixelsPerUnit : 1.5f;
			const float MinH = LessonHUD::CardButtonMinHeight(L.Scale, PixelsPerPoint);
			const FCareerCardGeometry Card = CareerHUD::ComputeCard(Finished, L, MinH);
			if (!TestTrue(FString::Printf(TEXT("%s: the results card is laid out with its three pills"), *Where), Card.IsValid() && Card.Buttons.Num() == 3))
			{
				continue;
			}
			CheckClear(TEXT("results card"), Card.Card);
			TestTrue(FString::Printf(TEXT("%s: the card is inside the safe area (top %.0f, safe %.0f)"), *Where, Card.Card.Min.Y, L.Safe.Min.Y), Card.Card.Min.Y >= L.Safe.Min.Y - 0.5);
			TestTrue(FString::Printf(TEXT("%s: the card ends above the jump guide's pill (%.0f, pill from %.0f)"), *Where, Card.Card.Max.Y, Guide.Min.Y), Card.Card.Max.Y <= Guide.Min.Y);
			TestTrue(FString::Printf(TEXT("%s: Brock's bar is on the card"), *Where), Card.RivalBar.bIsValid && Card.Card.IsInside(Card.RivalBar.Min) && Card.Card.IsInside(Card.RivalBar.Max));
			// Readable at arm's length (PR #184 measured 7.5 pt captions here, #185 still 7 pt on the fullest card and
			// 4-5 pt between the sticks): on a phone, and in the phone preview window (1.5 Canvas pixels to the point,
			// as #184 measured), no text on the card is below the caption floor, the usual card or the fullest, in
			// either kite mode. A landscape phone lays the card out in two columns to get there.
			auto CheckText = [&](const TCHAR* Which, const FCareerCardGeometry& G)
			{
				for (int32 A = 0; A < G.TextBoxes.Num(); ++A)
				{
					const FBox2D& Box = G.TextBoxes[A];
					TestTrue(FString::Printf(TEXT("%s, %s card: line %d is on the card"), *Where, Which, A), G.Card.IsInside(Box.Min) && G.Card.IsInside(Box.Max));
					TestTrue(FString::Printf(TEXT("%s, %s card: line %d is above the pills"), *Where, Which, A), G.Buttons.Num() == 0 || Box.Max.Y <= G.Buttons[0].Min.Y);
					TestFalse(FString::Printf(TEXT("%s, %s card: line %d is clear of Brock's bar"), *Where, Which, A), G.RivalBar.bIsValid && Box.Intersect(G.RivalBar) && Box.Overlap(G.RivalBar).GetArea() > 1.0);
					for (int32 B = A + 1; B < G.TextBoxes.Num(); ++B)
					{
						TestFalse(FString::Printf(TEXT("%s, %s card: lines %d and %d do not overlap"), *Where, Which, A, B), Box.Intersect(G.TextBoxes[B]) && Box.Overlap(G.TextBoxes[B]).GetArea() > 1.0);
					}
				}
			};
			CheckText(TEXT("fullest"), Card);
			if (Case.bPlatformSafeZone || Case.View.Y < 700.0)
			{
				FCareerHUDInput UsualIn = In;
				UsualIn.CountingJumps.SetNum(1);
				UsualIn.TierNow = UsualIn.TierBefore;
				const FCareerCardGeometry Usual = CareerHUD::ComputeCard(CareerHUD::BuildView(UsualIn), L, MinH);
				CheckText(TEXT("usual"), Usual);
				// And with a crew line under the followers (CR5), the tallest the card gets.
				FCareerHUDInput CrewIn = In;
				CrewIn.CharacterName = TEXT("Coco");
				CrewIn.CharacterLine = TEXT("Golden. Somebody frame that, and get Brock to watch it twice.");
				const FCareerCardGeometry Crew = CareerHUD::ComputeCard(CareerHUD::BuildView(CrewIn), L, MinH);
				CheckText(TEXT("crew"), Crew);
				AddInfo(FString::Printf(TEXT("%s: results card smallest text: usual %.1f pt, fullest %.1f pt, with a crew line %.1f pt (%s)"), *Where,
					Usual.SmallestText / PixelsPerPoint, Card.SmallestText / PixelsPerPoint, Crew.SmallestText / PixelsPerPoint, Card.bTwoColumns ? TEXT("two columns") : TEXT("one column")));
				if (L.TypeLift > 0.0f)
				{
					for (const TPair<const TCHAR*, const FCareerCardGeometry*>& It : { TPair<const TCHAR*, const FCareerCardGeometry*>(TEXT("usual"), &Usual),
						TPair<const TCHAR*, const FCareerCardGeometry*>(TEXT("fullest"), &Card), TPair<const TCHAR*, const FCareerCardGeometry*>(TEXT("crew"), &Crew) })
					{
						const float Pt = It.Value->SmallestText / PixelsPerPoint;
						TestTrue(FString::Printf(TEXT("%s: the %s card's smallest text is at least %.1f pt (%.1f pt)"), *Where, It.Key, KiteHUDType::PhoneMinCaptionPt, Pt), Pt >= KiteHUDType::PhoneMinCaptionPt - 0.01f);
						TestTrue(FString::Printf(TEXT("%s: the %s card is laid out with its pills"), *Where, It.Key), It.Value->IsValid() && It.Value->Buttons.Num() == 3);
						if (It.Value->IsValid())
						{
							CheckClear(FString::Printf(TEXT("%s results card"), It.Key), It.Value->Card);
						}
					}
				}
			}
			for (int32 I = 0; I < Card.Buttons.Num(); ++I)
			{
				const FBox2D& B = Card.Buttons[I];
				TestTrue(FString::Printf(TEXT("%s: pill %d is at least 44 pt tall (%.1f pt)"), *Where, I, B.GetSize().Y / PixelsPerPoint), B.GetSize().Y / PixelsPerPoint >= 44.0 - 0.01);
				TestTrue(FString::Printf(TEXT("%s: pill %d is at least 44 pt wide (%.1f pt)"), *Where, I, B.GetSize().X / PixelsPerPoint), B.GetSize().X / PixelsPerPoint >= 44.0 - 0.01);
				TestTrue(FString::Printf(TEXT("%s: pill %d is on the card"), *Where, I), Card.Card.IsInside(B.Min) && Card.Card.IsInside(B.Max));
				TestTrue(FString::Printf(TEXT("%s: pill %d is under Brock's bar"), *Where, I), B.Min.Y >= Card.RivalBar.Max.Y);
				TestFalse(FString::Printf(TEXT("%s: pill %d overlaps no touch control"), *Where, I), L.OverlapsReserved(B));
				for (int32 J = I + 1; J < Card.Buttons.Num(); ++J)
				{
					TestFalse(FString::Printf(TEXT("%s: pills %d and %d are apart"), *Where, I, J), B.Intersect(Card.Buttons[J]) && B.Overlap(Card.Buttons[J]).GetArea() > 0.5);
				}
			}
		}
	}
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
