#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

#if WITH_DEV_AUTOMATION_TESTS

// The feel benchmark (docs/physics/feel.md): the numbers a player notices, measured on the ride the
// game starts, flown by scripted hands. KiteSurf.Feel.Report logs the whole table (grep "FEEL");
// the tests after it hold the lines that must not regress.

using namespace KiteFeel;

namespace
{
	const TCHAR* ModelName(EKiteModel Model)
	{
		return Model == EKiteModel::Boost ? TEXT("Boost") : TEXT("Loop");
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelReport, "KiteSurf.Feel.Report", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelReport::RunTest(const FString& Parameters)
{
	struct FRig { float WindKnots; float AreaM2; EKiteModel Model; };
	// The gear screen's default (20 kn, 9 m^2 loop kite), the recommended size across the range, and
	// the slowest kite in the bag in light wind.
	const FRig Rigs[] = {
		{ 12.0f, 17.0f, EKiteModel::Boost },
		{ 12.0f, 0.0f, EKiteModel::Loop },
		{ 18.0f, 0.0f, EKiteModel::Loop },
		{ 20.0f, 9.0f, EKiteModel::Loop },
		{ 25.0f, 0.0f, EKiteModel::Loop },
		{ 25.0f, 9.0f, EKiteModel::Loop },
		{ 35.0f, 0.0f, EKiteModel::Loop },
	};

	for (const FRig& Rig : Rigs)
	{
		FString Name;
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			TestTrue(TEXT("Ride created"), Ride.IsValid());
			if (!Ride.IsValid())
			{
				return false;
			}
			Name = FString::Printf(TEXT("%.0fkn %.0fm2 %s"), Rig.WindKnots, Ride.Kite->AreaM2, ModelName(Rig.Model));
			const FKiteResponse R = MeasureSendAcross(Ride);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL send-across | %s | latency %.2f s | to 12 %.2f s | to far 45 %.2f s | peak window %.0f deg/s | peak turn %.0f deg/s | peak pull %.2f BW | rider height %.1f m"),
				*Name, R.LatencySeconds, R.SecondsToZenith, R.SecondsToFarSide, R.PeakWindowDegPerS, R.PeakTurnDegPerS, R.PeakTensionBW, R.MaxHeightCm / 100.0f);
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FLoopResult L = MeasureWaterLoop(Ride);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL water-loop | %s | completed %d | 360 in %.2f s | mean turn %.0f deg/s | peak pull %.2f BW | rider height %.1f m | kite crashed %d | rider crashed %d"),
				*Name, L.bCompleted, L.SecondsFor360, L.MeanTurnDegPerS, L.PeakTensionBW, L.MaxHeightCm / 100.0f, L.bKiteCrashed, L.bRiderCrashed);
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FWaterStart W = MeasureWaterStart(Ride);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL water-start | %s | planing after %.1f s | planing share after %.2f | end %.1f kn | unpopped take-offs %d | rider height %.1f m"),
				*Name, W.SecondsToPlaning, W.PlaningShare, W.EndSpeedKnots, W.UnpoppedTakeoffs, W.MaxHeightCm / 100.0f);
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FCruise C = MeasureCruise(Ride, 30.0f, true);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL hands-off 30 s | %s | planing share %.2f | mean %.1f kn | end %.1f kn | kite clock %.0f | unpopped take-offs %d"),
				*Name, C.PlaningShare, C.MeanSpeedKnots, Ride.SpeedKnots(), Ride.Kite->GetClockDeg(), C.UnpoppedTakeoffs);
		}
		for (const float AboveBeamDeg : { 0.0f, 20.0f, -30.0f })
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FCruise C = MeasureCruise(Ride, 30.0f, false, AboveBeamDeg);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL cruise %+.0f deg | %s | planing share %.2f | mean %.1f kn | upwind %.2f m/s | unpopped take-offs %d | max pull %.2f BW | kite crashes %d"),
				AboveBeamDeg, *Name, C.PlaningShare, C.MeanSpeedKnots, C.UpwindMS, C.UnpoppedTakeoffs, C.MaxTensionBW, C.KiteCrashes);
		}
		for (int32 Seed = 1; Seed <= 3; ++Seed)
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model, true, Seed);
			const FCruise C = MeasureCruise(Ride, 120.0f);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL gusty cruise 120 s seed %d | %s | planing share %.2f | mean %.1f kn | unpopped take-offs %d | rider height %.1f m | max pull %.2f BW | kite crashes %d | rider crashes %d"),
				Seed, *Name, C.PlaningShare, C.MeanSpeedKnots, C.UnpoppedTakeoffs, C.MaxHeightCm / 100.0f, C.MaxTensionBW, C.KiteCrashes, C.RiderCrashes);
		}
		const TPair<EPopTiming, const TCHAR*> Timings[] = { { EPopTiming::Early, TEXT("early") }, { EPopTiming::Peak, TEXT("peak") }, { EPopTiming::Late, TEXT("late") }, { EPopTiming::Hold, TEXT("held") } };
		for (const TPair<EPopTiming, const TCHAR*>& Timing : Timings)
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FJump J = MeasureJump(Ride, Timing.Key);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL jump %s | %s | popped %d after %.2f s at %.2f BW up, %.1f m/s | apex %.1f m | airtime %.1f s | distance %.0f m | landing %.1f g | crashed %d | kite crashed %d | rides away %d at %.1f kn"),
				Timing.Value, *Name, J.bPopped, J.SendSeconds, J.PopUpPullBW, J.TakeoffSpeedMS, J.ApexCm / 100.0f, J.AirtimeSeconds, J.DistanceCm / 100.0f, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots);
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FJump J = MeasureJump(Ride, EPopTiming::Peak, true);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL jump with loop | %s | loops %d | apex %.1f m | airtime %.1f s | distance %.0f m | landing %.1f g | crashed %d | kite crashed %d | kite speed %.0f m/s | rides away %d at %.1f kn"),
				*Name, J.Loops, J.ApexCm / 100.0f, J.AirtimeSeconds, J.DistanceCm / 100.0f, J.LandingG, J.bCrashed, J.bKiteCrashed, J.PeakKiteSpeedMS, J.bRidingAway, J.RideAwayKnots);
		}
	}
	return true;
}

// A jump's time series, for reading what the kite and the rider did (grep "FEELTRACE").
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelTrace, "KiteSurf.Feel.Trace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelTrace::RunTest(const FString& Parameters)
{
	for (const float WindKnots : { 20.0f, 35.0f })
	{
	FFeelRide Ride(WindKnots);
	TestTrue(TEXT("Ride created"), Ride.IsValid());
	if (!Ride.IsValid())
	{
		return false;
	}
	UE_LOG(LogKiteSurf, Display, TEXT("FEELTRACE %.0f kn, %.0f m^2"), WindKnots, Ride.Kite->AreaM2);
	const float Side = Ride.RidingSide();
	for (float T = 0.0f; T < 5.0f; T += FrameSeconds)
	{
		Ride.HoldKiteBetween(Side, 45.0f, 60.0f, 0.5f);
		Ride.Frame();
	}
	Ride.Pawn->SetLoadHeld(true);
	Ride.Pawn->SteerKite(-Side);
	bool bPopped = false;
	int32 Frame = 0;
	for (float T = 0.0f; T < 8.0f; T += FrameSeconds, ++Frame)
	{
		Ride.Frame();
		if (!bPopped && (Ride.IsAirborne() || Ride.Kite->GetClockDeg() * Side <= -10.0f))
		{
			bPopped = true;
			const bool bOk = Ride.Pop();
			Ride.Pawn->SheetKite(1.0f);
			Ride.Pawn->SteerKite(0.0f);
			UE_LOG(LogKiteSurf, Display, TEXT("FEELTRACE pop at %.2f s: %d"), T, bOk);
		}
		if (Frame % 6 == 0)
		{
			const FVector Force = Ride.Kite->GetLineForce() / 100.0f;
			UE_LOG(LogKiteSurf, Display, TEXT("FEELTRACE t %.2f | clock %.0f elev %.0f depth %.0f | pull %.2f BW up %.2f BW | alpha %.1f airspeed %.0f m/s applied steer %.2f | rider %.1f kn vz %.1f m/s height %.1f m state %d load %.2f"),
				T, Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(), Ride.Kite->GetWindowDepthDeg(), Ride.BodyWeights(Force.Size()), Ride.BodyWeights(Force.Z),
				Ride.Kite->GetAngleOfAttackDeg(), Ride.Kite->GetAirspeedCmS() / 100.0f, Ride.Kite->GetAppliedSteer(),
				Ride.SpeedKnots(), Ride.Board->Velocity.Z / 100.0f, Ride.Board->GetCurrentJumpHeight() / 100.0f, static_cast<int32>(Ride.Board->GetBoardState()), Ride.Board->GetLoadAmount());
		}
	}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
