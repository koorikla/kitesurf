#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

namespace LightWindLoops
{
	/** -KiteLoopTrace logs the flights as "FEELTRACE light" lines. */
	bool TraceOn() { return FParse::Param(FCommandLine::Get(), TEXT("KiteLoopTrace")); }

	/** The peak jump with one loop the way the kite was sent: from the apex (the climb run out) or 0.3 s into the climb. */
	KiteFeel::FJump FlyAirLoop(KiteFeel::FFeelRide& Ride, bool bFromClimb, const TCHAR* Name)
	{
		using namespace KiteFeel;
		Ride.bParkKiteBeforeJump = true;
		float NextTrace = 0.0f;
		const bool bTrace = TraceOn();
		return MeasureJump(Ride, EPopTiming::Peak, true, bFromClimb ? 0.3f : 0.6f, 5.0f, bFromClimb ? UE_BIG_NUMBER : 200.0f, 1.0f, [&](float Air)
		{
			if (bTrace && Air >= NextTrace)
			{
				NextTrace += 0.1f;
				UE_LOG(LogKiteSurf, Display, TEXT("FEELTRACE light | %s | air %.2f | turned %.0f | looping %d | clock %.0f | elev %.0f | airspeed %.1f | pull %.2f BW | taut %d | rider %.1f m, %.1f m/s up | approach %d"),
					Name, Air, Ride.Kite->GetTurnDeg(), Ride.Kite->IsLooping(), Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(), 0.01f * Ride.Kite->GetAirspeedCmS(),
					Ride.BodyWeights(Ride.Kite->GetLineTensionN()), Ride.Kite->AreLinesTaut(), 0.01f * Ride.Board->GetCurrentJumpHeight(), 0.01f * Ride.Board->Velocity.Z, Ride.Kite->IsLandingApproach());
			}
		});
	}

	void LogAirLoop(const TCHAR* Name, const KiteFeel::FJump& J)
	{
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL LightWindLoops | %s | loops %d in %.2f s | pull %.2f BW | height lost %.1f m | apex %.1f m | airtime %.1f s | landing %.1f g | crashed %d | kite crashed %d | rides away %d at %.1f kn"),
			Name, J.Loops, J.LoopSeconds, J.LoopPeakPullBW, J.LoopHeightLossCm / 100.0f, J.ApexCm / 100.0f, J.AirtimeSeconds, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots);
	}
}

// Kite loops in light wind on the size for it (docs/physics/feel.md, "Progress: light-wind loops").
// A player on the recommended kite has to be able to loop: 18 kn on the 10 m^2 in the air, from the
// apex and from the climb, and 12 kn on the 17 m^2 Boost (the slowest kite in the bag) on the water,
// where the kite has to come round without touching it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelLightWindLoops, "KiteSurf.Feel.LightWindLoops", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelLightWindLoops::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	using namespace LightWindLoops;
	// 18 kn, 10 m^2: the loop jump from the apex and from the climb.
	// Measured 1.65 BW / 5.6 g / rides away at 8.0 kn from the apex, 1.85 BW / 3.7 g from the climb, which
	// comes down 0.4 m short of planing (7.0 kn 3 s on): that one is not held to riding away.
	struct FAirLoop { bool bFromClimb; const TCHAR* Name; float MinPullBW; float MaxLandingG; bool bMustRideAway; };
	for (const FAirLoop& Loop : { FAirLoop{ false, TEXT("18 kn 10 m2, from the apex"), 1.3f, 6.0f, true }, FAirLoop{ true, TEXT("18 kn 10 m2, from the climb"), 1.5f, 5.0f, false } })
	{
		FFeelRide Ride(18.0f);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		const FJump J = FlyAirLoop(Ride, Loop.bFromClimb, Loop.Name);
		LogAirLoop(Loop.Name, J);
		TestTrue(FString::Printf(TEXT("%s: the jump leaves the water"), Loop.Name), J.bLeftTheWater);
		TestTrue(FString::Printf(TEXT("%s: one loop completes before touchdown (%d)"), Loop.Name, J.Loops), J.Loops >= 1);
		TestTrue(FString::Printf(TEXT("%s: it pulls %.1f body weights or more (%.2f)"), Loop.Name, Loop.MinPullBW, J.LoopPeakPullBW), J.LoopPeakPullBW >= Loop.MinPullBW);
		TestFalse(FString::Printf(TEXT("%s: the kite stays out of the water"), Loop.Name), J.bKiteCrashed);
		TestFalse(FString::Printf(TEXT("%s: the rider lands it"), Loop.Name), J.bCrashed);
		TestTrue(FString::Printf(TEXT("%s: at %.1f g or less (%.1f g)"), Loop.Name, Loop.MaxLandingG, J.LandingG), J.LandingG <= Loop.MaxLandingG);
		if (Loop.bMustRideAway)
		{
			TestTrue(FString::Printf(TEXT("%s: and rides away planing (%.1f kn)"), Loop.Name, J.RideAwayKnots), J.bRidingAway);
		}
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}

	// 12 kn, 17 m^2 Boost: the water loop comes round with the kite out of the water. A big kite loops
	// slower than the 9 m^2 (1.9 s in 20 kn): that is kept.
	{
		FFeelRide Ride(12.0f, 17.0f, EKiteModel::Boost);
		const FLoopResult L = MeasureWaterLoop(Ride);
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL LightWindLoops | 12 kn 17 m2 Boost, water loop | completed %d | 360 in %.2f s | peak pull %.2f BW | rider height %.1f m | kite crashed %d | rider crashed %d"),
			L.bCompleted, L.SecondsFor360, L.PeakTensionBW, L.MaxHeightCm / 100.0f, L.bKiteCrashed, L.bRiderCrashed);
		TestTrue(TEXT("12 kn, 17 m2: the water loop comes round"), L.bCompleted);
		TestFalse(TEXT("12 kn, 17 m2: the kite stays out of the water"), L.bKiteCrashed);
		TestFalse(TEXT("12 kn, 17 m2: the rider stays on the board"), L.bRiderCrashed);
		TestTrue(FString::Printf(TEXT("12 kn, 17 m2: a big kite loops slower than the 9 m2, 2.2 to 5.0 s (%.2f s)"), L.SecondsFor360), L.SecondsFor360 >= 2.2f && L.SecondsFor360 <= 5.0f);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}

	// 12 kn, 17 m^2 Boost: the peak jump without a loop, for the airtime a loop has to fit in.
	{
		FFeelRide Ride(12.0f, 17.0f, EKiteModel::Boost);
		const FJump J = MeasureJump(Ride, EPopTiming::Peak, false);
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL LightWindLoops | 12 kn 17 m2 Boost, peak jump | apex %.1f m | airtime %.2f s | landing %.1f g | crashed %d | rides away %d at %.1f kn"),
			J.ApexCm / 100.0f, J.AirtimeSeconds, J.LandingG, J.bCrashed, J.bRidingAway, J.RideAwayKnots);
		TestTrue(TEXT("12 kn, 17 m2: the peak jump leaves the water"), J.bLeftTheWater);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}

	// 12 kn, 17 m^2 Boost: the loop jump. Logged; what it reaches is in docs/physics/feel.md.
	for (const bool bFromClimb : { false, true })
	{
		FFeelRide Ride(12.0f, 17.0f, EKiteModel::Boost);
		const TCHAR* Name = bFromClimb ? TEXT("12 kn 17 m2 Boost, from the climb") : TEXT("12 kn 17 m2 Boost, from the apex");
		const FJump J = FlyAirLoop(Ride, bFromClimb, Name);
		LogAirLoop(Name, J);
		TestTrue(FString::Printf(TEXT("%s: the jump leaves the water"), Name), J.bLeftTheWater);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}

	// -KiteLoopTrace: the 12 kn water loop again, logged.
	if (TraceOn())
	{
		FFeelRide Ride(12.0f, 17.0f, EKiteModel::Boost);
		const float Side = FMath::Sign(Ride.Kite->GetClockDeg()) != 0.0f ? FMath::Sign(Ride.Kite->GetClockDeg()) : 1.0f;
		for (float T = 0.0f; T < 3.0f; T += FrameSeconds)
		{
			Ride.HoldKiteBetween(Side, 40.0f, 55.0f, 0.5f);
			Ride.Frame();
		}
		Ride.Kite->SetLoopHeld(true);
		Ride.Pawn->SteerKite(Side);
		float NextTrace = 0.0f;
		for (float T = 0.0f; T <= 8.0f && !Ride.Kite->IsCrashed() && FMath::Abs(Ride.Kite->GetTurnDeg()) < 360.0f; T += FrameSeconds)
		{
			Ride.Frame();
			if (T >= NextTrace)
			{
				NextTrace += 0.1f;
				UE_LOG(LogKiteSurf, Display, TEXT("FEELTRACE light | 12 kn water loop | t %.2f | turned %.0f | clock %.0f | elev %.0f | kite %.1f m up | airspeed %.1f | pull %.2f BW | taut %d | board %.1f kn"),
					T, Ride.Kite->GetTurnDeg(), Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(), 0.01f * (Ride.Kite->GetKiteWorldPosition().Z - Ride.Pawn->GetActorLocation().Z), 0.01f * Ride.Kite->GetAirspeedCmS(),
					Ride.BodyWeights(Ride.Kite->GetLineTensionN()), Ride.Kite->AreLinesTaut(), Ride.SpeedKnots());
			}
		}
		Ride.Kite->SetLoopHeld(false);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
