#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

#if WITH_DEV_AUTOMATION_TESTS

// The kite answers and holds (feel epic, workstream A; docs/physics/feel.md): with the bar centred
// the kite stays where it was put, a part bar towards the kite's own side lowers it rather than
// looping it, the bar's middle steers as well as the bar right in, and a kite with no airspeed
// still turns.

// In KiteAnswers, not at file scope: the module is a unity build and the other tests have their own names.
namespace KiteAnswers
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A rider standing still in steady wind along +X, with the kite as the component's defaults fly it. */
	struct FStanding
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UKiteComponent* Kite = nullptr;

		FStanding(float WindKnots, float KiteAreaM2, EKiteModel Model = EKiteModel::Loop)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			Kite = Pawn ? Pawn->GetKite() : nullptr;
			UWindComponent* Wind = Pawn ? Pawn->GetWind() : nullptr;
			if (!Kite || !Wind)
			{
				Kite = nullptr;
				return;
			}
			Wind->BaseWind = FVector(KiteFeel::KnotsToCmS(WindKnots), 0.0f, 0.0f);
			Wind->GustStrength = 0.0f;
			Wind->DirectionDriftDeg = 0.0f;
			Kite->SetKiteModel(Model);
			Kite->SetKiteSize(KiteAreaM2);
			Kite->SheetKite(Pawn->BarNeutralSheet);
		}

		~FStanding()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}

		bool IsValid() const { return Kite != nullptr; }

		void Fly(float Seconds)
		{
			const int32 Frames = FMath::RoundToInt(Seconds / KiteFeel::FrameSeconds);
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				Kite->UpdateKite(KiteFeel::FrameSeconds);
			}
		}
	};

	inline float AngleBetweenDeg(const FVector& A, const FVector& B)
	{
		return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A.GetSafeNormal(), B.GetSafeNormal()), -1.0f, 1.0f)));
	}
}

// Bar centred, nothing switched on: the kite stays at the clock position it was left at. It used
// to drift up the window edge to 12 and take the power with it (bParkHoldAssist was off by default).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteHoldsItsClockByDefault, "KiteSurf.Kite.HoldsItsClockByDefault", KiteAnswers::Flags)

bool FKiteSurfKiteHoldsItsClockByDefault::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	const float HoldSeconds = 20.0f;
	const float MaxDriftDeg = 6.0f;
	for (const float ClockDeg : { 65.0f, -65.0f, 30.0f })
	{
		FStanding Standing(20.0f, 9.0f);
		TestTrue(TEXT("Fixture created"), Standing.IsValid());
		if (!Standing.IsValid())
		{
			return false;
		}
		TestTrue(TEXT("The hold is on by default"), Standing.Kite->bParkHoldAssist);
		Standing.Kite->SetWindowPosition(ClockDeg, 8.0f);
		float WorstDriftDeg = 0.0f;
		for (float T = 0.0f; T < HoldSeconds; T += KiteFeel::FrameSeconds)
		{
			Standing.Kite->UpdateKite(KiteFeel::FrameSeconds);
			WorstDriftDeg = FMath::Max(WorstDriftDeg, FMath::Abs(FMath::FindDeltaAngleDegrees(Standing.Kite->GetClockDeg(), ClockDeg)));
		}
		UE_LOG(LogKiteSurf, Display, TEXT("HoldsItsClockByDefault: left at clock %.0f, %.0f s later at %.1f (worst drift %.1f deg), elevation %.0f deg"),
			ClockDeg, HoldSeconds, Standing.Kite->GetClockDeg(), WorstDriftDeg, Standing.Kite->GetElevationDeg());
		TestTrue(FString::Printf(TEXT("Left at clock %.0f with the bar centred, the kite never drifts more than %.0f deg in %.0f s (%.1f deg)"), ClockDeg, MaxDriftDeg, HoldSeconds, WorstDriftDeg), WorstDriftDeg <= MaxDriftDeg);
		TestTrue(TEXT("with tight lines"), Standing.Kite->AreLinesTaut());
		TestFalse(TEXT("out of the water"), Standing.Kite->IsCrashed());
	}
	return true;
}

// Riding, a part bar towards the kite's own side lowers the kite down its side of the window and the
// floor rule holds it off the water; it takes a firm bar to loop it (WaterLoopFullBarThreshold). The
// clock rule used to loop the kite for any bar from 35 deg round, and a part bar flies a wide loop
// that ends in the water.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKitePartBarLowersTheKite, "KiteSurf.Kite.PartBarLowersTheKite", KiteAnswers::Flags)

bool FKiteSurfKitePartBarLowersTheKite::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	using namespace KiteFeel;
	struct FRig { float WindKnots; float AreaM2; EKiteModel Model; const TCHAR* Name; };
	const FRig Rigs[] = {
		{ 20.0f, 9.0f, EKiteModel::Loop, TEXT("20 kn, 9 m^2") },
		{ 12.0f, 17.0f, EKiteModel::Boost, TEXT("12 kn, 17 m^2 Boost") },
	};
	const float HeldSeconds = 8.0f;
	for (const FRig& Rig : Rigs)
	{
		FFeelRide Ride(Rig.WindKnots, Rig.AreaM2, Rig.Model);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		Ride.Simulate(3.0f);
		const float Side = Ride.Kite->GetClockDeg() >= 0.0f ? 1.0f : -1.0f;
		const float StartClockDeg = Ride.Kite->GetClockDeg() * Side;
		const float StartElevationDeg = Ride.Kite->GetElevationDeg();
		TestTrue(FString::Printf(TEXT("%s: the kite starts far enough round for the loop rule (clock %.0f)"), Rig.Name, StartClockDeg), StartClockDeg >= Ride.Kite->LoopClockDeg);

		Ride.Pawn->SteerKite(Side * 0.5f);
		bool bLooped = false;
		float LowestElevationDeg = 90.0f;
		for (float T = 0.0f; T < HeldSeconds; T += KiteFeel::FrameSeconds)
		{
			Ride.Frame();
			bLooped |= Ride.Kite->IsLooping();
			LowestElevationDeg = FMath::Min(LowestElevationDeg, Ride.Kite->GetElevationDeg());
		}
		UE_LOG(LogKiteSurf, Display, TEXT("PartBarLowersTheKite (%s): half a bar towards the kite for %.0f s from clock %.0f, elevation %.0f: looped %d, lowest elevation %.1f deg, ends at clock %.0f, elevation %.1f, kite crashes %d, %.1f kn"),
			Rig.Name, HeldSeconds, StartClockDeg, StartElevationDeg, bLooped, LowestElevationDeg, Ride.Kite->GetClockDeg() * Side, Ride.Kite->GetElevationDeg(), Ride.KiteCrashes, Ride.SpeedKnots());
		TestFalse(FString::Printf(TEXT("%s: half a bar towards the kite does not loop it"), Rig.Name), bLooped);
		TestEqual(FString::Printf(TEXT("%s: the kite stays out of the water"), Rig.Name), Ride.KiteCrashes, 0);
		TestTrue(FString::Printf(TEXT("%s: it comes down its side of the window (elevation %.1f from %.1f deg)"), Rig.Name, Ride.Kite->GetElevationDeg(), StartElevationDeg), Ride.Kite->GetElevationDeg() < StartElevationDeg - 3.0f);
		TestTrue(FString::Printf(TEXT("%s: and the floor holds it up (lowest %.1f deg, floor %.0f)"), Rig.Name, LowestElevationDeg, Ride.Kite->MinElevationDeg), LowestElevationDeg >= Ride.Kite->MinElevationDeg - 4.0f);
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);

		// The firm bar still loops it.
		Ride.Pawn->SteerKite(0.0f);
		Ride.Simulate(2.0f);
		Ride.Pawn->SteerKite(Side);
		bool bFirmLooped = false;
		for (float T = 0.0f; T < 3.0f && !bFirmLooped; T += KiteFeel::FrameSeconds)
		{
			Ride.Frame();
			bFirmLooped = Ride.Kite->IsLooping();
		}
		TestTrue(FString::Printf(TEXT("%s: the full bar towards the kite loops it"), Rig.Name), bFirmLooped);
	}
	return true;
}

// Resting the bar costs no steering: at the bar's middle (where a spring-loaded bar and a touch
// player's power stick rest) the kite turns as fast and as soon as with the bar right in. Only a bar
// pushed out past the middle softens the steering, and never below 70% of the turn rate. Before, the
// turn rate and the dead time followed the sheet over the whole throw, and a touch player whose thumb
// was off the power stick flew a kite that turned 27% slower and later ("the steerability got worse").
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteSteersAsWellAtMidBarAsBarIn, "KiteSurf.Kite.SteersAsWellAtMidBarAsBarIn", KiteAnswers::Flags)

bool FKiteSurfKiteSteersAsWellAtMidBarAsBarIn::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	const float Sheets[] = { 1.0f, 0.5f, 0.25f, 0.0f };
	const float TurnWindowSeconds = 0.3f;
	const float AnsweredDeg = 2.0f;
	for (const float WindKnots : { 20.0f, 30.0f })
	{
		float TurnedDeg[4] = {};
		float AnswerSeconds[4] = {};
		float Scale[4] = {};
		float DeadTime[4] = {};
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FStanding Standing(WindKnots, 9.0f);
			TestTrue(TEXT("Fixture created"), Standing.IsValid());
			if (!Standing.IsValid())
			{
				return false;
			}
			UKiteComponent* Kite = Standing.Kite;
			// The same kite up to the bar going over: settled at the middle, where the pawn rests it.
			Kite->SetWindowPosition(55.0f, 8.0f);
			Standing.Fly(3.0f);
			Kite->SheetKite(Sheets[Index]);
			Scale[Index] = Kite->GetSteeringTurnRateScale();
			DeadTime[Index] = Kite->GetSteeringDeadTimeSeconds();
			// The loop input sends the bar straight to the kite, so this is the turn law and not the assist.
			Kite->SetLoopHeld(true);
			Kite->SteerKite(-1.0f);
			const FVector NoseAtBar = Kite->GetKiteHeading();
			AnswerSeconds[Index] = -1.0f;
			// How far the nose goes round in TurnWindowSeconds from when the bar reaches the canopy.
			FVector NoseAtCanopy = NoseAtBar;
			for (float T = KiteFeel::FrameSeconds; T <= DeadTime[Index] + TurnWindowSeconds + 0.5f * KiteFeel::FrameSeconds; T += KiteFeel::FrameSeconds)
			{
				Kite->UpdateKite(KiteFeel::FrameSeconds);
				if (AnswerSeconds[Index] < 0.0f && AngleBetweenDeg(NoseAtBar, Kite->GetKiteHeading()) >= AnsweredDeg)
				{
					AnswerSeconds[Index] = T;
				}
				if (T <= DeadTime[Index] + 0.5f * KiteFeel::FrameSeconds)
				{
					NoseAtCanopy = Kite->GetKiteHeading();
				}
				TurnedDeg[Index] = AngleBetweenDeg(NoseAtCanopy, Kite->GetKiteHeading());
			}
			TestFalse(TEXT("The kite stays in the air"), Kite->IsCrashed());
		}
		UE_LOG(LogKiteSurf, Display, TEXT("SteersAsWellAtMidBarAsBarIn (%.0f kn, 9 m^2): bar in / middle / quarter / out: turn-rate scale %.2f / %.2f / %.2f / %.2f, dead time %.3f / %.3f / %.3f / %.3f s, nose answers (2 deg) after %.3f / %.3f / %.3f / %.3f s, turns %.1f / %.1f / %.1f / %.1f deg in the %.1f s after the bar reaches it"),
			WindKnots, Scale[0], Scale[1], Scale[2], Scale[3], DeadTime[0], DeadTime[1], DeadTime[2], DeadTime[3],
			AnswerSeconds[0], AnswerSeconds[1], AnswerSeconds[2], AnswerSeconds[3], TurnedDeg[0], TurnedDeg[1], TurnedDeg[2], TurnedDeg[3], TurnWindowSeconds);

		TestTrue(FString::Printf(TEXT("%.0f kn: at the bar's middle the turn rate is at least 90%% of bar in (%.0f%%)"), WindKnots, 100.0f * Scale[1]), Scale[1] >= 0.9f * Scale[0]);
		TestTrue(FString::Printf(TEXT("%.0f kn: at the bar's middle there is no added dead time (%.3f s against %.3f s bar in)"), WindKnots, DeadTime[1], DeadTime[0]), DeadTime[1] <= DeadTime[0] + KINDA_SMALL_NUMBER);
		TestTrue(FString::Printf(TEXT("%.0f kn: bar in, the dead time is under 0.06 s (%.3f s)"), WindKnots, DeadTime[0]), DeadTime[0] <= 0.06f);
		TestTrue(FString::Printf(TEXT("%.0f kn: a bar pushed out past the middle softens the steering (%.2f, then %.2f right out)"), WindKnots, Scale[2], Scale[3]), Scale[2] < Scale[1] && Scale[3] < Scale[2]);
		TestTrue(FString::Printf(TEXT("%.0f kn: but never below 70%% of the turn rate (%.0f%% right out)"), WindKnots, 100.0f * Scale[3]), Scale[3] >= 0.7f - KINDA_SMALL_NUMBER);
		TestTrue(FString::Printf(TEXT("%.0f kn: nor by more than 0.15 s of dead time (%.3f s right out)"), WindKnots, DeadTime[3]), DeadTime[3] > DeadTime[1] && DeadTime[3] <= 0.15f);
		// And as flown: the nose goes round as far in the same time, and starts as soon.
		TestTrue(FString::Printf(TEXT("%.0f kn: flown, the nose turns at least 90%% as far at the middle as bar in in %.1f s (%.1f against %.1f deg)"), WindKnots, TurnWindowSeconds, TurnedDeg[1], TurnedDeg[0]), TurnedDeg[1] >= 0.9f * TurnedDeg[0]);
		TestTrue(FString::Printf(TEXT("%.0f kn: and answers within a frame of bar in (%.3f against %.3f s)"), WindKnots, AnswerSeconds[1], AnswerSeconds[0]), AnswerSeconds[1] > 0.0f && AnswerSeconds[1] <= AnswerSeconds[0] + KiteFeel::FrameSeconds + KINDA_SMALL_NUMBER);
		TestTrue(FString::Printf(TEXT("%.0f kn: flown, the bar right out still turns the nose at least half as far once it answers, with the canopy unloading too (%.1f against %.1f deg)"), WindKnots, TurnedDeg[3], TurnedDeg[0]), TurnedDeg[3] >= 0.5f * TurnedDeg[0]);
		TestTrue(FString::Printf(TEXT("%.0f kn: and less far than at the middle (%.1f against %.1f deg)"), WindKnots, TurnedDeg[3], TurnedDeg[1]), TurnedDeg[3] < TurnedDeg[1]);
	}
	return true;
}

// A kite with no airspeed still answers a bar that dives it: turning the nose down, the bar's turn
// rate is never less than at MinSteeringFlowMS. It used to be the chordwise airspeed over the turning
// radius, so a stopped or parked kite hardly answered the bar. Turning the nose up still takes
// airspeed: a floor there stalls a slow kite into the water (KiteSurf.Kite.SteerBothWays).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteSlowKiteStillTurns, "KiteSurf.Kite.SlowKiteStillTurns", KiteAnswers::Flags)

bool FKiteSurfKiteSlowKiteStillTurns::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	const float TurnWindowSeconds = 0.3f;
	float TurnedDeg[2] = {};
	float AirspeedMS[2] = {};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		// A big kite parked at the window's edge in light wind: about as slow as a flying kite gets.
		FStanding Standing(10.0f, 14.0f, EKiteModel::Boost);
		TestTrue(TEXT("Fixture created"), Standing.IsValid());
		if (!Standing.IsValid())
		{
			return false;
		}
		UKiteComponent* Kite = Standing.Kite;
		if (Index == 1)
		{
			Kite->MinSteeringFlowMS = 0.0f; // the plain law
		}
		Kite->SetWindowPosition(55.0f, 5.0f);
		Standing.Fly(3.0f);
		AirspeedMS[Index] = Kite->GetAirspeedCmS() / 100.0f;
		// Bar towards the kite's own side: nose down, a dive for speed.
		Kite->SetLoopHeld(true);
		Kite->SteerKite(1.0f);
		Standing.Fly(Kite->GetSteeringDeadTimeSeconds());
		const FVector NoseAtBar = Kite->GetKiteHeading();
		Standing.Fly(TurnWindowSeconds);
		TurnedDeg[Index] = AngleBetweenDeg(NoseAtBar, Kite->GetKiteHeading());
	}
	UE_LOG(LogKiteSurf, Display, TEXT("SlowKiteStillTurns: 14 m^2 parked in 10 kn, airspeed %.1f m/s: the full bar turns the nose %.0f deg/s; with the plain law (airspeed %.1f m/s) %.0f deg/s"),
		AirspeedMS[0], TurnedDeg[0] / TurnWindowSeconds, AirspeedMS[1], TurnedDeg[1] / TurnWindowSeconds);
	TestTrue(FString::Printf(TEXT("The parked kite is slow (%.1f m/s, under MinSteeringFlowMS)"), AirspeedMS[0]), AirspeedMS[0] < 10.0f);
	TestTrue(FString::Printf(TEXT("The slow kite turns down at 30 deg/s or more at full bar (%.0f deg/s)"), TurnedDeg[0] / TurnWindowSeconds), TurnedDeg[0] / TurnWindowSeconds >= 30.0f);
	TestTrue(FString::Printf(TEXT("faster than the plain airspeed law turned it (%.0f against %.0f deg/s)"), TurnedDeg[0] / TurnWindowSeconds, TurnedDeg[1] / TurnWindowSeconds), TurnedDeg[0] > 1.2f * TurnedDeg[1]);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// After a short jump the kite is high: a centred bar in the air holds it a little in front of 12
// (AirHoldForwardDeg, 25 deg), and this second in the air is over before the landing approach would
// bring it down (no height is reported here, so there is none). Landing with the bar still centred,
// the hold brings it down to the riding clock on the side the board is travelling, where it pulls,
// instead of keeping it high where the rider stops under it. A kite parked at 12 that never left the
// water stays there (the water start), and so does one with the landing clock off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteComesDownToRideAfterALanding, "KiteSurf.Kite.ComesDownToRideAfterALanding", KiteAnswers::Flags)

bool FKiteSurfKiteComesDownToRideAfterALanding::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	const float AirSeconds = 1.0f;
	const float AfterSeconds = 4.0f;
	const float RideSpeedCmS = 800.0f;
	struct FCase { const TCHAR* Name; float Side; bool bJumped; float LandingClockDeg; };
	const FCase Cases[] = {
		{ TEXT("landing, riding right"), 1.0f, true, -1.0f },
		{ TEXT("landing, riding left"), -1.0f, true, -1.0f },
		{ TEXT("landing with the landing clock off"), 1.0f, true, 0.0f },
		{ TEXT("never left the water"), 1.0f, false, -1.0f } };
	for (const FCase& Case : Cases)
	{
		FStanding Standing(20.0f, 9.0f);
		TestTrue(TEXT("Fixture created"), Standing.IsValid());
		if (!Standing.IsValid())
		{
			return false;
		}
		UKiteComponent* Kite = Standing.Kite;
		if (Case.LandingClockDeg >= 0.0f)
		{
			Kite->LandingParkClockDeg = Case.LandingClockDeg;
		}
		// The wind is along +X: +Y is the right of the window, where the clock is positive.
		Standing.Pawn->GetBoardMovement()->Velocity = FVector(0.0f, Case.Side * RideSpeedCmS, 0.0f);
		Kite->SetWindowPosition(0.0f, 10.0f);
		Kite->SetRiderAirborne(Case.bJumped);
		Standing.Fly(AirSeconds);
		const float ClockInTheAir = Kite->GetClockDeg();
		Kite->SetRiderAirborne(false);
		Standing.Fly(AfterSeconds);
		const float ClockAfter = Kite->GetClockDeg() * Case.Side;
		UE_LOG(LogKiteSurf, Display, TEXT("ComesDownToRideAfterALanding %s: clock %.0f after %.0f s in the air, %.0f on the riding side %.0f s after landing (elevation %.0f deg)"),
			Case.Name, ClockInTheAir, AirSeconds, ClockAfter, AfterSeconds, Kite->GetElevationDeg());
		// Measured 24 on the side of travel after a jump (the hold's 25 deg forward), 0 on the water.
		TestTrue(FString::Printf(TEXT("%s: the kite is high at the landing, no further forward than the air hold flies it (clock %.0f)"), Case.Name, ClockInTheAir), FMath::Abs(ClockInTheAir) <= Kite->AirHoldForwardDeg + 5.0f);
		if (Case.bJumped && Case.LandingClockDeg != 0.0f)
		{
			// Measured 67: the hold leans against the wind the moving rider feels and settles a little low of 55.
			TestTrue(FString::Printf(TEXT("%s: %.0f s later it is down at the riding clock on the side of travel (%.0f, wanted about %.0f)"), Case.Name, AfterSeconds, ClockAfter, Kite->LandingParkClockDeg),
				ClockAfter >= Kite->LandingParkClockDeg - 10.0f && ClockAfter <= Kite->LandingParkClockDeg + 20.0f);
		}
		else
		{
			// Measured 37 after the jump (left at 24 by the air hold) and 15 on the water: held where it
			// was left, high in the window and well short of the riding clock.
			TestTrue(FString::Printf(TEXT("%s: it stays high, where it was left (clock %.0f)"), Case.Name, ClockAfter), FMath::Abs(ClockAfter) <= 45.0f);
		}
		TestFalse(TEXT("out of the water"), Kite->IsCrashed());
	}
	return true;
}
