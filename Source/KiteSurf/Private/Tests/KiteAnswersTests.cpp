#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

#if WITH_DEV_AUTOMATION_TESTS

// The kite answers (feel epic, workstream A; docs/physics/feel.md): with the bar centred the kite
// flies back to 12 (it held its clock until the owner's decision of 2026-12-06), a part bar towards the kite's own side lowers it rather than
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

// Bar centred, nothing switched on: the kite flies back to 12 o'clock on the shortest way and parks
// there, on the water, in the air and after a loop (owner decision 2026-12-06: "it should try to go
// back to 12 when I centre the phone", everywhere; docs/physics/feel.md). Workstream A had a centred
// bar hold the kite where it was (bParkHoldAssist, now off by default and left as the kite school's
// auto-park). Measured per case: the seconds until the kite is within 10 deg of 12 for good, and how
// far past 12 it swung.
namespace KiteAnswers
{
	struct FReturn
	{
		float SettleSeconds = -1.0f; // the last moment the kite was more than SettleBandDeg from 12; -1 never settled
		float OvershootDeg = 0.0f;   // the furthest past 12, on the side it did not come from
		float StartClockDeg = 0.0f;
		float EndClockDeg = 0.0f;
		bool bCrashed = false;
	};

	constexpr float SettleBandDeg = 10.0f;

	/** Bar centred from now: steps with Step for WatchSeconds and reads the return off the kite's clock. */
	template <typename StepType>
	FReturn MeasureReturn(UKiteComponent* Kite, StepType Step, float WatchSeconds = 12.0f)
	{
		FReturn Out;
		Out.StartClockDeg = Kite->GetClockDeg();
		const float FromSide = Out.StartClockDeg >= 0.0f ? 1.0f : -1.0f;
		float LastOutside = 0.0f;
		for (float T = KiteFeel::FrameSeconds; T <= WatchSeconds; T += KiteFeel::FrameSeconds)
		{
			Step();
			const float Clock = Kite->GetClockDeg();
			if (FMath::Abs(Clock) > SettleBandDeg)
			{
				LastOutside = T;
			}
			Out.OvershootDeg = FMath::Max(Out.OvershootDeg, -Clock * FromSide);
			Out.bCrashed |= Kite->IsCrashed();
		}
		Out.EndClockDeg = Kite->GetClockDeg();
		// Outside the band in the last second is "not settled".
		Out.SettleSeconds = LastOutside <= WatchSeconds - 1.0f ? LastOutside : -1.0f;
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteCentredBarReturnsToTwelve, "KiteSurf.Kite.CentredBarReturnsToTwelve", KiteAnswers::Flags)

bool FKiteSurfKiteCentredBarReturnsToTwelve::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	using namespace KiteFeel;
	// Floors about 20% the safe side of the measurements in docs/physics/feel.md.
	const float MaxSettleSeconds = 5.5f;      // from just off the water at 9 or 3 o'clock, standing
	const float MaxLoopSettleSeconds = 2.0f;  // from letting go of a loop
	const float MaxOvershootDeg = 5.0f;       // well inside the settle band on the far side
	const float KiteAreaM2 = 9.0f;
	auto Check = [this, MaxOvershootDeg](const FString& What, const FReturn& R, float MaxSeconds)
	{
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL return %s: from clock %.0f, within %.0f deg of 12 after %.2f s, overshoot %.1f deg, ends at clock %.1f"),
			*What, R.StartClockDeg, SettleBandDeg, R.SettleSeconds, R.OvershootDeg, R.EndClockDeg);
		TestTrue(FString::Printf(TEXT("%s: the kite parks within %.0f deg of 12 in %.1f s or less (%.2f s, ends at clock %.1f)"), *What, SettleBandDeg, MaxSeconds, R.SettleSeconds, R.EndClockDeg),
			R.SettleSeconds >= 0.0f && R.SettleSeconds <= MaxSeconds);
		TestTrue(FString::Printf(TEXT("%s: it swings no more than %.0f deg past 12 (%.1f deg)"), *What, MaxOvershootDeg, R.OvershootDeg), R.OvershootDeg <= MaxOvershootDeg);
		TestFalse(FString::Printf(TEXT("%s: the kite stays out of the water"), *What), R.bCrashed);
	};

	for (const float WindKnots : { 20.0f, 30.0f })
	{
		// Standing, on the water and in the air: from 9 and 3 o'clock just off the water (clock 80, at the
		// floor; at 90 the kite is in the water), from low on each side, from 1 o'clock.
		for (const bool bAir : { false, true })
		{
			for (const float ClockDeg : { 80.0f, -80.0f, 65.0f, -65.0f, 30.0f })
			{
				FStanding Standing(WindKnots, KiteAreaM2);
				TestTrue(TEXT("Fixture created"), Standing.IsValid());
				if (!Standing.IsValid())
				{
					return false;
				}
				TestFalse(TEXT("The park hold is off by default"), Standing.Kite->bParkHoldAssist);
				Standing.Kite->SetWindowPosition(ClockDeg, 8.0f);
				Standing.Kite->SetRiderAirborne(bAir);
				const FReturn R = MeasureReturn(Standing.Kite, [&Standing]() { Standing.Kite->UpdateKite(FrameSeconds); });
				Check(FString::Printf(TEXT("%.0f kn standing %s from clock %.0f"), WindKnots, bAir ? TEXT("in the air") : TEXT("on the water"), ClockDeg), R, MaxSettleSeconds);
				TestTrue(TEXT("with tight lines"), Standing.Kite->AreLinesTaut());
			}

			// After a loop, standing: the bar hard over towards the kite until the nose is most of the way
			// round and the kite is coming back up, then let go.
			for (const float Side : { 1.0f, -1.0f })
			{
				FStanding Standing(WindKnots, KiteAreaM2);
				if (!Standing.IsValid())
				{
					return false;
				}
				Standing.Kite->SetWindowPosition(Side * 45.0f, 8.0f);
				Standing.Kite->SetRiderAirborne(bAir);
				Standing.Fly(0.5f);
				Standing.Kite->SetLoopHeld(true);
				Standing.Kite->SteerKite(Side);
				float T = 0.0f;
				for (; T < 6.0f && FMath::Abs(Standing.Kite->GetTurnDeg()) < 300.0f && !Standing.Kite->IsCrashed(); T += FrameSeconds)
				{
					Standing.Kite->UpdateKite(FrameSeconds);
				}
				TestTrue(FString::Printf(TEXT("%.0f kn, standing %s: the loop came round (%.0f deg in %.2f s)"), WindKnots, bAir ? TEXT("in the air") : TEXT("on the water"), FMath::Abs(Standing.Kite->GetTurnDeg()), T),
					FMath::Abs(Standing.Kite->GetTurnDeg()) >= 300.0f);
				Standing.Kite->SetLoopHeld(false);
				Standing.Kite->SteerKite(0.0f);
				const FReturn R = MeasureReturn(Standing.Kite, [&Standing]() { Standing.Kite->UpdateKite(FrameSeconds); });
				Check(FString::Printf(TEXT("%.0f kn standing %s after a loop to the %s"), WindKnots, bAir ? TEXT("in the air") : TEXT("on the water"), Side > 0.0f ? TEXT("right") : TEXT("left")), R, MaxLoopSettleSeconds);
			}
		}

		// Riding: the kite held low on the riding side as a player holds it, then the bar let go; and
		// the same after a water loop let go as the kite comes back up.
		for (const bool bLoop : { false, true })
		{
			FFeelRide Ride(WindKnots, KiteAreaM2);
			TestTrue(TEXT("Ride created"), Ride.IsValid());
			if (!Ride.IsValid())
			{
				return false;
			}
			const float Side = Ride.RidingSide();
			for (float T = 0.0f; T < 4.0f; T += FrameSeconds)
			{
				Ride.HoldKiteBetween(Side, 40.0f, 55.0f, 0.5f); // the band MeasureWaterLoop loops from
				Ride.Frame();
			}
			if (bLoop)
			{
				Ride.Kite->SetLoopHeld(true);
				Ride.Pawn->SteerKite(Side);
				for (float T = 0.0f; T < 6.0f && FMath::Abs(Ride.Kite->GetTurnDeg()) < 300.0f && !Ride.Kite->IsCrashed(); T += FrameSeconds)
				{
					Ride.Frame();
				}
				TestTrue(FString::Printf(TEXT("%.0f kn, riding: the water loop came round (%.0f deg)"), WindKnots, FMath::Abs(Ride.Kite->GetTurnDeg())), FMath::Abs(Ride.Kite->GetTurnDeg()) >= 300.0f);
				Ride.Kite->SetLoopHeld(false);
			}
			Ride.Pawn->SteerKite(0.0f);
			const FReturn R = MeasureReturn(Ride.Kite, [&Ride]() { Ride.Frame(); });
			Check(FString::Printf(TEXT("%.0f kn riding %s"), WindKnots, bLoop ? TEXT("after a water loop") : TEXT("from the riding clock")), R, bLoop ? MaxLoopSettleSeconds : MaxSettleSeconds);
			TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
		}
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
		// Held low on the riding side first, as a player rides (a centred bar would fly it to 12).
		const float Side = Ride.RidingSide();
		for (float T = 0.0f; T < 3.0f; T += KiteFeel::FrameSeconds)
		{
			Ride.HoldKiteBetween(Side, 45.0f, 60.0f, 0.5f);
			Ride.Frame();
		}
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


// After a short jump the kite is high: a centred bar in the air holds it a little in front of 12
// (AirHoldForwardDeg, 25 deg), and this second in the air is over before the landing approach would
// bring it down (no height is reported here, so there is none). Landing with the bar still centred,
// the kite flies back to 12 and parks, as it does everywhere (owner decision 2026-12-06): the rider
// steers it down to ride away. Only the kite school's auto-park (bParkHoldAssist) still brings it
// down to the riding clock on the side of travel, and a kite parked at 12 that never left the water
// stays there under either.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteParksAtTwelveAfterALanding, "KiteSurf.Kite.ParksAtTwelveAfterALanding", KiteAnswers::Flags)

bool FKiteSurfKiteParksAtTwelveAfterALanding::RunTest(const FString& Parameters)
{
	using namespace KiteAnswers;
	const float AirSeconds = 1.0f;
	const float AfterSeconds = 4.0f;
	const float RideSpeedCmS = 800.0f;
	struct FCase { const TCHAR* Name; float Side; bool bJumped; bool bAutoPark; };
	const FCase Cases[] = {
		{ TEXT("landing, riding right"), 1.0f, true, false },
		{ TEXT("landing, riding left"), -1.0f, true, false },
		{ TEXT("never left the water"), 1.0f, false, false },
		{ TEXT("landing with the school's auto-park, riding right"), 1.0f, true, true },
		{ TEXT("landing with the school's auto-park, riding left"), -1.0f, true, true } };
	for (const FCase& Case : Cases)
	{
		FStanding Standing(20.0f, 9.0f);
		TestTrue(TEXT("Fixture created"), Standing.IsValid());
		if (!Standing.IsValid())
		{
			return false;
		}
		UKiteComponent* Kite = Standing.Kite;
		Kite->bParkHoldAssist = Case.bAutoPark;
		// The wind is along +X: +Y is the right of the window, where the clock is positive.
		Standing.Pawn->GetBoardMovement()->Velocity = FVector(0.0f, Case.Side * RideSpeedCmS, 0.0f);
		Kite->SetWindowPosition(0.0f, 10.0f);
		Kite->SetRiderAirborne(Case.bJumped);
		Standing.Fly(AirSeconds);
		const float ClockInTheAir = Kite->GetClockDeg();
		Kite->SetRiderAirborne(false);
		Standing.Fly(AfterSeconds);
		const float ClockAfter = Kite->GetClockDeg() * Case.Side;
		UE_LOG(LogKiteSurf, Display, TEXT("ParksAtTwelveAfterALanding %s: clock %.0f after %.0f s in the air, %.0f on the riding side %.0f s after landing (elevation %.0f deg)"),
			Case.Name, ClockInTheAir, AirSeconds, ClockAfter, AfterSeconds, Kite->GetElevationDeg());
		// Measured 24 on the side of travel after a jump (the hold's 25 deg forward), 0 on the water.
		TestTrue(FString::Printf(TEXT("%s: the kite is high at the landing, no further forward than the air hold flies it (clock %.0f)"), Case.Name, ClockInTheAir), FMath::Abs(ClockInTheAir) <= Kite->AirHoldForwardDeg + 5.0f);
		if (Case.bAutoPark)
		{
			// Measured 67: the hold leans against the wind the moving rider feels and settles a little low of 55.
			TestTrue(FString::Printf(TEXT("%s: %.0f s later it is down at the riding clock on the side of travel (%.0f, wanted about %.0f)"), Case.Name, AfterSeconds, ClockAfter, Kite->LandingParkClockDeg),
				ClockAfter >= Kite->LandingParkClockDeg - 10.0f && ClockAfter <= Kite->LandingParkClockDeg + 20.0f);
		}
		else
		{
			// Measured 18 on the side of travel: the rider is moving at 8 m/s across a 20 kn wind, and the
			// top of the window they feel leans that far forward of the true wind's 12. Stopped, it is 0
			// (CentredBarReturnsToTwelve).
			const float MaxForwardOfTwelveDeg = 25.0f;
			TestTrue(FString::Printf(TEXT("%s: %.0f s later it is parked at the top of the window the moving rider feels (clock %.1f)"), Case.Name, AfterSeconds, ClockAfter),
				ClockAfter >= -SettleBandDeg && ClockAfter <= MaxForwardOfTwelveDeg);
		}
		TestFalse(TEXT("out of the water"), Kite->IsCrashed());
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
