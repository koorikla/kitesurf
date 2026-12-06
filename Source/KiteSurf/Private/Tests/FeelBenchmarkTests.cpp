#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

#if WITH_DEV_AUTOMATION_TESTS

// The feel benchmark (docs/physics/feel.md): the numbers a player notices, measured on the ride the
// game starts, flown by scripted hands (FeelBench.h).
//
// KiteSurf.Feel.Report logs the whole table across the wind range (grep "FEEL "), and
// KiteSurf.Feel.Trace a jump's time series (grep "FEELTRACE"). The tests after them hold the default
// ride, 20 kn on the 9 m^2 loop kite, to floors. The floors are the baseline the benchmark was
// landed with, loose on purpose: they stop the feel getting worse, and each is to be tightened to
// the target in docs/physics/feel.md as the physics is fixed.

// In KiteFeel, not at file scope: the module is a unity build and the other tests have their own names.
namespace KiteFeel
{
	/** The kite of the edged cruise: low and forward, worked gently (clock deg on the riding side, share of the bar). */
	constexpr float EdgedKiteLowClockDeg = 55.0f;
	constexpr float EdgedKiteHighClockDeg = 70.0f;
	constexpr float EdgedKiteBar = 0.5f;

	const TCHAR* ModelName(EKiteModel Model)
	{
		return Model == EKiteModel::Boost ? TEXT("Boost") : TEXT("Loop");
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelReport, "KiteSurf.Feel.Report", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelReport::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	struct FRig { float WindKnots; float AreaM2; EKiteModel Model; };
	// The slowest kite in the bag in light wind, the gear screen's default (20 kn, 9 m^2 loop kite),
	// and the size the gear screen recommends up the wind range (AreaM2 0).
	const FRig Rigs[] = {
		{ 12.0f, 17.0f, EKiteModel::Boost },
		{ 18.0f, 0.0f, EKiteModel::Loop },
		{ DefaultWindKnots, DefaultKiteAreaM2, EKiteModel::Loop },
		{ 25.0f, 0.0f, EKiteModel::Loop },
		{ 35.0f, 0.0f, EKiteModel::Loop },
		// The owner's second rig: the default 9 m^2 kept on as the wind builds to 30 kn, overpowered.
		{ 30.0f, DefaultKiteAreaM2, EKiteModel::Loop },
	};

	bool bNaN = false;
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
			FFeelRide Twin(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FKiteResponse R = MeasureSendAcross(Ride, Twin);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL send-across | %s | latency %.2f s | to 12 %.2f s | to far 45 %.2f s | peak window %.0f deg/s | peak turn %.0f deg/s | peak pull %.2f BW | rider height %.1f m"),
				*Name, R.LatencySeconds, R.SecondsToZenith, R.SecondsToFarSide, R.PeakWindowDegPerS, R.PeakTurnDegPerS, R.PeakTensionBW, R.MaxHeightCm / 100.0f);
			bNaN |= Ride.bNaN;
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FLoopResult L = MeasureWaterLoop(Ride);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL water-loop | %s | completed %d | 360 in %.2f s | mean turn %.0f deg/s | peak pull %.2f BW | rider height %.1f m | kite crashed %d | rider crashed %d"),
				*Name, L.bCompleted, L.SecondsFor360, L.MeanTurnDegPerS, L.PeakTensionBW, L.MaxHeightCm / 100.0f, L.bKiteCrashed, L.bRiderCrashed);
			bNaN |= Ride.bNaN;
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FWaterStart W = MeasureWaterStart(Ride);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL water-start | %s | planing after %.1f s | planing share after %.2f | end %.1f kn | unpopped take-offs %d | rider height %.1f m"),
				*Name, W.SecondsToPlaning, W.PlaningShare, W.EndSpeedKnots, W.UnpoppedTakeoffs, W.MaxHeightCm / 100.0f);
			bNaN |= Ride.bNaN;
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FCruise C = MeasureCruise(Ride, 30.0f, true);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL hands-off 30 s | %s | planing share %.2f | mean %.1f kn | end %.1f kn | kite clock %.0f | unpopped take-offs %d"),
				*Name, C.PlaningShare, C.MeanSpeedKnots, Ride.SpeedKnots(), Ride.Kite->GetClockDeg(), C.UnpoppedTakeoffs);
			bNaN |= Ride.bNaN;
		}
		{
			// Riding powered since a centred bar flies the kite to 12: a slight steer held towards the kite.
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FCruise C = MeasureCruise(Ride, 30.0f, false, 0.0f, ECruiseEdge::Relaxed, 35.0f, 60.0f, 1.0f, 0.15f);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL steer 0.15 held 30 s | %s | planing share %.2f | mean %.1f kn | end %.1f kn | kite clock %.0f, elevation %.0f deg | unpopped take-offs %d | kite crashes %d"),
				*Name, C.PlaningShare, C.MeanSpeedKnots, Ride.SpeedKnots(), Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(), C.UnpoppedTakeoffs, C.KiteCrashes);
			bNaN |= Ride.bNaN;
		}
		for (const float AboveBeamDeg : { 0.0f, 20.0f, -30.0f })
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FCruise C = MeasureCruise(Ride, 30.0f, false, AboveBeamDeg);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL cruise %+.0f deg | %s | planing share %.2f | mean %.1f kn | upwind %.2f m/s | ends pointing %+.0f deg | pull mean %.2f BW (%.2f to %.2f, slack %.2f) | unpopped take-offs %d | max pull %.2f BW | kite crashes %d"),
				AboveBeamDeg, *Name, C.PlaningShare, C.MeanSpeedKnots, C.UpwindMS, C.EndHeadingAboveBeamDeg, C.MeanPullBW, C.LowPullBW, C.HighPullBW, C.SlackShare, C.UnpoppedTakeoffs, C.MaxTensionBW, C.KiteCrashes);
			bNaN |= Ride.bNaN;
		}
		for (const float AboveBeamDeg : { 0.0f, 20.0f, 35.0f })
		{
			// The edge held hard and the kite low: what going upwind takes.
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FCruise C = MeasureCruise(Ride, 30.0f, false, AboveBeamDeg, ECruiseEdge::Hard, EdgedKiteLowClockDeg, EdgedKiteHighClockDeg, EdgedKiteBar);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL edged cruise %+.0f deg | %s | planing share %.2f | mean %.1f kn | upwind %.2f m/s | ends pointing %+.0f deg | stick %.2f | pull mean %.2f BW (%.2f to %.2f, slack %.2f) | unpopped take-offs %d | max pull %.2f BW | kite crashes %d"),
				AboveBeamDeg, *Name, C.PlaningShare, C.MeanSpeedKnots, C.UpwindMS, C.EndHeadingAboveBeamDeg, C.MeanStick, C.MeanPullBW, C.LowPullBW, C.HighPullBW, C.SlackShare, C.UnpoppedTakeoffs, C.MaxTensionBW, C.KiteCrashes);
			bNaN |= Ride.bNaN;
		}
		{
			// The same upwind course with the bar a quarter in: what an overpowered rider does.
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			Ride.Pawn->SheetKite(0.25f);
			const FCruise C = MeasureCruise(Ride, 30.0f, false, 20.0f, ECruiseEdge::Hard, EdgedKiteLowClockDeg, EdgedKiteHighClockDeg, EdgedKiteBar);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL edged cruise +20 deg, bar a quarter in | %s | planing share %.2f | mean %.1f kn | upwind %.2f m/s | ends pointing %+.0f deg | stick %.2f | pull mean %.2f BW (%.2f to %.2f, slack %.2f) | unpopped take-offs %d | max pull %.2f BW | kite crashes %d"),
				*Name, C.PlaningShare, C.MeanSpeedKnots, C.UpwindMS, C.EndHeadingAboveBeamDeg, C.MeanStick, C.MeanPullBW, C.LowPullBW, C.HighPullBW, C.SlackShare, C.UnpoppedTakeoffs, C.MaxTensionBW, C.KiteCrashes);
			bNaN |= Ride.bNaN;
		}
		for (int32 Seed = 1; Seed <= 2; ++Seed)
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model, true, Seed);
			const FCruise C = MeasureCruise(Ride, 120.0f);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL gusty cruise 120 s seed %d | %s | planing share %.2f | mean %.1f kn | unpopped take-offs %d (%.1f a minute) | rider height %.1f m | max pull %.2f BW | kite crashes %d | rider crashes %d"),
				Seed, *Name, C.PlaningShare, C.MeanSpeedKnots, C.UnpoppedTakeoffs, C.UnpoppedTakeoffs / 2.0f, C.MaxHeightCm / 100.0f, C.MaxTensionBW, C.KiteCrashes, C.RiderCrashes);
			bNaN |= Ride.bNaN;
		}
		const TPair<EPopTiming, const TCHAR*> Timings[] = { { EPopTiming::Early, TEXT("early") }, { EPopTiming::Peak, TEXT("peak") }, { EPopTiming::Late, TEXT("late") }, { EPopTiming::Hold, TEXT("held") }, { EPopTiming::NoSend, TEXT("pop only") } };
		for (const TPair<EPopTiming, const TCHAR*>& Timing : Timings)
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FJump J = MeasureJump(Ride, Timing.Key);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL jump %s | %s | popped %d after %.2f s at %.2f BW up, %.1f m/s | apex %.1f m | airtime %.1f s | distance %.0f m | kite airspeed mean %.0f m/s | landing %.1f g | crashed %d | kite crashed %d | rides away %d at %.1f kn"),
				Timing.Value, *Name, J.bPopped, J.SendSeconds, J.PopUpPullBW, J.TakeoffSpeedMS, J.ApexCm / 100.0f, J.AirtimeSeconds, J.DistanceCm / 100.0f, J.MeanAirspeedMS, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots);
			bNaN |= Ride.bNaN;
		}
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
			const FJump J = MeasureJump(Ride, EPopTiming::Peak, true);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL jump with loop | %s | loops %d | loop pull %.2f BW | height lost in the loop %.1f m | apex %.1f m | airtime %.1f s | distance %.0f m | kite speed peak %.0f m/s | landing %.1f g | crashed %d | kite crashed %d | rides away %d at %.1f kn"),
				*Name, J.Loops, J.LoopPeakPullBW, J.LoopHeightLossCm / 100.0f, J.ApexCm / 100.0f, J.AirtimeSeconds, J.DistanceCm / 100.0f, J.PeakKiteSpeedMS, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots);
			bNaN |= Ride.bNaN;
		}
	}
	TestFalse(TEXT("Nothing went NaN in any scenario"), bNaN);
	return true;
}

// A jump's time series on the default ride, for reading what the kite and the rider did.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelTrace, "KiteSurf.Feel.Trace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelTrace::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// The plain jump, then the same with one kite loop begun as the climb runs out ("FEELTRACE loop").
	for (const bool bLoop : { false, true })
	{
		FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		const TCHAR* Tag = bLoop ? TEXT("FEELTRACE loop") : TEXT("FEELTRACE");
		const float Side = Ride.RidingSide();
		for (float T = 0.0f; T < 5.0f; T += KiteFeel::FrameSeconds)
		{
			Ride.HoldKiteBetween(Side, 45.0f, 60.0f, 0.5f);
			Ride.Frame();
		}
		Ride.Pawn->SetLoadHeld(true);
		Ride.Pawn->SteerKite(-Side);
		bool bPopped = false;
		bool bLoopStarted = false;
		bool bLoopDone = false;
		float Air = 0.0f;
		int32 Frame = 0;
		for (float T = 0.0f; T < 10.0f; T += KiteFeel::FrameSeconds, ++Frame)
		{
			Ride.Frame();
			if (!bPopped && (Ride.IsAirborne() || Ride.Kite->GetClockDeg() * Side <= 10.0f))
			{
				bPopped = true;
				const bool bOk = Ride.Pop();
				Ride.Pawn->SheetKite(1.0f);
				Ride.Pawn->SteerKite(0.0f);
				UE_LOG(LogKiteSurf, Display, TEXT("%s pop at %.2f s: %d"), Tag, T, bOk);
			}
			if (bPopped && bLoop)
			{
				Air += Ride.IsAirborne() ? KiteFeel::FrameSeconds : 0.0f;
				bLoopStarted |= Ride.IsAirborne() && Air >= 0.6f && Ride.Board->Velocity.Z < 200.0f;
				bLoopDone |= FMath::Abs(Ride.Kite->GetTurnDeg()) >= 345.0f || (bLoopStarted && !Ride.IsAirborne());
				Ride.Pawn->SteerKite(bLoopStarted && !bLoopDone ? -Side : 0.0f);
			}
			if (Frame % 6 == 0)
			{
				const FVector Force = Ride.Kite->GetLineForce() / 100.0f;
				const FVector Downwind = Ride.Kite->GetDownwindDir();
				const FVector Across = FVector::CrossProduct(FVector::UpVector, Downwind);
				UE_LOG(LogKiteSurf, Display, TEXT("%s t %.2f | clock %.0f elev %.0f depth %.0f turned %.0f | pull %.2f BW up %.2f BW | alpha %.1f airspeed %.0f m/s | rider %.1f kn (downwind %.1f across %.1f m/s) vz %.1f m/s height %.1f m state %d%s"),
					Tag, T, Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(), Ride.Kite->GetWindowDepthDeg(), Ride.Kite->GetTurnDeg(), Ride.BodyWeights(Force.Size()), Ride.BodyWeights(Force.Z),
					Ride.Kite->GetAngleOfAttackDeg(), Ride.Kite->GetAirspeedCmS() / 100.0f,
					Ride.SpeedKnots(), 0.01f * FVector::DotProduct(Ride.Board->Velocity, Downwind), 0.01f * FVector::DotProduct(Ride.Board->Velocity, Across) * Side, Ride.Board->Velocity.Z / 100.0f, Ride.Board->GetCurrentJumpHeight() / 100.0f, static_cast<int32>(Ride.Board->GetBoardState()),
					Ride.Kite->IsLandingApproach() ? TEXT(" approach") : TEXT(""));
			}
		}
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}
	return true;
}

// A cruise's time series on the default ride, for reading what the board and the kite did:
// KiteSurf.Feel.CruiseTrace logs FEELCRUISE lines for the worked cruise 20 deg above the beam.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelCruiseTrace, "KiteSurf.Feel.CruiseTrace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelCruiseTrace::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
	TestTrue(TEXT("Ride created"), Ride.IsValid());
	if (!Ride.IsValid())
	{
		return false;
	}
	const FRotator BeamReach = Ride.Pawn->GetActorRotation();
	const float Side = Ride.RidingSide();
	const FRotator Heading(0.0f, BeamReach.Yaw + 20.0f * Side, 0.0f);
	Ride.Pawn->SetActorRotation(Heading);
	Ride.Board->Velocity = Heading.Vector() * Ride.Board->Velocity.Size2D();
	int32 Frame = 0;
	for (float T = 0.0f; T < 20.0f; T += KiteFeel::FrameSeconds, ++Frame)
	{
		Ride.HoldKiteBetween(Side, 35.0f, 60.0f);
		Ride.Frame();
		if (Frame % 15 == 0)
		{
			const FVector Force = Ride.Kite->GetLineForce() / 100.0f;
			const FVector Velocity = Ride.Board->Velocity;
			const FBoardStepDebug& Step = Ride.Board->GetLastStepDebug();
			UE_LOG(LogKiteSurf, Display, TEXT("FEELCRUISE t %.2f | clock %.0f elev %.0f | pull %.2f BW up %.2f BW yaw %.0f | alpha %.1f | %.1f kn | heading %+.0f course %+.0f above beam | leeway %.1f heel %.1f | across %.0f N carried %.0f N side %.0f N | harness %d up-of-pull %.0f | state %d"),
				T, Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(), Ride.BodyWeights(Force.Size()), Ride.BodyWeights(Force.Z), FMath::RadiansToDegrees(FMath::Atan2(Force.Y, Force.X)),
				Ride.Kite->GetAngleOfAttackDeg(), Ride.SpeedKnots(),
				Side * FRotator::NormalizeAxis(Ride.Pawn->GetActorRotation().Yaw - BeamReach.Yaw), FMath::RadiansToDegrees(FMath::Atan2(-Velocity.X, FMath::Abs(Velocity.Y))),
				Ride.Board->GetLeewayDeg(), Ride.Board->GetHeelDeg(), Step.PullAcrossN, Step.CarriedN, Step.SideForceN.Size(), Step.bHarnessActive, Step.UpwindOfBeamDeg,
				static_cast<int32>(Ride.Board->GetBoardState()));
		}
	}
	TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	return true;
}

// The kite answers the bar: how long before the nose moves, how long a send takes to reach 12, and
// whether a held bar brings the kite once round.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelKiteAnswersTheBar, "KiteSurf.Feel.KiteAnswersTheBar", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelKiteAnswersTheBar::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Measured 0.08 s, 1.50 s and 1.77 s (main at b2a8834: 0.28 s, 3.5 s and 1.8 s). The latency and
	// the send are at their targets (0.15 s, 2.0 s); the loop's floor is 20% the safe side of its number.
	const float MaxLatencySeconds = 0.15f;
	const float MaxSecondsToZenith = 2.0f;
	const float MaxLoopSeconds = 2.2f;

	FFeelRide Send(DefaultWindKnots, DefaultKiteAreaM2);
	TestTrue(TEXT("Ride created"), Send.IsValid());
	if (!Send.IsValid())
	{
		return false;
	}
	FFeelRide Twin(DefaultWindKnots, DefaultKiteAreaM2);
	const FKiteResponse R = MeasureSendAcross(Send, Twin);
	FFeelRide Loop(DefaultWindKnots, DefaultKiteAreaM2);
	const FLoopResult L = MeasureWaterLoop(Loop);
	UE_LOG(LogKiteSurf, Display, TEXT("FEEL KiteAnswersTheBar: latency %.2f s, to 12 in %.2f s, peak %.0f deg/s round the window; loop completed %d in %.2f s"),
		R.LatencySeconds, R.SecondsToZenith, R.PeakWindowDegPerS, L.bCompleted, L.SecondsFor360);

	TestTrue(FString::Printf(TEXT("The nose is turning within %.2f s of the bar going over (%.2f s)"), MaxLatencySeconds, R.LatencySeconds), R.LatencySeconds >= 0.0f && R.LatencySeconds <= MaxLatencySeconds);
	TestTrue(FString::Printf(TEXT("A sent kite reaches 12 within %.1f s (%.2f s)"), MaxSecondsToZenith, R.SecondsToZenith), R.SecondsToZenith >= 0.0f && R.SecondsToZenith <= MaxSecondsToZenith);
	TestTrue(FString::Printf(TEXT("A held bar loops the kite within %.1f s (%.2f s)"), MaxLoopSeconds, L.SecondsFor360), L.bCompleted && L.SecondsFor360 <= MaxLoopSeconds);
	TestFalse(TEXT("The loop does not put the kite in the water"), L.bKiteCrashed);
	TestFalse(TEXT("Nothing went NaN"), Send.bNaN || Loop.bNaN);
	return true;
}

// Getting going: a water start by diving the kite, and holding a course once up.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelGetsUpAndRides, "KiteSurf.Feel.GetsUpAndRides", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelGetsUpAndRides::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Baseline floors (main at b2a8834: up in 4.6 s, planing 0.96 of a worked cruise). Targets: up in
	// 3 s, planing 1.0 of the cruise, and with no input at all (the hands-off row of the report, 0.2 now).
	// The water start: 2.4 s since the lift-off hold (the dive no longer hops the rider off the water),
	// with no take-off nobody asked for.
	// Hands off: since the owner's decision of 2026-12-06 a centred bar flies the kite back to 12 and
	// parks it ("it should try to go back to 12 when I centre the phone", everywhere), so with nothing
	// touched the kite ends at 12 and the board runs down; the floor on hands-off planing (0.95 while
	// the kite held its clock, workstream A) is gone and the row asserts the park instead. Riding
	// powered is a slight steer held towards the kite's side, which has the floor now.
	// Workstream D: 2.0 s to planing and 1.00 of the worked cruise, running off on the relaxed course.
	const float MaxSecondsToPlaning = 2.5f;
	const float MinPlaningShare = 0.95f;
	const float MinHeldSteerPlaningShare = 0.95f;
	const float HeldSteer = 0.15f;
	const float MaxHandsOffEndClockDeg = 10.0f;

	FFeelRide Start(DefaultWindKnots, DefaultKiteAreaM2);
	TestTrue(TEXT("Ride created"), Start.IsValid());
	if (!Start.IsValid())
	{
		return false;
	}
	const FWaterStart W = MeasureWaterStart(Start);
	FFeelRide Across(DefaultWindKnots, DefaultKiteAreaM2);
	const FCruise C = MeasureCruise(Across, 30.0f);
	FFeelRide HandsOff(DefaultWindKnots, DefaultKiteAreaM2);
	const FCruise H = MeasureCruise(HandsOff, 30.0f, true);
	FFeelRide Held(DefaultWindKnots, DefaultKiteAreaM2);
	const FCruise S = MeasureCruise(Held, 30.0f, false, 0.0f, ECruiseEdge::Relaxed, 35.0f, 60.0f, 1.0f, HeldSteer);
	UE_LOG(LogKiteSurf, Display, TEXT("FEEL GetsUpAndRides: planing %.1f s after starting the dive; worked cruise planing share %.2f at %.1f kn; hands-off planing share %.2f, ending at %.1f kn with the kite at clock %.0f; a steer of %.2f held: planing share %.2f, mean %.1f kn, ending at %.1f kn with the kite at clock %.0f, elevation %.0f deg"),
		W.SecondsToPlaning, C.PlaningShare, C.MeanSpeedKnots, H.PlaningShare, HandsOff.SpeedKnots(), HandsOff.Kite->GetClockDeg(),
		HeldSteer, S.PlaningShare, S.MeanSpeedKnots, Held.SpeedKnots(), Held.Kite->GetClockDeg(), Held.Kite->GetElevationDeg());

	TestTrue(FString::Printf(TEXT("Up and planing within %.0f s of diving the kite (%.1f s)"), MaxSecondsToPlaning, W.SecondsToPlaning), W.SecondsToPlaning >= 0.0f && W.SecondsToPlaning <= MaxSecondsToPlaning);
	TestTrue(FString::Printf(TEXT("With the kite worked the board planes for at least %.2f of a 30 s cruise (%.2f)"), MinPlaningShare, C.PlaningShare), C.PlaningShare >= MinPlaningShare);
	TestEqual(FString::Printf(TEXT("The water start does not throw the rider into the air (highest %.1f m)"), W.MaxHeightCm / 100.0f), W.UnpoppedTakeoffs, 0);
	TestTrue(FString::Printf(TEXT("With nothing touched the kite ends parked within %.0f deg of 12 (clock %.1f)"), MaxHandsOffEndClockDeg, HandsOff.Kite->GetClockDeg()), FMath::Abs(HandsOff.Kite->GetClockDeg()) <= MaxHandsOffEndClockDeg);
	TestEqual(TEXT("and nothing leaves the water on the way there"), H.UnpoppedTakeoffs, 0);
	TestTrue(FString::Printf(TEXT("With a steer of %.2f held towards the kite the board planes for at least %.2f of 30 s (%.2f)"), HeldSteer, MinHeldSteerPlaningShare, S.PlaningShare), S.PlaningShare >= MinHeldSteerPlaningShare);
	TestEqual(TEXT("The kite stays out of the water"), C.KiteCrashes + H.KiteCrashes + S.KiteCrashes, 0);
	TestFalse(TEXT("Nothing went NaN"), Start.bNaN || Across.bNaN || HandsOff.bNaN || Held.bNaN);
	return true;
}

// Ordinary riding in the level's gusts does not throw the rider into the air.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelNoUnintendedLofts, "KiteSurf.Feel.NoUnintendedLofts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelNoUnintendedLofts::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// The target, met since the lift-off hold (UBoardMovementComponent::LiftoffWeightFactor and
	// EdgeHoldPerBodyWeight): nobody leaves the water without a pop, from 18 to 35 kn on the size for
	// the wind and overpowered in 30 kn still on the 9 m^2 (main at b2a8834: 1.5 to 6 a minute).
	struct FRig { float WindKnots; float AreaM2; };
	const FRig Rigs[] = { { 18.0f, 0.0f }, { DefaultWindKnots, DefaultKiteAreaM2 }, { 25.0f, 0.0f }, { 35.0f, 0.0f }, { 30.0f, DefaultKiteAreaM2 } };
	const float RideSeconds = 120.0f;

	for (const FRig& Rig : Rigs)
	{
		for (int32 Seed = 1; Seed <= 2; ++Seed)
		{
			FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, EKiteModel::Loop, true, Seed);
			TestTrue(TEXT("Ride created"), Ride.IsValid());
			if (!Ride.IsValid())
			{
				return false;
			}
			const FString Name = FString::Printf(TEXT("%.0f kn, %.0f m^2, seed %d"), Rig.WindKnots, Ride.Kite->AreaM2, Seed);
			const FCruise C = MeasureCruise(Ride, RideSeconds);
			const float PerMinute = C.UnpoppedTakeoffs * 60.0f / RideSeconds;
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL NoUnintendedLofts %s: %d take-offs without a pop in %.0f s (%.1f a minute), highest %.1f m, hardest pull %.2f BW, rider crashes %d"),
				*Name, C.UnpoppedTakeoffs, RideSeconds, PerMinute, C.MaxHeightCm / 100.0f, C.MaxTensionBW, C.RiderCrashes);
			TestEqual(FString::Printf(TEXT("%s: no take-off without a pop (%.1f a minute, highest %.1f m)"), *Name, PerMinute, C.MaxHeightCm / 100.0f), C.UnpoppedTakeoffs, 0);
			TestEqual(FString::Printf(TEXT("%s: the rider does not crash"), *Name), C.RiderCrashes, 0);
			TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
		}
	}
	return true;
}

// A deliberate jump: load, send, pop as the pull peaks. And the same with one kite loop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelSendAndPopJumps, "KiteSurf.Feel.SendAndPopJumps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelSendAndPopJumps::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Floors 20% the safe side of the measurements with the kite flying through the jump (workstream
	// C): 5.9 m and 3.2 s, landed at 3.9 g and ridden away from at 8.2 kn, the canopy in 13 m/s of air
	// on average (5.9 m, 2.4 s, 8.4 g, 4.9 kn and 9 m/s before, with the kite stalled from the pop to
	// the water; main at b2a8834: 2.5 m and 1.6 s). Targets: 6 m and 3.5 s on the default ride, landed
	// under 6 g and ridden away from, and one loop completed in the air (KiteSurf.Feel.AirLoopCompletes).
	const float MinApexM = 4.7f;
	const float MinAirtimeSeconds = 2.6f;
	const float MaxLandingG = 6.0f;
	const float MinRideAwayKnots = 6.5f;
	const float MinMeanAirspeedMS = 10.4f;
	// The one-button pop: 1.6 m and 1.2 s, ridden away from at 12.9 kn. It was 2.0 m and 1.6 s while a
	// centred bar let the kite climb to 12 through the pop, and the rider then stopped under it (4.7 kn
	// three seconds after landing); the script holds the kite low with a slight steer through the load
	// and again after the landing (a centred bar flies it to 12 since 2026-12-06), so the pop is the
	// board's and the kite still pulls on landing. Target 1.5 to 2 m and 1.2 s, ridden away from.
	const float MinPopApexM = 1.5f;
	const float MaxPopApexM = 2.5f;
	const float MinPopAirtimeSeconds = 1.1f;
	const float MinPopRideAwayKnots = 10.0f;

	FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
	TestTrue(TEXT("Ride created"), Ride.IsValid());
	if (!Ride.IsValid())
	{
		return false;
	}
	const FJump J = MeasureJump(Ride, EPopTiming::Peak);
	FFeelRide PopRide(DefaultWindKnots, DefaultKiteAreaM2);
	const FJump P = MeasureJump(PopRide, EPopTiming::NoSend);
	UE_LOG(LogKiteSurf, Display, TEXT("FEEL SendAndPopJumps: the one-button pop, no send: left the water %d, apex %.1f m, %.1f s in the air, landing %.1f g, crashed %d, rides away %d at %.1f kn"),
		P.bLeftTheWater, P.ApexCm / 100.0f, P.AirtimeSeconds, P.LandingG, P.bCrashed, P.bRidingAway, P.RideAwayKnots);
	TestTrue(TEXT("The button alone, held and let go at cruising speed, takes the rider off the water"), P.bLeftTheWater);
	TestTrue(FString::Printf(TEXT("for a pop of %.1f to %.1f m (%.1f m)"), MinPopApexM, MaxPopApexM, P.ApexCm / 100.0f), P.ApexCm / 100.0f >= MinPopApexM && P.ApexCm / 100.0f <= MaxPopApexM);
	TestTrue(FString::Printf(TEXT("at least %.1f s long (%.1f s)"), MinPopAirtimeSeconds, P.AirtimeSeconds), P.AirtimeSeconds >= MinPopAirtimeSeconds);
	TestFalse(TEXT("and the pop is landed"), P.bCrashed);
	TestTrue(FString::Printf(TEXT("and ridden away from with the kite steered back down: planing at %.0f kn or more 3 s after landing (%.1f kn)"), MinPopRideAwayKnots, P.RideAwayKnots), P.bRidingAway && P.RideAwayKnots >= MinPopRideAwayKnots);
	FFeelRide LoopRide(DefaultWindKnots, DefaultKiteAreaM2);
	const FJump L = MeasureJump(LoopRide, EPopTiming::Peak, true);
	UE_LOG(LogKiteSurf, Display, TEXT("FEEL SendAndPopJumps: apex %.1f m, %.1f s in the air, %.0f m, kite airspeed mean %.0f m/s, landing %.1f g, crashed %d, rides away %d at %.1f kn; with a loop: loops %d, loop pull %.2f BW, apex %.1f m, height lost %.1f m, landing %.1f g, crashed %d, kite crashed %d"),
		J.ApexCm / 100.0f, J.AirtimeSeconds, J.DistanceCm / 100.0f, J.MeanAirspeedMS, J.LandingG, J.bCrashed, J.bRidingAway, J.RideAwayKnots,
		L.Loops, L.LoopPeakPullBW, L.ApexCm / 100.0f, L.LoopHeightLossCm / 100.0f, L.LandingG, L.bCrashed, L.bKiteCrashed);

	TestTrue(TEXT("The send and the pop take the rider off the water"), J.bLeftTheWater);
	TestTrue(FString::Printf(TEXT("The jump is at least %.1f m high (%.1f m)"), MinApexM, J.ApexCm / 100.0f), J.ApexCm / 100.0f >= MinApexM);
	TestTrue(FString::Printf(TEXT("and at least %.1f s long (%.1f s)"), MinAirtimeSeconds, J.AirtimeSeconds), J.AirtimeSeconds >= MinAirtimeSeconds);
	TestFalse(TEXT("The plain jump is landed"), J.bCrashed);
	TestTrue(FString::Printf(TEXT("at %.1f g or less (%.1f g)"), MaxLandingG, J.LandingG), J.LandingG <= MaxLandingG);
	TestTrue(FString::Printf(TEXT("and ridden away from with the kite steered back down: planing at %.1f kn or more 3 s after landing (%.1f kn)"), MinRideAwayKnots, J.RideAwayKnots), J.bRidingAway && J.RideAwayKnots >= MinRideAwayKnots);
	TestTrue(FString::Printf(TEXT("The kite flies through the jump: %.1f m/s or more of air over the canopy on average (%.1f m/s)"), MinMeanAirspeedMS, J.MeanAirspeedMS), J.MeanAirspeedMS >= MinMeanAirspeedMS);
	TestFalse(TEXT("The kite stays out of the water"), J.bKiteCrashed);
	TestTrue(TEXT("The loop jump leaves the water"), L.bLeftTheWater);
	TestFalse(TEXT("Nothing went NaN"), Ride.bNaN || LoopRide.bNaN || PopRide.bNaN);
	return true;
}

// Riding over swell, wave faces and chop does not launch the rider: with no pop asked for, the board
// stays on the water through every crest, in the level's gusts, on the default ride and overpowered
// on the same kite in 30 kn, with the bar at the middle and with it pulled in and the edge loaded (how
// a phone's power stick is held while riding).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelNoLaunchOffWaveCrests, "KiteSurf.Feel.NoLaunchOffWaveCrests", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelNoLaunchOffWaveCrests::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	const float RideSeconds = 60.0f;
	const float MaxClearOfWaterM = 0.6f;
	// The storm sea in 30 kn with the bar at the middle: the kite now answers the worked bar at once
	// and the board runs at 25 to 30 kn, where it skims from crest to crest, up to 1.4 m clear of the
	// troughs without leaving the water's hold (no take-off, no crash; 0.5 m before, at a slower ride).
	// The floor there is that number until the board's speed in a storm is held by the edge
	// (workstream D). 2.15 m since the script holds the kite low with a slight steer inside its band
	// (a centred bar flies it to 12 since 2026-12-06): the kite sits at the low edge of the band
	// instead of hovering through it, at the same 23.5 kn, still with no take-off and no crash.
	const float MaxClearInAStormAt30KnM = 2.6f;
	const TPair<ESea, const TCHAR*> Seas[] = { { ESea::OpenWater, TEXT("open water") }, { ESea::Storm, TEXT("storm") } };
	for (const float WindKnots : { DefaultWindKnots, 30.0f })
	{
		for (const TPair<ESea, const TCHAR*>& Sea : Seas)
		{
			for (const bool bBarIn : { false, true })
			{
				FFeelRide Ride(WindKnots, DefaultKiteAreaM2, EKiteModel::Loop, true, 1);
				TestTrue(TEXT("Ride created"), Ride.IsValid());
				if (!Ride.IsValid())
				{
					return false;
				}
				Ride.SetSea(Sea.Key);
				if (bBarIn)
				{
					Ride.Pawn->SheetKite(1.0f);
					Ride.Pawn->SetLoadHeld(true);
				}
				const FString Name = FString::Printf(TEXT("%.0f kn, 9 m^2, %s sea, bar %s"), WindKnots, Sea.Value, bBarIn ? TEXT("in and the edge loaded") : TEXT("at the middle"));
				const FCruise C = MeasureCruise(Ride, RideSeconds);
				UE_LOG(LogKiteSurf, Display, TEXT("FEEL NoLaunchOffWaveCrests %s: %d take-offs in %.0f s, highest %.1f m; on the water the board was at most %.0f cm clear of it and %.0f cm under it; planing share %.2f at %.1f kn, hardest pull %.2f BW, rider crashes %d"),
					*Name, C.UnpoppedTakeoffs, RideSeconds, C.MaxHeightCm / 100.0f, Ride.MaxClearOfWaterCm, Ride.MaxUnderWaterCm, C.PlaningShare, C.MeanSpeedKnots, C.MaxTensionBW, C.RiderCrashes);
				TestEqual(FString::Printf(TEXT("%s: no take-off without a pop (highest %.1f m)"), *Name, C.MaxHeightCm / 100.0f), C.UnpoppedTakeoffs, 0);
				TestTrue(FString::Printf(TEXT("%s: through the crests the board gets light, not thrown (at most %.0f cm clear of the water)"), *Name, Ride.MaxClearOfWaterCm), Ride.MaxClearOfWaterCm <= (WindKnots > 25.0f && Sea.Key == ESea::Storm ? MaxClearInAStormAt30KnM : MaxClearOfWaterM) * 100.0f);
				TestEqual(FString::Printf(TEXT("%s: the rider does not crash"), *Name), C.RiderCrashes, 0);
				TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
			}
		}
	}
	return true;
}

// The pop does not need exact timing: let go early in the send, as the pull peaks, late, or not at
// all (the lines tear the loaded edge free), the rider still gets a jump. A phone player has one
// jump button and a tilted bar.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelPopTimingIsForgiving, "KiteSurf.Feel.PopTimingIsForgiving", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelPopTimingIsForgiving::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Measured: 20 kn on the 9 m^2: 2.7, 5.2, 5.0 and 2.5 m (1.6, 2.5, 2.4 and 1.4 m at b2a8834); 30 kn
	// on the 9 m^2: 13.8 m at every timing, the lines tearing the loaded edge free before any of them
	// (1.8 m at b2a8834, where a rider torn off got nothing from the edge).
	// With the kite answering sooner (workstream A) the 20 kn jumps are 7.9, 5.9, 4.3 and 1.8 m: a send
	// reaches 12 in 1.5 s where it took 2.4 s, so the early pop catches the whole send, and a button
	// never let go finds the kite already down the far side and gets the one-button pop. The floor of
	// the never-released jump is that pop (1.5 m), and the worst-to-best ratio is over the three
	// timings that let go. In 30 kn it is 13.9 m at every timing, landing at 10.6 g (8.0 g before):
	// over the crash line, until the airborne kite and the landing were done (workstream C): 13.3 m
	// at every timing in 30 kn, landed at 4.4 g, and 7.6, 5.9, 4.0 and 1.8 m in 20 kn, all landed.
	struct FRig { float WindKnots; float MinApexM; float MinHeldApexM; float MaxWorstToBest; bool bMustLand; };
	const FRig Rigs[] = { { DefaultWindKnots, 2.0f, 1.5f, 0.4f, true }, { 30.0f, 8.0f, 8.0f, 0.4f, true } };
	const TPair<EPopTiming, const TCHAR*> Timings[] = { { EPopTiming::Early, TEXT("early") }, { EPopTiming::Peak, TEXT("peak") }, { EPopTiming::Late, TEXT("late") }, { EPopTiming::Hold, TEXT("held") } };
	for (const FRig& Rig : Rigs)
	{
		float Lowest = BIG_NUMBER;
		float Highest = 0.0f;
		for (const TPair<EPopTiming, const TCHAR*>& Timing : Timings)
		{
			FFeelRide Ride(Rig.WindKnots, DefaultKiteAreaM2);
			TestTrue(TEXT("Ride created"), Ride.IsValid());
			if (!Ride.IsValid())
			{
				return false;
			}
			const FJump J = MeasureJump(Ride, Timing.Key);
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL PopTimingIsForgiving %.0f kn, popped %s: apex %.1f m, %.1f s in the air, landing %.1f g, crashed %d"),
				Rig.WindKnots, Timing.Value, J.ApexCm / 100.0f, J.AirtimeSeconds, J.LandingG, J.bCrashed);
			const bool bHeld = Timing.Key == EPopTiming::Hold;
			const float MinApexM = bHeld ? Rig.MinHeldApexM : Rig.MinApexM;
			TestTrue(FString::Printf(TEXT("%.0f kn, popped %s: at least %.1f m (%.1f m)"), Rig.WindKnots, Timing.Value, MinApexM, J.ApexCm / 100.0f), J.ApexCm / 100.0f >= MinApexM);
			if (Rig.bMustLand)
			{
				TestFalse(FString::Printf(TEXT("%.0f kn, popped %s: landed"), Rig.WindKnots, Timing.Value), J.bCrashed);
			}
			TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
			if (!bHeld)
			{
				Lowest = FMath::Min(Lowest, J.ApexCm);
				Highest = FMath::Max(Highest, J.ApexCm);
			}
		}
		TestTrue(FString::Printf(TEXT("%.0f kn: the worst of the timings that let go gets at least %.1f of the best (%.1f m of %.1f m)"), Rig.WindKnots, Rig.MaxWorstToBest, Lowest / 100.0f, Highest / 100.0f), Lowest >= Rig.MaxWorstToBest * Highest);
	}
	return true;
}

// Steering at the bar's middle, where a touch player's bar rests whenever the thumb is off the power
// stick, against the bar right in and right out: on the default ride and on the same kite in 30 kn.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelSteersAtMidBar, "KiteSurf.Feel.SteersAtMidBar", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelSteersAtMidBar::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Before the mid-bar fix (main at b69ef68): latency 0.28 s at the middle on 20 kn. Now 0.08 s and
	// 1.50 s to 12 in 20 kn, 0.07 s and 1.02 s in 30 kn. Targets 0.15 s and 2.0 s.
	const float MaxMidLatencySeconds = 0.15f;
	const float MaxMidSecondsToZenith = 2.0f;
	const TPair<float, const TCHAR*> Bars[] = { { 1.0f, TEXT("in") }, { 0.5f, TEXT("middle") }, { 0.0f, TEXT("out") } };
	for (const float WindKnots : { DefaultWindKnots, 30.0f })
	{
		FKiteResponse Results[3];
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FFeelRide Ride(WindKnots, DefaultKiteAreaM2);
			FFeelRide Twin(WindKnots, DefaultKiteAreaM2);
			TestTrue(TEXT("Rides created"), Ride.IsValid() && Twin.IsValid());
			if (!Ride.IsValid() || !Twin.IsValid())
			{
				return false;
			}
			for (FFeelRide* Each : { &Ride, &Twin })
			{
				Each->StartSheet = Bars[Index].Key;
				Each->Pawn->SheetKite(Bars[Index].Key);
			}
			Results[Index] = MeasureSendAcross(Ride, Twin);
			const FKiteResponse& R = Results[Index];
			UE_LOG(LogKiteSurf, Display, TEXT("FEEL bar %s | %.0fkn %.0fm2 | turn-rate scale %.2f | dead time %.3f s | latency %.2f s | to 12 %.2f s | to far 45 %.2f s | peak turn %.0f deg/s | peak window %.0f deg/s | rider height %.1f m"),
				Bars[Index].Value, WindKnots, DefaultKiteAreaM2, Ride.Kite->GetSteeringTurnRateScale(), Ride.Kite->GetSteeringDeadTimeSeconds(),
				R.LatencySeconds, R.SecondsToZenith, R.SecondsToFarSide, R.PeakTurnDegPerS, R.PeakWindowDegPerS, R.MaxHeightCm / 100.0f);
			TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
		}
		const FKiteResponse& In = Results[0];
		const FKiteResponse& Mid = Results[1];
		TestTrue(FString::Printf(TEXT("%.0f kn: at the bar's middle the nose is turning within %.2f s (%.2f s)"), WindKnots, MaxMidLatencySeconds, Mid.LatencySeconds), Mid.LatencySeconds >= 0.0f && Mid.LatencySeconds <= MaxMidLatencySeconds + KINDA_SMALL_NUMBER);
		TestTrue(FString::Printf(TEXT("%.0f kn: as soon as with the bar right in, within a frame (%.2f against %.2f s)"), WindKnots, Mid.LatencySeconds, In.LatencySeconds), Mid.LatencySeconds <= In.LatencySeconds + KiteFeel::FrameSeconds + KINDA_SMALL_NUMBER);
		TestTrue(FString::Printf(TEXT("%.0f kn: at the bar's middle a sent kite reaches 12 within %.1f s (%.2f s)"), WindKnots, MaxMidSecondsToZenith, Mid.SecondsToZenith), Mid.SecondsToZenith >= 0.0f && Mid.SecondsToZenith <= MaxMidSecondsToZenith);
		TestTrue(FString::Printf(TEXT("%.0f kn: the nose turns at least 90%% as fast at the middle as bar in (%.0f against %.0f deg/s)"), WindKnots, Mid.PeakTurnDegPerS, In.PeakTurnDegPerS), Mid.PeakTurnDegPerS >= 0.9f * In.PeakTurnDegPerS);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// One kite loop in the air: the bar hard over once the climb has run out, until the nose has gone
// once round. It completes, it pulls, the kite stays out of the water and the rider lands and rides
// away, on the default ride and on the same kite in 30 kn.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelAirLoopCompletes, "KiteSurf.Feel.AirLoopCompletes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfFeelAirLoopCompletes::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Measured with the catch (workstream E part 2: the loop never feels more drift than 0.35 of the
	// wind and keeps its wind for a while after), 20 kn: one loop, 2.52 body weights, landed at 3.1 g
	// and ridden away from at 8.0 kn (workstream C: 1.61 body weights, 6.0 g, 9.4 kn; before it no loop
	// completed at any commit, 0.6 body weights, 9.9 g). 30 kn: one loop, 5.63 body weights, landed at
	// 4.7 g, 19.1 kn (workstream C: 2.78, 3.6 g, 10.9 kn; before: none, 1.2, a crash at 13.3 g). The
	// pull's floors are 20% the safe side; the landings' are looser, the measure moves by a g with
	// the timing. Target: 3 body weights or more (docs/physics/feel.md).
	struct FRig { float WindKnots; float MinPullBW; float MaxLandingG; float MinRideAwayKnots; };
	const FRig Rigs[] = { { DefaultWindKnots, 2.0f, 5.0f, 7.5f }, { 30.0f, 4.5f, 6.0f, 8.5f } };
	for (const FRig& Rig : Rigs)
	{
		FFeelRide Ride(Rig.WindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		// The row is flown from a kite parked still in its band, as it was measured until 2026-12-06
		// (FFeelRide::bParkKiteBeforeJump): sent from clock 58 (20 kn) and 59 (30 kn). The pull is very
		// sensitive to how the kite is moving when the send begins, not only to where it is: with the
		// slight steer held instead (sent from 62 and 58) it reads 2.27 and 5.18 BW, and a hand working
		// the bar to keep the kite at 58 reads 2.25 to 2.53 and 4.92 to 5.42 BW with its gains.
		Ride.bParkKiteBeforeJump = true;
		const FJump L = MeasureJump(Ride, EPopTiming::Peak, true);
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL AirLoopCompletes %.0f kn: sent from clock %.1f, loops %d, loop pull %.2f BW, height lost %.1f m, apex %.1f m, %.1f s in the air, landing %.1f g, crashed %d, kite crashed %d, rides away %d at %.1f kn"),
			Rig.WindKnots, L.SendFromClockDeg, L.Loops, L.LoopPeakPullBW, L.LoopHeightLossCm / 100.0f, L.ApexCm / 100.0f, L.AirtimeSeconds, L.LandingG, L.bCrashed, L.bKiteCrashed, L.bRidingAway, L.RideAwayKnots);
		TestTrue(FString::Printf(TEXT("%.0f kn: the kite is sent from where the row is measured, clock 55 to 62 (%.1f)"), Rig.WindKnots, L.SendFromClockDeg), L.SendFromClockDeg >= 55.0f && L.SendFromClockDeg <= 62.0f);
		TestTrue(FString::Printf(TEXT("%.0f kn: the loop jump leaves the water"), Rig.WindKnots), L.bLeftTheWater);
		TestTrue(FString::Printf(TEXT("%.0f kn: one loop completes in the air (%d)"), Rig.WindKnots, L.Loops), L.Loops >= 1);
		TestTrue(FString::Printf(TEXT("%.0f kn: it pulls %.1f body weights or more (%.2f)"), Rig.WindKnots, Rig.MinPullBW, L.LoopPeakPullBW), L.LoopPeakPullBW >= Rig.MinPullBW);
		TestFalse(FString::Printf(TEXT("%.0f kn: the kite stays out of the water"), Rig.WindKnots), L.bKiteCrashed);
		TestFalse(FString::Printf(TEXT("%.0f kn: the rider lands it"), Rig.WindKnots), L.bCrashed);
		TestTrue(FString::Printf(TEXT("%.0f kn: at %.1f g or less (%.1f g)"), Rig.WindKnots, Rig.MaxLandingG, L.LandingG), L.LandingG <= Rig.MaxLandingG);
		TestTrue(FString::Printf(TEXT("%.0f kn: and rides away with the kite steered back down: planing at %.1f kn or more 3 s after (%.1f kn)"), Rig.WindKnots, Rig.MinRideAwayKnots, L.RideAwayKnots), L.bRidingAway && L.RideAwayKnots >= Rig.MinRideAwayKnots);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}
	return true;
}

namespace
{
	/** The sent jumps the two landing tests fly: the default ride at the three timings that let go, and the same kite in 30 kn. */
	struct FSentJump { float WindKnots; KiteFeel::EPopTiming Timing; const TCHAR* Name; };
	const FSentJump SentJumps[] = {
		{ KiteFeel::DefaultWindKnots, KiteFeel::EPopTiming::Early, TEXT("20 kn, popped early") },
		{ KiteFeel::DefaultWindKnots, KiteFeel::EPopTiming::Peak, TEXT("20 kn, popped at the peak") },
		{ KiteFeel::DefaultWindKnots, KiteFeel::EPopTiming::Late, TEXT("20 kn, popped late") },
		{ 30.0f, KiteFeel::EPopTiming::Peak, TEXT("30 kn") } };
}

// After a sent jump the rider rides away: the kite has been brought forward and down before the water
// (the landing approach), so it is pulling as the board touches, and the script then holds it low on
// the side of travel with a slight steer, as a player does (a centred bar would fly it back to 12:
// owner decision 2026-12-06). Before the approach it was overhead or behind and the rider stopped under it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpSentJumpRidesAway, "KiteSurf.Jump.SentJumpRidesAway", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpSentJumpRidesAway::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Measured 3 s after the landing: 8.9, 8.2 and 8.5 kn in 20 kn and 15.4 kn in 30 kn, planing
	// (0.9, 4.9 and 6.2 kn and not planing before; 8.7 kn after a crash in 30 kn). Floor 20% under the
	// slowest. Target: back at the cruise (13 kn).
	const float MinRideAwayKnots = 6.5f;
	for (const FSentJump& Jump : SentJumps)
	{
		FFeelRide Ride(Jump.WindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		const FJump J = MeasureJump(Ride, Jump.Timing);
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL SentJumpRidesAway %s: apex %.1f m, %.1f s in the air, landing %.1f g, crashed %d, kite crashed %d, rides away %d at %.1f kn, kite at clock %.0f"),
			Jump.Name, J.ApexCm / 100.0f, J.AirtimeSeconds, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots, Ride.Kite->GetClockDeg() * Ride.RidingSide());
		TestTrue(FString::Printf(TEXT("%s: a jump (%.1f m)"), Jump.Name, J.ApexCm / 100.0f), J.bLeftTheWater && J.ApexCm >= 300.0f);
		TestFalse(FString::Printf(TEXT("%s: landed, with the kite in the air"), Jump.Name), J.bCrashed || J.bKiteCrashed);
		TestTrue(FString::Printf(TEXT("%s: planing at %.1f kn or more 3 s after the landing, the kite steered back down (%.1f kn)"), Jump.Name, MinRideAwayKnots, J.RideAwayKnots), J.bRidingAway && J.RideAwayKnots >= MinRideAwayKnots);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}
	return true;
}

// The landings of the sent jumps are under 6 g: the kite flies all the way down (the stall guard) and
// is diving forward as the rider reaches the water (the landing approach), so it carries them in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpBigLandingUnderSixG, "KiteSurf.Jump.BigLandingUnderSixG", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpBigLandingUnderSixG::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	// Measured: 5.2, 3.9 and 2.6 g from 7.6, 5.9 and 4.0 m in 20 kn, 4.4 g from 13.3 m in 30 kn (4.9,
	// 8.4 and 7.0 g, and a crash at 10.6 g, before). The ceiling is the target.
	const float MaxLandingG = 6.0f;
	for (const FSentJump& Jump : SentJumps)
	{
		FFeelRide Ride(Jump.WindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		const FJump J = MeasureJump(Ride, Jump.Timing);
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL BigLandingUnderSixG %s: apex %.1f m, %.1f s in the air, landing %.1f g, crashed %d"), Jump.Name, J.ApexCm / 100.0f, J.AirtimeSeconds, J.LandingG, J.bCrashed);
		TestTrue(FString::Printf(TEXT("%s: a jump (%.1f m)"), Jump.Name, J.ApexCm / 100.0f), J.bLeftTheWater && J.ApexCm >= 300.0f);
		TestFalse(FString::Printf(TEXT("%s: landed"), Jump.Name), J.bCrashed);
		TestTrue(FString::Printf(TEXT("%s: at %.1f g or less (%.1f g)"), Jump.Name, MaxLandingG, J.LandingG), J.LandingG > 0.0f && J.LandingG <= MaxLandingG);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
