#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "InputActionValue.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurf.h"
#include "KiteSurfGameMode.h"
#include "KiteGear.h"
#include "KiteMotionBar.h"
#include "UI/KiteSurfTouchInput.h"
#include "WindComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// The right stick and the bar (player feedback: "riding feels clunky; at full stick the bar should
// be at about 45 degrees, for sudden moves"). The stick is the bar with no smoothing, a stick at its
// edge is the whole bar, and the kite answers a full bar within the measured dead time and winds
// into the turn quickly after it.

namespace SteeringResponse
{
	const float KnotCmS = 51.44f;
	const float FrameSeconds = 1.0f / 60.0f;

	/** A rider planing in steady 20 kn, the kite where the ride start puts it, the bar at the middle where the player's spring rests it. */
	struct FFixture
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UKiteComponent* Kite = nullptr;

		explicit FFixture(float Sheet, float WindKnots = 20.0f)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			Kite = Pawn ? Pawn->GetKite() : nullptr;
			if (Kite)
			{
				if (UWindComponent* Wind = Pawn->GetWind())
				{
					Wind->BaseWind = FVector(WindKnots * KnotCmS, 0.0f, 0.0f);
					Wind->GustStrength = 0.0f;
					Wind->DirectionDriftDeg = 0.0f;
				}
				AKiteSurfGameMode::InitializeRide(Pawn, 12.0f * KnotCmS, 1.0f);
				Kite->bParkHoldAssist = true;
				Pawn->SheetKite(Sheet);
			}
		}

		~FFixture()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}

		bool IsValid() const { return Pawn && Kite; }

		void Simulate(float Seconds, float DeltaTime = FrameSeconds)
		{
			const int32 Frames = FMath::RoundToInt(Seconds / DeltaTime);
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				Pawn->Tick(DeltaTime);
			}
		}

		/** The kite's turn rate in the last fixed step (deg/s, + to the right). */
		float TurnRateDegS() const { return Kite->GetLastStepTurnDeg() / FMath::Max(Pawn->SimStepSeconds, KINDA_SMALL_NUMBER); }
	};

	/** What a held bar did to the kite, measured from the frame the bar moved. */
	struct FResponse
	{
		float FullAppliedSeconds = -1.0f; // |applied steer| first >= 0.95 the bar's way
		float TurnsItsWaySeconds = -1.0f; // the turn rate first goes the bar's way at more than 30 deg/s
		float RateAt03 = 0.0f;            // turn rate the bar's way at 0.3 s (deg/s)
		float RateAt04 = 0.0f;            // and at 0.4 s
		float PeakRate = 0.0f;            // the most turn rate the bar's way (deg/s)
		bool bCrashed = false;
		bool bFinite = true;
	};

	/** Puts the bar at Steer through the steer action, as the right stick does, and flies on for Seconds. */
	FResponse HoldStick(FFixture& F, float StickX, float Seconds, float DeltaTime = FrameSeconds)
	{
		FResponse R;
		F.Pawn->OnSteerTriggered(FInputActionValue(StickX));
		const float Side = FMath::Sign(StickX);
		const int32 Frames = FMath::RoundToInt(Seconds / DeltaTime);
		for (int32 Frame = 1; Frame <= Frames; ++Frame)
		{
			F.Pawn->Tick(DeltaTime);
			const float Time = Frame * DeltaTime;
			const float Rate = F.TurnRateDegS() * Side;
			if (R.FullAppliedSeconds < 0.0f && F.Kite->GetAppliedSteer() * Side >= 0.95f)
			{
				R.FullAppliedSeconds = Time;
			}
			if (R.TurnsItsWaySeconds < 0.0f && Rate > 30.0f)
			{
				R.TurnsItsWaySeconds = Time;
			}
			if (FMath::IsNearlyEqual(Time, 0.3f, 0.5f * DeltaTime))
			{
				R.RateAt03 = Rate;
			}
			if (FMath::IsNearlyEqual(Time, 0.4f, 0.5f * DeltaTime))
			{
				R.RateAt04 = Rate;
			}
			R.PeakRate = FMath::Max(R.PeakRate, Rate);
			R.bCrashed |= F.Kite->IsCrashed();
			R.bFinite &= !F.Kite->GetKiteWorldPosition().ContainsNaN() && FMath::IsFinite(Rate);
		}
		return R;
	}

	/**
	 * The bar's dead time and depower coupling as they were before the feel epic: 0.15 s with the bar
	 * right in, 0.3 s more right out, linear over the whole throw (0.30 s at the middle), and the turn
	 * rate falling to 0.45 right out over the whole throw.
	 */
	void UseSteeringBeforeTheFeelEpic(UKiteComponent* Kite)
	{
		Kite->SteeringDeadTimeSeconds = 0.15f;
		Kite->DepoweredDeadTimeExtraSeconds = 0.3f;
		Kite->DepoweredDeadTimeExponent = 1.0f;
		Kite->DepoweredTurnRateFactor = 0.45f;
		Kite->FullSteeringSheet = 1.0f;
	}

	/** Angle between the drawn bar's span (left end to right end) and another span (deg). */
	float AngleBetweenDeg(const FVector& A, const FVector& B)
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.GetSafeNormal(), B.GetSafeNormal()), -1.0f, 1.0f)));
	}

	FVector BarSpan(const UKiteComponent* Kite)
	{
		return Kite->GetBarEndWorldPosition(false) - Kite->GetBarEndWorldPosition(true);
	}
}

// The stick's response: a dead zone for rest drift, the whole bar from 0.9 of the travel out, linear
// between, and the keys' +-1 unchanged.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSteeringStickShape, "KiteSurf.Steering.StickShape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSteeringStickShape::RunTest(const FString& Parameters)
{
	const float Dead = 0.08f;
	const float Full = 0.9f;
	TestEqual(TEXT("A resting stick does not steer"), AKiteRiderPawn::ShapeStickSteer(0.05f, Dead, Full), 0.0f);
	TestEqual(TEXT("nor does one just inside the dead zone the other way"), AKiteRiderPawn::ShapeStickSteer(-0.079f, Dead, Full), 0.0f);
	TestEqual(TEXT("The stick at 0.9 of its travel is the whole bar"), AKiteRiderPawn::ShapeStickSteer(0.9f, Dead, Full), 1.0f);
	TestEqual(TEXT("and so is anything past it (a round gate, a thumb a little off the horizontal)"), AKiteRiderPawn::ShapeStickSteer(0.95f, Dead, Full), 1.0f);
	TestEqual(TEXT("both ways"), AKiteRiderPawn::ShapeStickSteer(-0.93f, Dead, Full), -1.0f);
	TestEqual(TEXT("The keys' full bar stays the full bar"), AKiteRiderPawn::ShapeStickSteer(1.0f, Dead, Full), 1.0f);
	TestEqual(TEXT("both ways"), AKiteRiderPawn::ShapeStickSteer(-1.0f, Dead, Full), -1.0f);
	TestNearlyEqual(TEXT("In between it is linear from the dead zone to the full bar"), AKiteRiderPawn::ShapeStickSteer(0.49f, Dead, Full), 0.5f, 0.001f);
	float Previous = 0.0f;
	bool bRises = true;
	for (float X = 0.09f; X <= 0.9f; X += 0.01f)
	{
		const float Shaped = AKiteRiderPawn::ShapeStickSteer(X, Dead, Full);
		bRises &= Shaped > Previous;
		Previous = Shaped;
	}
	TestTrue(TEXT("and rises strictly with the stick from the dead zone to the full bar"), bRises);
	TestNearlyEqual(TEXT("Odd: left is right mirrored"), AKiteRiderPawn::ShapeStickSteer(-0.6f, Dead, Full), -AKiteRiderPawn::ShapeStickSteer(0.6f, Dead, Full), 1e-6f);

	SteeringResponse::FFixture F(0.5f);
	TestTrue(TEXT("Fixture created"), F.IsValid());
	if (!F.IsValid())
	{
		return false;
	}
	TestEqual(TEXT("The pawn's defaults are those"), F.Pawn->StickSteerDeadZone, Dead);
	TestEqual(TEXT("(full bar at)"), F.Pawn->StickSteerFullBarAt, Full);
	return true;
}

// Full stick is the full bar at once: the steering is 1 and the drawn bar is turned 45 deg on the
// frame the stick gets there, and back level on the frame it is let go.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSteeringFullStickIsFullBar, "KiteSurf.Steering.FullStickIsFullBar", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSteeringFullStickIsFullBar::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	FFixture F(0.5f);
	TestTrue(TEXT("Fixture created"), F.IsValid());
	if (!F.IsValid())
	{
		return false;
	}
	F.Simulate(1.0f);
	const FVector LevelSpan = BarSpan(F.Kite);

	TestEqual(TEXT("The bar turns 45 deg at full steering"), AKiteRiderPawn::FullBarTiltDeg, 45.0f);
	F.Pawn->OnSteerTriggered(FInputActionValue(0.92f));
	TestEqual(TEXT("A stick at its edge is the full bar the moment it gets there"), F.Pawn->GetCurrentSteerInput(), 1.0f);
	TestEqual(TEXT("and the bar is turned all the way"), F.Pawn->GetBarTiltDeg(), 45.0f);
	F.Pawn->Tick(FrameSeconds);
	const FVector RightSpan = BarSpan(F.Kite);
	const float RightDeg = AngleBetweenDeg(LevelSpan, RightSpan);
	TestNearlyEqual(TEXT("The drawn bar is turned 45 deg one frame (17 ms) later (deg)"), RightDeg, 45.0f, 2.0f);

	F.Pawn->OnSteerTriggered(FInputActionValue(-1.0f));
	F.Pawn->Tick(FrameSeconds);
	const FVector LeftSpan = BarSpan(F.Kite);
	TestEqual(TEXT("Full the other way is the full bar the other way"), F.Pawn->GetBarTiltDeg(), -45.0f);
	TestNearlyEqual(TEXT("and the drawn bar goes through 90 deg in one frame (deg)"), AngleBetweenDeg(RightSpan, LeftSpan), 90.0f, 3.0f);

	F.Pawn->OnSteerTriggered(FInputActionValue(0.0f));
	F.Pawn->Tick(FrameSeconds);
	TestEqual(TEXT("Let go, the bar is level at once"), F.Pawn->GetBarTiltDeg(), 0.0f);
	TestNearlyEqual(TEXT("and drawn level (deg)"), AngleBetweenDeg(LevelSpan, BarSpan(F.Kite)), 0.0f, 3.0f);

	F.Pawn->OnSteerTriggered(FInputActionValue(0.49f));
	TestNearlyEqual(TEXT("Half the stick's travel past the dead zone is half the bar (deg)"), F.Pawn->GetBarTiltDeg(), 22.5f, 0.1f);
	return true;
}

// From the bar's middle, where the player rests it, a full stick reaches the kite within its dead
// time (0.04 s, the same as with the bar right in; before the feel epic it was 0.30 s at the middle
// and 0.15 s right in) and the kite is turning its way well before it did. Each case is flown twice:
// as now, and with the steering of before (UseSteeringBeforeTheFeelEpic).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSteeringFullBarBitesQuickly, "KiteSurf.Steering.FullBarBitesQuickly", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSteeringFullBarBitesQuickly::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	for (const float Sheet : { 0.5f, 1.0f })
	{
		for (const float Stick : { 1.0f, -1.0f })
		{
			FResponse R[2];
			float DeadTime[2] = {};
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const bool bBefore = Index == 1;
				FFixture F(Sheet);
				TestTrue(TEXT("Fixture created"), F.IsValid());
				if (!F.IsValid())
				{
					return false;
				}
				if (bBefore)
				{
					UseSteeringBeforeTheFeelEpic(F.Kite);
				}
				F.Simulate(3.0f);
				const float ClockDeg = F.Kite->GetClockDeg();
				DeadTime[Index] = F.Kite->GetSteeringDeadTimeSeconds();
				R[Index] = HoldStick(F, Stick, 1.0f);
				UE_LOG(LogKiteSurf, Display, TEXT("FullBarBitesQuickly (%s): sheet %.1f, stick %+.0f from clock %.0f: dead time %.3f s, full applied steer at %.3f s, turning its way at %.3f s, %.0f deg/s at 0.3 s, %.0f at 0.4 s, peak %.0f deg/s"),
					bBefore ? TEXT("before") : TEXT("now"), Sheet, Stick, ClockDeg, DeadTime[Index], R[Index].FullAppliedSeconds, R[Index].TurnsItsWaySeconds, R[Index].RateAt03, R[Index].RateAt04, R[Index].PeakRate);
				TestTrue(TEXT("Nothing blows up"), R[Index].bFinite);
			}
			const FResponse& Now = R[0];
			const FResponse& Before = R[1];
			const FString What = FString::Printf(TEXT("Sheet %.1f, stick %+.0f"), Sheet, Stick);
			TestTrue(FString::Printf(TEXT("%s: the full bar reaches the kite at its dead time, within two frames (%.3f s, dead time %.3f s)"), *What, Now.FullAppliedSeconds, DeadTime[0]),
				Now.FullAppliedSeconds >= DeadTime[0] - KINDA_SMALL_NUMBER && Now.FullAppliedSeconds <= DeadTime[0] + 2.0f * FrameSeconds + KINDA_SMALL_NUMBER);
			TestTrue(FString::Printf(TEXT("%s: and is turning its way 0.1 s after it at most (%.3f s)"), *What, Now.TurnsItsWaySeconds),
				Now.TurnsItsWaySeconds > 0.0f && Now.TurnsItsWaySeconds <= DeadTime[0] + 0.1f);
			if (Sheet < 1.0f)
			{
				TestNearlyEqual(TEXT("At the bar's middle the dead time is the bar-in 0.04 s (s)"), DeadTime[0], 0.04f, 0.001f);
				TestNearlyEqual(TEXT("where it was 0.30 s (s)"), DeadTime[1], 0.30f, 0.001f);
				TestTrue(FString::Printf(TEXT("%s: the kite turns its way at least 0.2 s sooner than before (%.3f s against %.3f s)"), *What, Now.TurnsItsWaySeconds, Before.TurnsItsWaySeconds),
					Now.TurnsItsWaySeconds <= Before.TurnsItsWaySeconds - 0.2f);
				TestTrue(FString::Printf(TEXT("%s: at 0.3 s it turns at least 40 deg/s, where before it had not started (%.0f against %.0f deg/s)"), *What, Now.RateAt03, Before.RateAt03),
					Now.RateAt03 >= 40.0f && Before.RateAt03 < 20.0f);
				TestTrue(FString::Printf(TEXT("%s: and at 0.4 s at least 70%% of the most it reaches in the first second (%.0f of %.0f deg/s)"), *What, Now.RateAt04, Now.PeakRate),
					Now.RateAt04 >= 0.7f * Now.PeakRate);
			}
			else
			{
				TestNearlyEqual(TEXT("Bar right in the dead time is 0.04 s (s)"), DeadTime[0], 0.04f, 0.001f);
				TestTrue(FString::Printf(TEXT("%s: bar right in, the kite turns its way at least 0.08 s sooner than before (%.3f s against %.3f s)"), *What, Now.TurnsItsWaySeconds, Before.TurnsItsWaySeconds),
					Now.TurnsItsWaySeconds <= Before.TurnsItsWaySeconds - 0.08f);
				TestTrue(FString::Printf(TEXT("%s: turning at least 100 deg/s at 0.3 s (%.0f)"), *What, Now.RateAt03), Now.RateAt03 >= 100.0f);
			}
		}
	}
	return true;
}

// A full-stick reversal: the kite is sent across the window with the bar hard left, then the stick
// goes hard right. The kite's turn swings round to the new side sooner than with the steering of
// before the feel epic (UseSteeringBeforeTheFeelEpic), and is turning that way hard at 0.4 s.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSteeringReversalRedirects, "KiteSurf.Steering.ReversalRedirects", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSteeringReversalRedirects::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	FResponse Backs[2];
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bBefore = Index == 1;
		FFixture F(0.5f);
		TestTrue(TEXT("Fixture created"), F.IsValid());
		if (!F.IsValid())
		{
			return false;
		}
		if (bBefore)
		{
			UseSteeringBeforeTheFeelEpic(F.Kite);
		}
		F.Simulate(3.0f);
		const FResponse Send = HoldStick(F, -1.0f, 1.0f);
		TestTrue(FString::Printf(TEXT("The kite is turning left under the bar first (peak %.0f deg/s)"), Send.PeakRate), Send.PeakRate > 60.0f);
		const float ClockBefore = F.Kite->GetClockDeg();
		Backs[Index] = HoldStick(F, 1.0f, 1.0f);
		const FResponse& Back = Backs[Index];
		UE_LOG(LogKiteSurf, Display, TEXT("ReversalRedirects (%s): from clock %.0f, dead time %.3f s, the turn goes right at %.3f s, full applied steer at %.3f s, %.0f deg/s at 0.3 s, %.0f at 0.4 s, peak %.0f deg/s"),
			bBefore ? TEXT("before") : TEXT("now"), ClockBefore, F.Kite->GetSteeringDeadTimeSeconds(), Back.TurnsItsWaySeconds, Back.FullAppliedSeconds, Back.RateAt03, Back.RateAt04, Back.PeakRate);
		TestFalse(TEXT("The kite stays in the air"), Back.bCrashed);
		TestTrue(TEXT("Nothing blows up"), Back.bFinite);
	}
	const FResponse& Now = Backs[0];
	const FResponse& Before = Backs[1];
	TestTrue(FString::Printf(TEXT("The kite turns the new way within 0.35 s (%.3f s)"), Now.TurnsItsWaySeconds), Now.TurnsItsWaySeconds > 0.0f && Now.TurnsItsWaySeconds <= 0.35f);
	TestTrue(FString::Printf(TEXT("at least 0.05 s sooner than before (%.3f s against %.3f s)"), Now.TurnsItsWaySeconds, Before.TurnsItsWaySeconds), Now.TurnsItsWaySeconds <= Before.TurnsItsWaySeconds - 0.05f);
	TestTrue(FString::Printf(TEXT("and at 0.4 s it turns that way at least 70 deg/s, 30 more than before (%.0f against %.0f)"), Now.RateAt04, Before.RateAt04), Now.RateAt04 >= 70.0f && Now.RateAt04 >= Before.RateAt04 + 30.0f);
	return true;
}

// The depower's cost to the dead time sits in the outer half of the bar's throw: from the middle in
// it is the bar-in dead time (a third of the research's 100 to 150 ms powered), and it grows only
// as the bar goes out past the middle, to under 0.15 s right out (the research's 400 to 500 ms
// depowered, also cut to a third).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSteeringDepowerCostAtTheEnd, "KiteSurf.Steering.DepowerCostAtTheEndOfTheThrow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSteeringDepowerCostAtTheEnd::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	FFixture F(1.0f);
	TestTrue(TEXT("Fixture created"), F.IsValid());
	if (!F.IsValid())
	{
		return false;
	}
	UKiteComponent* Kite = F.Kite;
	auto DeadAt = [Kite](float Sheet) { Kite->SheetKite(Sheet); return Kite->GetSteeringDeadTimeSeconds(); };
	const float In = DeadAt(1.0f);
	const float Middle = DeadAt(0.5f);
	const float Out = DeadAt(0.0f);
	const float Quarter = DeadAt(0.25f);
	TestTrue(FString::Printf(TEXT("Bar right in, the dead time is 30 to 60 ms (%.3f s)"), In), In >= 0.03f - KINDA_SMALL_NUMBER && In <= 0.06f + KINDA_SMALL_NUMBER);
	TestTrue(FString::Printf(TEXT("Bar right out, 100 to 150 ms (%.3f s)"), Out), Out >= 0.1f - KINDA_SMALL_NUMBER && Out <= 0.15f);
	TestNearlyEqual(TEXT("At the middle it is the bar-in dead time (s)"), Middle, In, 1e-4f);
	TestNearlyEqual(TEXT("Halfway from the middle out, a quarter of the extra (s)"), Quarter, In + 0.25f * (Out - In), 0.002f);
	float Previous = DeadAt(1.0f);
	bool bNeverFalls = true;
	bool bRisesPastTheMiddle = true;
	for (float Sheet = 0.95f; Sheet >= -KINDA_SMALL_NUMBER; Sheet -= 0.05f)
	{
		const float Dead = DeadAt(FMath::Max(Sheet, 0.0f));
		bNeverFalls &= Dead >= Previous - KINDA_SMALL_NUMBER;
		if (Sheet < 0.5f - 0.025f)
		{
			bRisesPastTheMiddle &= Dead > Previous;
		}
		else
		{
			bNeverFalls &= FMath::IsNearlyEqual(Dead, In, 1e-4f);
		}
		Previous = Dead;
	}
	TestTrue(TEXT("From the middle in it does not change, and it never falls as the bar goes out"), bNeverFalls);
	TestTrue(TEXT("It grows strictly as the bar goes out past the middle"), bRisesPastTheMiddle);
	return true;
}

// The response does not depend on the frame rate: the kite steps at its fixed rate whatever the frame.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSteeringResponseFrameRateIndependent, "KiteSurf.Steering.ResponseFrameRateIndependent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSteeringResponseFrameRateIndependent::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	const float Rates[3] = { 60.0f, 120.0f, 240.0f };
	float FullApplied[3] = {};
	float TurnsItsWay[3] = {};
	float Clock[3] = {};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FFixture F(0.5f);
		TestTrue(TEXT("Fixture created"), F.IsValid());
		if (!F.IsValid())
		{
			return false;
		}
		const float Dt = 1.0f / Rates[Index];
		F.Simulate(3.0f, Dt);
		const FResponse R = HoldStick(F, -1.0f, 0.6f, Dt);
		FullApplied[Index] = R.FullAppliedSeconds;
		TurnsItsWay[Index] = R.TurnsItsWaySeconds;
		Clock[Index] = F.Kite->GetClockDeg();
	}
	for (int32 Index = 1; Index < 3; ++Index)
	{
		TestNearlyEqual(FString::Printf(TEXT("Full applied steer at %.0f Hz as at 60 Hz, within a 60 Hz frame (s)"), Rates[Index]), FullApplied[Index], FullApplied[0], 1.0f / 60.0f + KINDA_SMALL_NUMBER);
		TestNearlyEqual(FString::Printf(TEXT("Turning its way at %.0f Hz as at 60 Hz, within a 60 Hz frame (s)"), Rates[Index]), TurnsItsWay[Index], TurnsItsWay[0], 1.0f / 60.0f + KINDA_SMALL_NUMBER);
		TestNearlyEqual(FString::Printf(TEXT("The kite is in the same place after 0.6 s at %.0f Hz (clock deg)"), Rates[Index]), Clock[Index], Clock[0], 1.0f);
	}
	return true;
}

// The phone's tilt reaches the kite whole (playtest: "the tilt should be even more rapid with a phone,
// you don't want to turn it a full 45 degrees"). A roll goes through FKiteTiltBar, into the steer action
// as the touch controls inject it (KiteTouch::UnshapeStickSteer), through the rider's ShapeStickSteer,
// and after the dead time it is the bar at the kite, unchanged: shaped once, not attenuated. The full
// bar is a 22 deg roll with 3 deg either side of the hold doing nothing, and between them the tilt's
// own curve (FKiteTiltBar::SteerCurve) keeps a nudge gentle (playtest: "too easy to loop accidentally";
// was 16 and 2, linear: a 9 deg roll was half the bar). Tilt Sensitivity still scales the full-lock roll.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTiltRollReachesTheKite, "KiteSurf.Tilt.RollReachesTheKite", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfTiltRollReachesTheKite::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	const float Hold = KiteTilt::DefaultHoldPitchDeg;
	auto RollToKite = [this, Hold](float Sensitivity, float RollDeg, float Expected)
	{
		FFixture F(0.5f, 12.0f);
		if (!F.IsValid())
		{
			AddError(TEXT("Fixture not created"));
			return;
		}
		// The bar straight through to the kite, so what arrives is the bar itself, not the assist's heading.
		F.Kite->SetLoopHeld(true);
		FKiteTiltBar Tilt;
		Tilt.Sensitivity = Sensitivity;
		Tilt.Calibrate(KiteTilt::ScreenUpFor(0.0f, Hold));
		const float TiltSteer = Tilt.GetSteer(KiteTilt::ScreenUpFor(RollDeg, Hold));
		F.Pawn->OnSteerTriggered(FInputActionValue(KiteTouch::UnshapeStickSteer(TiltSteer, F.Pawn->StickSteerDeadZone, F.Pawn->StickSteerFullBarAt)));
		F.Simulate(0.6f); // past the longest dead time (0.45 s, bar right out)
		const FString At = FString::Printf(TEXT("%.1f deg of roll at sensitivity %.2f"), RollDeg, Sensitivity);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the tilt bar asks for %.3f"), *At, Expected), TiltSteer, Expected, 1e-3f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the rider's bar is that"), *At), F.Pawn->GetCurrentSteerInput(), Expected, 1e-3f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: and so is the bar at the kite (GetAppliedSteer)"), *At), F.Kite->GetAppliedSteer(), Expected, 1e-3f);
	};

	auto Expected = [](float RollDeg, float FullDeg)
	{
		const float Linear = FMath::Sign(RollDeg) * FMath::Clamp((FMath::Abs(RollDeg) - 3.0f) / (FullDeg - 3.0f), 0.0f, 1.0f);
		return FKiteTiltBar::SteerCurve(Linear);
	};
	for (const float Roll : { 7.0f, 9.0f, 12.0f, 15.0f, 22.0f, 30.0f, -15.0f })
	{
		RollToKite(1.0f, Roll, Expected(Roll, 22.0f));
	}
	// Half as sensitive: the full bar needs twice the roll; twice as sensitive, half (the deadzone is not scaled).
	RollToKite(0.5f, 20.0f, Expected(20.0f, 44.0f));
	RollToKite(2.0f, 8.0f, Expected(8.0f, 11.0f));
	RollToKite(2.0f, 12.0f, 1.0f);

	// What a 9 deg roll was before: linear, 16 deg full lock, 2 deg deadzone.
	FMotionBarMapping Old;
	Old.SteerFullDeg = 16.0f;
	Old.SteerDeadzoneDeg = 2.0f;
	const float OldAt9 = Old.GetSteer(9.0f);
	AddInfo(FString::Printf(TEXT("9 deg of roll: %.2f of the bar before, %.2f now"), OldAt9, Expected(9.0f, 22.0f)));
	TestTrue(TEXT("A 9 deg nudge is under a quarter of the bar now, under half what it was"), Expected(9.0f, 22.0f) < 0.25f && OldAt9 >= 0.5f);
	TestNearlyEqual(TEXT("Full lock is still the whole bar"), Expected(22.0f, 22.0f), 1.0f, 1e-4f);
	TestEqual(TEXT("The defaults are those"), FKiteTiltBar::BaseSteerFullDeg, 22.0f);
	TestEqual(TEXT("(deadzone)"), FKiteTiltBar::BaseSteerDeadzoneDeg, 3.0f);
	return true;
}

// The kite's turn at full bar in light wind, 12 kn (lesson A2's wind, its kite: the 17 m^2 Boost). The
// rate follows the sourced turn law (rate = airspeed x steering gain, docs/physics/research.md 1.4), so
// it is about half the 20 kn rate (100 to 160 deg/s): about 55 deg/s with the bar in the middle, the
// kite at 7 to 8 m/s of airspeed. This pins it, so a change to the turn law shows here.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteLightWindTurnRate, "KiteSurf.Kite.LightWindTurnRate", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfKiteLightWindTurnRate::RunTest(const FString& Parameters)
{
	using namespace SteeringResponse;
	FFixture F(0.5f, 12.0f);
	if (!TestTrue(TEXT("Fixture created"), F.IsValid()))
	{
		return false;
	}
	F.Kite->SetKiteModel(EKiteModel::Boost);
	F.Kite->SetKiteSize(UKiteComponent::RecommendKiteSizeM2(12.0f));
	F.Simulate(2.0f);
	F.Kite->SetLoopHeld(true);
	const FResponse R = HoldStick(F, 1.0f, 1.5f);
	const float AirspeedMS = F.Kite->GetAirspeedCmS() / 100.0f;
	UE_LOG(LogKiteSurf, Display, TEXT("LightWindTurnRate: 12 kn, %.0f m^2: full bar at %.2f s, its way at %.2f s, %.0f deg/s at 0.4 s, peak %.0f deg/s, airspeed %.1f m/s, crashed %d, finite %d, elevation %.0f"),
		F.Kite->AreaM2, R.FullAppliedSeconds, R.TurnsItsWaySeconds, R.RateAt04, R.PeakRate, AirspeedMS, R.bCrashed, R.bFinite, F.Kite->GetElevationDeg());
	TestTrue(TEXT("The kite never goes in"), !R.bCrashed && R.bFinite);
	TestTrue(TEXT("The full bar is at the kite within the dead time"), R.FullAppliedSeconds > 0.0f && R.FullAppliedSeconds <= F.Kite->GetSteeringDeadTimeSeconds() + 0.05f);
	TestTrue(TEXT("It turns its way within 0.4 s"), R.TurnsItsWaySeconds > 0.0f && R.TurnsItsWaySeconds <= 0.4f);
	TestTrue(TEXT("At full bar in 12 kn it turns at 45 deg/s or more"), R.PeakRate >= 45.0f);
	// The loop is held, so the pull-out may turn it up to LoopPullOutMaxHurry times the bar's rate as the nose goes down.
	TestTrue(TEXT("and at no more than the turn law allows for its airspeed or MinSteeringFlowMS, whichever is more (about 1.2 x that / turn radius, times the loop's pull-out)"), R.PeakRate <= FMath::Max(F.Kite->LoopPullOutMaxHurry, 1.0f) * FMath::RadiansToDegrees(1.2f * FMath::Max(F.Kite->GetAirspeedCmS(), 100.0f * F.Kite->MinSteeringFlowMS) / F.Kite->MinTurnRadiusCm) + 15.0f);
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
