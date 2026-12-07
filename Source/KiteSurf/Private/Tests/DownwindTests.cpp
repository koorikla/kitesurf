#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

// Riding downwind (docs/physics/feel.md, "Progress: riding downwind keeps planing"): a player who
// points the board 30 to 60 deg below a beam reach and holds a slight steer towards the kite's side
// (the kite kept low, as players ride) keeps planing at a speed comparable to a beam reach.

namespace KiteDownwind
{
	using namespace KiteFeel;

	/** The slight steer a player holds to keep the kite low; the same as the held-steer row of GetsUpAndRides. */
	constexpr float HeldSteer = 0.15f;

	struct FDownwindRun
	{
		FCruise Cruise;
		float EndClockDeg = 0.0f;
		float EndElevationDeg = 0.0f;
		float EndSpeedKnots = 0.0f;
	};

	/** The board held on a course BelowBeamDeg below a beam reach with the carve stick, the steer held, for Seconds. */
	inline FDownwindRun RideDownwind(FAutomationTestBase& Test, float WindKnots, float AreaM2, float BelowBeamDeg, float Seconds, bool bTrace)
	{
		FDownwindRun Out;
		FFeelRide Ride(WindKnots, AreaM2);
		Test.TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return Out;
		}
		// Settle on a beam reach first with the steer held, as the held-steer row does.
		MeasureCruise(Ride, 4.0f, false, 0.0f, ECruiseEdge::Relaxed, 35.0f, 60.0f, 1.0f, HeldSteer);
		if (bTrace)
		{
			// The same course in 2 s slices, to see where the speed goes.
			for (float T = 0.0f; T < Seconds; T += 2.0f)
			{
				const FCruise Slice = MeasureCruise(Ride, 2.0f, false, T == 0.0f ? -BelowBeamDeg : 0.0f, ECruiseEdge::Hard, 35.0f, 60.0f, 1.0f, HeldSteer);
				const FKiteStepDebug& K = Ride.Kite->GetLastStepDebug();
				UE_LOG(LogKiteSurf, Display, TEXT("FEELDOWN %.0f kn %.0f m2 -%.0f deg t=%.0f: %.1f kn, heading %.0f above beam, clock %.0f, elevation %.0f, pull %.2f BW (mean %.2f), airspeed %.1f m/s, aoa %.1f deg, stick %.2f"),
					WindKnots, AreaM2, BelowBeamDeg, T + 2.0f, Ride.SpeedKnots(), Slice.EndHeadingAboveBeamDeg, Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(),
					Ride.BodyWeights(Ride.Kite->GetLineTensionN()), Slice.MeanPullBW, Ride.Kite->GetAirspeedCmS() / 100.0f, Ride.Kite->GetAngleOfAttackDeg(), Slice.MeanStick);
			}
			return Out;
		}
		Out.Cruise = MeasureCruise(Ride, Seconds, false, -BelowBeamDeg, ECruiseEdge::Hard, 35.0f, 60.0f, 1.0f, HeldSteer);
		Out.EndClockDeg = Ride.Kite->GetClockDeg();
		Out.EndElevationDeg = Ride.Kite->GetElevationDeg();
		Out.EndSpeedKnots = Ride.SpeedKnots();
		Test.TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelDownwindKeepsPlaning, "KiteSurf.Feel.DownwindKeepsPlaning", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelDownwindKeepsPlaning::RunTest(const FString& Parameters)
{
	using namespace KiteDownwind;
	struct FRig { float WindKnots; float AreaM2; };
	const FRig Rigs[] = { { 20.0f, 9.0f }, { 16.0f, 12.0f } };
	// Before the downwind drive (main at addd160) the 20 kn ride fell to 9.3 / 7.5 / 6.6 kn mean at 30 /
	// 45 / 60 deg (planing 1.00 / 0.20 / 0.12) and the 16 kn one to 7.4 / 6.6 / 5.9 kn (0.15 / 0.05 /
	// 0.05), against 14.5 and 12.6 kn on the beam. With it: 14.9 / 17.1 / 15.4 and 13.1 / 15.8 / 14.4 kn,
	// planing throughout. Floors about 20% the safe side.
	const float MinPlaningShare = 0.9f;
	const float MinSpeedShareOfBeam = 0.85f;
	const float MaxSpeedShareOfBeam = 1.5f;
	const float MaxUpwindMS = -3.0f;
	const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("KiteDownwindTrace"));
	for (const FRig& Rig : Rigs)
	{
		const FDownwindRun Beam = RideDownwind(*this, Rig.WindKnots, Rig.AreaM2, 0.0f, 30.0f, false);
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL Downwind %.0f kn %.0f m2 beam reach: planing %.2f, mean %.1f kn, end %.1f kn, made good upwind %.2f m/s, clock %.0f, elevation %.0f, pull %.2f BW"),
			Rig.WindKnots, Rig.AreaM2, Beam.Cruise.PlaningShare, Beam.Cruise.MeanSpeedKnots, Beam.EndSpeedKnots, Beam.Cruise.UpwindMS, Beam.EndClockDeg, Beam.EndElevationDeg, Beam.Cruise.MeanPullBW);
		for (const float Below : { 30.0f, 45.0f, 60.0f })
		{
			if (bTrace)
			{
				RideDownwind(*this, Rig.WindKnots, Rig.AreaM2, Below, 30.0f, true);
			}
			const FDownwindRun D = RideDownwind(*this, Rig.WindKnots, Rig.AreaM2, Below, 30.0f, false);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL Downwind %.0f kn %.0f m2 %.0f deg below beam: planing %.2f, mean %.1f kn, end %.1f kn, made good upwind %.2f m/s, clock %.0f, elevation %.0f, pull %.2f BW, stick %.2f, end heading %.0f, kite crashes %d, take-offs %d"),
				Rig.WindKnots, Rig.AreaM2, Below, D.Cruise.PlaningShare, D.Cruise.MeanSpeedKnots, D.EndSpeedKnots, D.Cruise.UpwindMS, D.EndClockDeg, D.EndElevationDeg, D.Cruise.MeanPullBW,
				D.Cruise.MeanStick, D.Cruise.EndHeadingAboveBeamDeg, D.Cruise.KiteCrashes, D.Cruise.UnpoppedTakeoffs);
			TestTrue(FString::Printf(TEXT("%.0f kn, %.0f m^2, %.0f deg below beam: planing at least %.2f of 30 s (%.2f)"), Rig.WindKnots, Rig.AreaM2, Below, MinPlaningShare, D.Cruise.PlaningShare), D.Cruise.PlaningShare >= MinPlaningShare);
			TestTrue(FString::Printf(TEXT("%.0f kn, %.0f m^2, %.0f deg below beam: mean speed at least %.2f of the beam reach's %.1f kn (%.1f kn)"), Rig.WindKnots, Rig.AreaM2, Below, MinSpeedShareOfBeam, Beam.Cruise.MeanSpeedKnots, D.Cruise.MeanSpeedKnots), D.Cruise.MeanSpeedKnots >= MinSpeedShareOfBeam * Beam.Cruise.MeanSpeedKnots);
			TestTrue(FString::Printf(TEXT("%.0f kn, %.0f m^2, %.0f deg below beam: and no faster than %.2f of it (%.1f kn)"), Rig.WindKnots, Rig.AreaM2, Below, MaxSpeedShareOfBeam, D.Cruise.MeanSpeedKnots), D.Cruise.MeanSpeedKnots <= MaxSpeedShareOfBeam * Beam.Cruise.MeanSpeedKnots);
			TestTrue(FString::Printf(TEXT("%.0f kn, %.0f m^2, %.0f deg below beam: drifting downwind, below %.1f m/s made good (%.2f)"), Rig.WindKnots, Rig.AreaM2, Below, MaxUpwindMS, D.Cruise.UpwindMS), D.Cruise.UpwindMS <= MaxUpwindMS);
			TestEqual(TEXT("The kite stays out of the water"), D.Cruise.KiteCrashes, 0);
			TestEqual(TEXT("Nothing leaves the water without a pop"), D.Cruise.UnpoppedTakeoffs, 0);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
