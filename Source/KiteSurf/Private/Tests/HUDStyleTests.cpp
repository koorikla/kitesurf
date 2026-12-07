// The riding HUD's look and feel (UI/KiteSurfHUDStyle.h): the debug overlay toggle, eased gauges, the
// callout and surge timing, the layout on desktop and touch screens, and the kite alert's priority.

#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "KiteSurfHUD.h"
#include "KiteRiderPawn.h"
#include "KiteComponent.h"
#include "BoardMovementComponent.h"
#include "WindComponent.h"
#include "KiteSurfUnits.h"
#include "UI/KiteSurfHUDStyle.h"

#if WITH_DEV_AUTOMATION_TESTS

// The FPS counter and the raw telemetry ("PULLED IN 50%", tension in N, the board state) are off the riding
// HUD by default and come back with kitesurf.HUD.Debug 1.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDDebugOverlayToggle, "KiteSurf.HUD.DebugOverlayToggle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDDebugOverlayToggle::RunTest(const FString& Parameters)
{
	const bool bWasOn = AKiteSurfHUD::IsDebugOverlayEnabled();
	AKiteSurfHUD::SetDebugOverlayEnabled(false);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteSurfHUD* HUD = World ? World->SpawnActor<AKiteSurfHUD>() : nullptr;
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	if (!TestTrue(TEXT("HUD and rider created"), HUD && Pawn))
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		AKiteSurfHUD::SetDebugOverlayEnabled(bWasOn);
		return false;
	}

	TestFalse(TEXT("The debug overlay is off"), AKiteSurfHUD::IsDebugOverlayEnabled());
	TestEqual(TEXT("Off, it shows nothing"), HUD->GetDebugOverlayLines().Num(), 0);

	AKiteSurfHUD::SetDebugOverlayEnabled(true);
	TestTrue(TEXT("The console variable turns it on"), AKiteSurfHUD::IsDebugOverlayEnabled());
	const TArray<FString> Lines = HUD->GetDebugOverlayLines();
	TestTrue(TEXT("On, it shows the frame rate first"), Lines.Num() > 0 && Lines[0].StartsWith(TEXT("FPS: ")));

	// With a rider, the telemetry the riding HUD no longer draws is all there.
	const FString Rider = FString::Join(AKiteSurfHUD::BuildDebugLines(Pawn, World), TEXT("\n"));
	UE_LOG(LogTemp, Log, TEXT("DebugOverlayToggle: the overlay reads\n%s"), *Rider);
	TestTrue(TEXT("the frame rate"), Rider.StartsWith(TEXT("FPS: ")));
	TestTrue(TEXT("the board state"), Rider.Contains(TEXT("STATE: ")));
	TestTrue(TEXT("the heading"), Rider.Contains(TEXT("HEADING: ")));
	TestTrue(TEXT("the line tension in N"), Rider.Contains(TEXT(" N   AZ ")));
	TestTrue(TEXT("the bar in percent"), Rider.Contains(TEXT("% sheeted in")));
	TestTrue(TEXT("the hook and how far the bar is pulled in"), Rider.Contains(TEXT("HOOKED   PULLED IN ")));

	AKiteSurfHUD::SetDebugOverlayEnabled(false);
	TestEqual(TEXT("Off again, nothing"), HUD->GetDebugOverlayLines().Num(), 0);

	World->DestroyWorld(false);
	AKiteSurfHUD::SetDebugOverlayEnabled(bWasOn);
	return true;
}

// Gauges ease with a half-life: the same curve at any frame rate, never past the target.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDEaseIsFrameRateIndependent, "KiteSurf.HUD.EaseIsFrameRateIndependent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDEaseIsFrameRateIndependent::RunTest(const FString& Parameters)
{
	const float HalfLife = 0.1f;
	TArray<float> Results;
	for (const float Hz : { 30.0f, 60.0f, 144.0f, 240.0f })
	{
		float Value = 0.0f;
		float Previous = Value;
		bool bMonotonic = true;
		bool bPast = false;
		const int32 Steps = FMath::RoundToInt(0.5f * Hz);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Value = KiteHUDEase::Towards(Value, 10.0f, 1.0f / Hz, HalfLife);
			bMonotonic &= Value > Previous;
			bPast |= Value > 10.0f;
			Previous = Value;
		}
		TestTrue(FString::Printf(TEXT("At %.0f Hz it rises every frame"), Hz), bMonotonic);
		TestFalse(FString::Printf(TEXT("At %.0f Hz it never passes the target"), Hz), bPast);
		Results.Add(Value);
	}
	// 0.5 s is 5 half-lives: 10 * (1 - 2^-5).
	const float Expected = 10.0f * (1.0f - FMath::Exp2(-5.0f));
	for (const float Result : Results)
	{
		TestNearlyEqual(TEXT("Every frame rate reaches the same value after 0.5 s"), Result, Expected, 1e-3f);
	}
	TestNearlyEqual(TEXT("One half-life closes half the gap"), KiteHUDEase::Towards(0.0f, 1.0f, HalfLife, HalfLife), 0.5f, 1e-5f);
	TestEqual(TEXT("A zero half-life snaps"), KiteHUDEase::Towards(3.0f, 7.0f, 0.016f, 0.0f), 7.0f);
	TestEqual(TEXT("No time, no motion (a paused game)"), KiteHUDEase::Towards(3.0f, 7.0f, 0.0f, HalfLife), 3.0f);

	// Angles go the short way round: from 170 to -170 through 180, not back through 0.
	const float Angle = KiteHUDEase::TowardsAngleDeg(170.0f, -170.0f, HalfLife, HalfLife);
	TestNearlyEqual(TEXT("Half way from 170 to -170 the short way is 180"), FMath::Abs(Angle), 180.0f, 1e-3f);
	TestNearlyEqual(TEXT("and from -10 to 30 it is 10"), KiteHUDEase::TowardsAngleDeg(-10.0f, 30.0f, HalfLife, HalfLife), 10.0f, 1e-3f);
	return true;
}

// The landed jump's callout pops in with an overshoot and settles; callouts fade in and out instead of blinking.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCalloutPopsAndFades, "KiteSurf.HUD.CalloutPopsAndFades", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDCalloutPopsAndFades::RunTest(const FString& Parameters)
{
	TestNearlyEqual(TEXT("The pop starts small"), KiteHUDEase::PopScale(0.0f), 0.6f, 1e-4f);
	float Peak = 0.0f;
	for (float Age = 0.0f; Age < 0.35f; Age += 0.005f)
	{
		Peak = FMath::Max(Peak, KiteHUDEase::PopScale(Age));
	}
	TestTrue(FString::Printf(TEXT("It overshoots on the way (peak %.3f)"), Peak), Peak > 1.03f && Peak < 1.2f);
	TestEqual(TEXT("and has settled at full size by 0.35 s"), KiteHUDEase::PopScale(0.35f), 1.0f);
	TestEqual(TEXT("and stays there"), KiteHUDEase::PopScale(2.0f), 1.0f);
	TestNearlyEqual(TEXT("OutBack runs 0 to 1"), KiteHUDEase::OutBack(0.0f), 0.0f, 1e-5f);
	TestNearlyEqual(TEXT("OutBack ends at 1"), KiteHUDEase::OutBack(1.0f), 1.0f, 1e-5f);

	const float Life = 4.0f;
	TestEqual(TEXT("A callout is invisible as it starts"), KiteHUDEase::CalloutAlpha(0.0f, Life), 0.0f);
	TestEqual(TEXT("fully visible in the middle"), KiteHUDEase::CalloutAlpha(2.0f, Life), 1.0f);
	TestNearlyEqual(TEXT("half faded a quarter second before the end"), KiteHUDEase::CalloutAlpha(Life - 0.25f, Life), 0.5f, 1e-4f);
	TestEqual(TEXT("and gone at the end"), KiteHUDEase::CalloutAlpha(Life, Life), 0.0f);
	return true;
}

// The power surge pulse fires once on a fast rise in line tension, decays, and does not flicker on a high
// steady pull or a slow climb.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDPowerSurgeFiresOnRise, "KiteSurf.HUD.PowerSurgeFiresOnRise", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDPowerSurgeFiresOnRise::RunTest(const FString& Parameters)
{
	for (const float Hz : { 30.0f, 60.0f, 120.0f })
	{
		const float Dt = 1.0f / Hz;
		FKiteHUDPowerSurge Surge;
		for (float T = 0.0f; T < 2.0f; T += Dt)
		{
			Surge.Update(0.5f, Dt);
		}
		TestEqual(FString::Printf(TEXT("%.0f Hz: a steady pull is no surge"), Hz), Surge.GetSurgeCount(), 0);

		// A gust: 0.3 to 0.8 in 0.1 s.
		for (float T = 0.0f; T < 1.0f; T += Dt)
		{
			Surge.Update(0.3f, Dt);
		}
		float Peak = 0.0f;
		for (float T = 0.0f; T <= 0.1f + 1e-4f; T += Dt)
		{
			Peak = FMath::Max(Peak, Surge.Update(FMath::Lerp(0.3f, 0.8f, T / 0.1f), Dt));
		}
		TestEqual(FString::Printf(TEXT("%.0f Hz: the gust fires one surge"), Hz), Surge.GetSurgeCount(), 1);
		TestTrue(FString::Printf(TEXT("%.0f Hz: the pulse goes to full (%.2f)"), Hz, Peak), Peak > 0.9f);

		// Holding the high pull: no more surges, and the pulse dies away.
		for (float T = 0.0f; T < 2.0f; T += Dt)
		{
			Surge.Update(0.8f, Dt);
		}
		TestEqual(FString::Printf(TEXT("%.0f Hz: holding it fires nothing more"), Hz), Surge.GetSurgeCount(), 1);
		TestEqual(FString::Printf(TEXT("%.0f Hz: the pulse has gone"), Hz), Surge.GetPulse(), 0.0f);

		// A slow climb over five seconds is the rider powering up, not a surge.
		FKiteHUDPowerSurge Slow;
		for (float T = 0.0f; T < 5.0f; T += Dt)
		{
			Slow.Update(FMath::Lerp(0.1f, 0.9f, T / 5.0f), Dt);
		}
		TestEqual(FString::Printf(TEXT("%.0f Hz: a slow climb is no surge"), Hz), Slow.GetSurgeCount(), 0);
	}
	return true;
}

namespace HUDStyleTestsPrivate
{
	bool Inside(const FBox2D& Inner, const FBox2D& Outer)
	{
		const float Slack = 0.5f;
		return Inner.Min.X >= Outer.Min.X - Slack && Inner.Min.Y >= Outer.Min.Y - Slack && Inner.Max.X <= Outer.Max.X + Slack && Inner.Max.Y <= Outer.Max.Y + Slack;
	}

	bool Overlap(const FBox2D& A, const FBox2D& B)
	{
		return A.Min.X < B.Max.X && B.Min.X < A.Max.X && A.Min.Y < B.Max.Y && B.Min.Y < A.Max.Y;
	}
}

// The layout keeps every gauge inside the safe area, apart from the others, and, on a touch screen, out of
// the bottom corners kept for the thumbs; it is drawn larger on a phone than its share of a monitor would be.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDLayoutFitsScreens, "KiteSurf.HUD.LayoutFitsScreens", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDLayoutFitsScreens::RunTest(const FString& Parameters)
{
	using namespace HUDStyleTestsPrivate;
	struct FCase { FVector2D Size; bool bTouch; FMargin Inset; const TCHAR* Name; };
	const FCase Cases[] = {
		{ FVector2D(1920, 1080), false, FMargin(0), TEXT("1080p") },
		{ FVector2D(1600, 900), false, FMargin(0), TEXT("1600x900 window") },
		{ FVector2D(1280, 720), false, FMargin(0), TEXT("720p") },
		{ FVector2D(2560, 1440), false, FMargin(0), TEXT("1440p") },
		{ FVector2D(3440, 1440), false, FMargin(0), TEXT("ultrawide") },
		{ FVector2D(1311, 603), false, FMargin(0), TEXT("a phone-shaped desktop window") },
		{ FVector2D(2622, 1206), true, FMargin(0), TEXT("iPhone 15 Pro, no safe zone reported") },
		{ FVector2D(2368, 1143), true, FMargin(177, 0, 177, 63), TEXT("iPhone 15 Pro, Canvas inside the safe zone") },
		{ FVector2D(1311, 603), true, FMargin(0), TEXT("iPhone preview at half size") },
		{ FVector2D(2796, 1290), true, FMargin(0), TEXT("iPhone Pro Max") },
		{ FVector2D(2388, 1668), true, FMargin(0), TEXT("iPad Pro 11") },
		{ FVector2D(2732, 2048), true, FMargin(0), TEXT("iPad Pro 12.9") },
	};
	for (const FCase& Case : Cases)
	{
		const FKiteHUDLayout L = FKiteHUDLayout::Compute(Case.Size, Case.Inset, Case.bTouch);
		const FBox2D Screen(FVector2D::ZeroVector, Case.Size);
		TestTrue(FString::Printf(TEXT("%s: the safe area is on the screen"), Case.Name), Inside(L.Safe, Screen) && L.Safe.GetSize().X > 0.0f && L.Safe.GetSize().Y > 0.0f);
		const TArray<FBox2D> Boxes = L.GetGaugeBoxes();
		const TCHAR* Names[] = { TEXT("speed"), TEXT("wind dial"), TEXT("wind window"), TEXT("power ring") };
		for (int32 I = 0; I < Boxes.Num(); ++I)
		{
			TestTrue(FString::Printf(TEXT("%s: the %s is inside the safe area"), Case.Name, Names[I]), Inside(Boxes[I], L.Safe));
			for (int32 J = I + 1; J < Boxes.Num(); ++J)
			{
				TestFalse(FString::Printf(TEXT("%s: the %s and the %s do not overlap"), Case.Name, Names[I], Names[J]), Overlap(Boxes[I], Boxes[J]));
			}
			if (Case.bTouch)
			{
				TestFalse(FString::Printf(TEXT("%s: the %s keeps out of the left thumb's corner"), Case.Name, Names[I]), Overlap(Boxes[I], L.TouchLeft));
				TestFalse(FString::Printf(TEXT("%s: the %s keeps out of the right thumb's corner"), Case.Name, Names[I]), Overlap(Boxes[I], L.TouchRight));
			}
		}
		TestTrue(FString::Printf(TEXT("%s: a quarter of the width is left between the columns for centred cards"), Case.Name), L.CentreRight - L.CentreLeft >= 0.25f * Case.Size.X);
		if (Case.bTouch)
		{
			// The sides of a phone have the notch and the rounded corners: at least 6.5% of the screen's
			// width from its edge, counting what the safe zone already took off the Canvas.
			const float FullW = Case.Size.X + Case.Inset.Left + Case.Inset.Right;
			TestTrue(FString::Printf(TEXT("%s: clear of the notch side"), Case.Name), Case.Inset.Left + L.Safe.Min.X >= 0.065f * FullW - 0.5f);
			TestTrue(FString::Printf(TEXT("%s: the bottom corners are kept"), Case.Name), L.TouchLeft.GetArea() > 0.0f && L.TouchRight.GetArea() > 0.0f);
			const FKiteHUDLayout Desktop = FKiteHUDLayout::Compute(Case.Size, Case.Inset, false);
			TestTrue(FString::Printf(TEXT("%s: drawn larger than the same screen's desktop layout (%.2f > %.2f)"), Case.Name, L.Scale, Desktop.Scale), L.Scale > Desktop.Scale);
		}
		else
		{
			TestEqual(FString::Printf(TEXT("%s: no corners kept on a desktop"), Case.Name), L.TouchLeft.GetArea(), 0.0);
		}
	}
	TestNearlyEqual(TEXT("At 1080p the design is drawn at its own size"), FKiteHUDLayout::Compute(FVector2D(1920, 1080), FMargin(0), false).Scale, 1.0f, 1e-4f);
	TestNearlyEqual(TEXT("and the player's HUD scale multiplies it"), FKiteHUDLayout::Compute(FVector2D(1920, 1080), FMargin(0), false, 1.25f).Scale, 1.25f, 1e-4f);
	return true;
}

// PR #184 measured the HUD's captions at about 7.5 pt on an iPhone 17 Pro: too small at arm's length. On a
// phone the small sizes are lifted (KiteHUDType::PhoneLift); a tablet and a desktop keep their sizes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDPhoneTextIsReadable, "KiteSurf.HUD.PhoneTextIsReadable", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDPhoneTextIsReadable::RunTest(const FString& Parameters)
{
	// Canvas size, the safe zone already off it, Canvas pixels to the point, touch layout, lifted.
	struct FCase { FVector2D Canvas; FMargin Inset; float PixelsPerPoint; bool bTouch; bool bLifted; const TCHAR* Name; };
	const FCase Cases[] = {
		{ FVector2D(2268, 1143), FMargin(177, 0, 177, 63), 3.0f, true, true, TEXT("iPhone 17 Pro, Canvas inside the safe zone") },
		{ FVector2D(2622, 1206), FMargin(0), 3.0f, true, true, TEXT("iPhone 17 Pro, no safe zone reported") },
		// A 1311x603 window on the 4K screen at scale 2 is the phone's 2622x1206 pixels: 1.5 Canvas pixels to the point.
		{ FVector2D(1311, 603), FMargin(0), 1.5f, true, true, TEXT("phone preview window") },
		{ FVector2D(2752, 1976), FMargin(0, 48, 0, 40), 2.0f, true, false, TEXT("iPad Pro 13") },
		{ FVector2D(1920, 1080), FMargin(0), 1.0f, false, false, TEXT("desktop 1080p") },
	};
	for (const FCase& Case : Cases)
	{
		const FKiteHUDLayout L = FKiteHUDLayout::Compute(Case.Canvas, Case.Inset, Case.bTouch);
		const float CaptionPt = L.Type(KiteHUDType::Caption) / Case.PixelsPerPoint;
		const float BodyPt = L.Type(KiteHUDType::Body) / Case.PixelsPerPoint;
		AddInfo(FString::Printf(TEXT("%s: scale %.2f, lift %.2f, caption %.1f px (%.1f pt), body %.1f px (%.1f pt)"), Case.Name, L.Scale, L.TypeLift, L.Type(KiteHUDType::Caption), CaptionPt, L.Type(KiteHUDType::Body), BodyPt));
		TestEqual(FString::Printf(TEXT("%s: small type lifted"), Case.Name), L.TypeLift > 0.0f, Case.bLifted);
		if (Case.bTouch)
		{
			TestTrue(FString::Printf(TEXT("%s: captions are at least %.1f pt (%.1f)"), Case.Name, KiteHUDType::PhoneMinCaptionPt, CaptionPt), CaptionPt >= KiteHUDType::PhoneMinCaptionPt);
			TestTrue(FString::Printf(TEXT("%s: body text is at least %.1f pt (%.1f)"), Case.Name, KiteHUDType::PhoneMinBodyPt, BodyPt), BodyPt >= KiteHUDType::PhoneMinBodyPt);
		}
		else
		{
			TestNearlyEqual(FString::Printf(TEXT("%s: the desktop keeps its type sizes"), Case.Name), L.Type(KiteHUDType::Caption), L.Px(KiteHUDType::Caption), 1e-4f);
		}
		// The order of the scale is kept: caption < body < title < gauge, and the big numbers are not touched.
		TestTrue(FString::Printf(TEXT("%s: the type scale keeps its order"), Case.Name), L.Type(KiteHUDType::Caption) < L.Type(KiteHUDType::Body) && L.Type(KiteHUDType::Body) < L.Type(KiteHUDType::Title) && L.Type(KiteHUDType::Title) < L.Type(KiteHUDType::Gauge));
		TestNearlyEqual(FString::Printf(TEXT("%s: Big is not lifted"), Case.Name), L.Type(KiteHUDType::Big), L.Px(KiteHUDType::Big), 1e-4f);
	}
	return true;
}

// The HUD's zones on one grid: the left cluster (speed card and wind dial in one row on the top edge, the
// same height), the power ring on the right, the centre band between them. On a desktop the wind window and
// the power ring stand on the bottom edge in the corners; on a touch screen they move up (the window under
// the speed card, the power ring top right) so the bottom corners stay for the thumbs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDZonesOnOneGrid, "KiteSurf.HUD.ZonesOnOneGrid", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDZonesOnOneGrid::RunTest(const FString& Parameters)
{
	struct FCase { FVector2D Size; bool bTouch; const TCHAR* Name; };
	const FCase Cases[] = {
		{ FVector2D(1920, 1080), false, TEXT("1080p") },
		{ FVector2D(1600, 900), false, TEXT("1600x900 window") },
		{ FVector2D(3440, 1440), false, TEXT("ultrawide") },
		{ FVector2D(1311, 603), true, TEXT("iPhone preview") },
		{ FVector2D(1180, 820), true, TEXT("iPad preview") },
	};
	for (const FCase& Case : Cases)
	{
		const FKiteHUDLayout L = FKiteHUDLayout::Compute(Case.Size, FMargin(0), Case.bTouch);
		const float Top = static_cast<float>(L.Safe.Min.Y);
		const float Glass = L.CompassRadius + L.Px(8.0f);
		const float Gap = L.Px(KiteHUDGrid::Gap);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the speed card is on the top edge"), Case.Name), static_cast<float>(L.SpeedBox.Min.Y), Top, 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the wind dial's glass is on the top edge"), Case.Name), static_cast<float>(L.CompassCentre.Y) - Glass, Top, 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: and as tall as the speed card"), Case.Name), 2.0f * Glass, static_cast<float>(L.SpeedBox.GetSize().Y), 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: one grid gap from the speed card to the dial"), Case.Name), static_cast<float>(L.CompassCentre.X) - Glass - static_cast<float>(L.SpeedBox.Max.X), Gap, 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the left cluster starts at the safe area's left edge with no touch controls"), Case.Name), L.ClusterLeft, static_cast<float>(L.Safe.Min.X), 0.01f);
		TestTrue(*FString::Printf(TEXT("%s: the power ring is on the right"), Case.Name), FMath::IsNearlyEqual(L.PowerBox.Max.X, L.Safe.Max.X, 0.01));
		TestTrue(*FString::Printf(TEXT("%s: the centre band runs between the left cluster and the power ring"), Case.Name),
			L.CentreLeft > L.CompassBox.Max.X && L.CentreLeft > L.SpeedBox.Max.X && L.CentreRight < L.PowerBox.Min.X && L.CentreRight - L.CentreLeft >= 0.25f * Case.Size.X);
		if (Case.bTouch)
		{
			TestNearlyEqual(*FString::Printf(TEXT("%s: the power ring shares the top edge"), Case.Name), static_cast<float>(L.PowerBox.Min.Y), Top, 0.01f);
			TestTrue(*FString::Printf(TEXT("%s: the wind window is one gap under the speed card, on its left edge"), Case.Name),
				FMath::IsNearlyEqual(L.WindowBox.Min.X, L.SpeedBox.Min.X, 0.01) && FMath::IsNearlyEqual(L.WindowBox.Min.Y, FMath::Max(L.SpeedBox.Max.Y, L.CompassBox.Max.Y) + Gap, 0.01));
		}
		else
		{
			TestTrue(*FString::Printf(TEXT("%s: the wind window stands on the bottom edge on the left"), Case.Name),
				FMath::IsNearlyEqual(L.WindowBox.Max.Y, L.Safe.Max.Y, 0.01) && FMath::IsNearlyEqual(L.WindowBox.Min.X, L.Safe.Min.X, 0.01));
			TestTrue(*FString::Printf(TEXT("%s: the power ring stands on the bottom edge"), Case.Name), FMath::IsNearlyEqual(L.PowerBox.Max.Y, L.Safe.Max.Y, 0.01));
		}
	}
	return true;
}

// The kite alert under the rider names the one thing that matters most.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDKiteAlertPriority, "KiteSurf.HUD.KiteAlertPriority", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDKiteAlertPriority::RunTest(const FString& Parameters)
{
	FLinearColor Color;
	TestTrue(TEXT("A kite that just flies needs no alert"), AKiteSurfHUD::FormatKiteAlert(false, true, false, 0.0f, 0).IsEmpty());
	TestEqual(TEXT("Down, it counts the relaunch"), AKiteSurfHUD::FormatKiteAlert(true, false, true, 2.3f, 2, &Color), FString(TEXT("KITE DOWN  ·  relaunch in 3 s or steer")));
	TestEqual(TEXT("in red"), Color, KiteHUDPalette::Danger);
	TestEqual(TEXT("Slack lines beat a stall"), AKiteSurfHUD::FormatKiteAlert(false, false, true, 0.0f, 0), FString(TEXT("LINES SLACK  ·  kite falling")));
	TestEqual(TEXT("A stall beats a loop"), AKiteSurfHUD::FormatKiteAlert(false, true, true, 0.0f, 1, &Color), FString(TEXT("KITE STALLED  ·  sheet out")));
	TestEqual(TEXT("in amber"), Color, KiteHUDPalette::Warn);
	TestEqual(TEXT("A loop is counted"), AKiteSurfHUD::FormatKiteAlert(false, true, false, 0.0f, 2), FString(TEXT("KITE LOOP x2")));
	return true;
}

// The gauges read the rider: the first read snaps, then they glide towards a change instead of jumping.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDGaugesEaseTowardsRider, "KiteSurf.HUD.GaugesEaseTowardsRider", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfHUDGaugesEaseTowardsRider::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteSurfHUD* HUD = World ? World->SpawnActor<AKiteSurfHUD>() : nullptr;
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	UBoardMovementComponent* Board = Pawn ? Pawn->GetBoardMovement() : nullptr;
	if (!TestTrue(TEXT("HUD, rider and board created"), HUD && Board))
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	const float Frame = 1.0f / 60.0f;
	TestFalse(TEXT("No reading before the first update"), HUD->GetGauges().bValid);

	Board->Velocity = FVector(KiteUnits::KnotsToCmS(10.0f), 0.0f, 0.0f);
	HUD->UpdateGauges(Pawn, Frame);
	TestTrue(TEXT("Read"), HUD->GetGauges().bValid);
	const float FirstRead = HUD->GetGauges().SpeedKnots;
	TestNearlyEqual(TEXT("The first read snaps to the board's speed (kn)"), FirstRead, AKiteSurfHUD::CmPerSecToKnots(Pawn->GetBoardVelocity().Size2D()), 0.01f);
	TestTrue(TEXT("The wind reads its strength (kn)"), HUD->GetGauges().WindKnots > 1.0f);
	TestTrue(TEXT("The 1 g tick sits inside the power scale"), HUD->GetGauges().RiderWeightFraction > 0.3f && HUD->GetGauges().RiderWeightFraction < 1.0f);

	// The board speeds up: the speed glides up over a few frames, not in one.
	Board->Velocity = FVector(KiteUnits::KnotsToCmS(20.0f), 0.0f, 0.0f);
	const float Target = AKiteSurfHUD::CmPerSecToKnots(Pawn->GetBoardVelocity().Size2D());
	HUD->UpdateGauges(Pawn, Frame);
	const float OneFrame = HUD->GetGauges().SpeedKnots;
	TestTrue(FString::Printf(TEXT("After one frame it has moved part way (%.2f kn of %.2f to %.2f)"), OneFrame, FirstRead, Target), OneFrame > FirstRead + 0.1f && OneFrame < Target - 1.0f);
	for (int32 Step = 0; Step < 60; ++Step)
	{
		Board->Velocity = FVector(KiteUnits::KnotsToCmS(20.0f), 0.0f, 0.0f);
		HUD->UpdateGauges(Pawn, Frame);
	}
	TestNearlyEqual(TEXT("A second later it reads the new speed (kn)"), HUD->GetGauges().SpeedKnots, Target, 0.05f);

	HUD->UpdateGauges(nullptr, Frame);
	TestFalse(TEXT("With no rider the reading is dropped, so the next one snaps"), HUD->GetGauges().bValid);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
