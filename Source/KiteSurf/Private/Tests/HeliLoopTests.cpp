#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"
#include "InputActionValue.h"
#include "UI/KiteSurfTouchInput.h"
#include "Tricks/TrickRecognition.h"
#include "Tricks/TrickNaming.h"
#include "Tricks/TrickScoring.h"
#include "Tricks/LandingEvaluator.h"

// Heli loops (docs/jumping.md, "Heli loops"): a loop flown after the apex with the kite high spins
// over the rider like a rotor and holds their fall (UKiteComponent::HeliFloatMaxAccelMS2 and the
// carry after it, HeliCarrySinkMS). The scripted jump is FeelBench's MeasureJump on the 9 m^2 in 20
// and 30 kn, bar centred in the air; the helis are the bar held full the way the kite was sent from
// the moment the rider starts down until the kite has turned that many times round, then centred.

namespace HeliTest
{
	using namespace KiteFeel;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** How the bar reaches the rider: set directly, or through the phone's tilt bar or kite stick and the steer action. */
	enum class EHeliInput : uint8 { Direct, Tilt, TouchStick };

	struct FHeliJump
	{
		FJump Jump;
		float SinkMS = 0.0f;            // at touchdown, relative to the water
		float ApexBeforeHeliCm = 0.0f;  // the highest before the first heli's bar went over
		float MaxAfterHeliCm = 0.0f;    // the highest after it
		float HeliEndAir = -1.0f;       // seconds in the air when the last heli's bar was centred
		int32 HeliTurns = 0;            // the kite's heli count at the end of the flight
		int32 Haptics = 0;              // pulses played in the air
		ELandingGrade Grade = ELandingGrade::Crash;
		float KiteElevationAtLandingDeg = 0.0f;
		float MinHeliElevationDeg = 90.0f; // the kite's lowest while the helis' bar was over
		FString Name;                   // the flight's loops, recognised and named
	};

	/** The steer value a full input on the phone sends through the rider's steer action. */
	float PhoneSteer(EHeliInput Input, float Direction, const AKiteRiderPawn& Pawn)
	{
		float Steer = Direction;
		if (Input == EHeliInput::Tilt)
		{
			// The phone rolled 30 deg past its calibrated hold, the bar's end down that way.
			FKiteTiltBar Bar;
			Bar.Calibrate(KiteTilt::ScreenUpFor(0.0f, KiteTilt::DefaultHoldPitchDeg));
			Steer = Bar.GetSteer(KiteTilt::ScreenUpFor(30.0f * Direction, KiteTilt::DefaultHoldPitchDeg));
		}
		else if (Input == EHeliInput::TouchStick)
		{
			// The kite stick (Drag mode) pushed to its rim.
			FKiteTouchStick Stick;
			Stick.Radius = 60.0f;
			Stick.Begin(0, FVector2D(500.0f, 200.0f));
			Stick.Move(FVector2D(500.0f + 60.0f * Direction, 200.0f));
			Steer = static_cast<float>(Stick.GetValue().X);
		}
		return KiteTouch::UnshapeStickSteer(Steer, Pawn.StickSteerDeadZone, Pawn.StickSteerFullBarAt);
	}

	/**
	 * The jump with Helis heli turns (0: none), begun once the rider sinks StartSinkMS (0: at the
	 * apex), no sooner than MinStartAir into the flight and no higher than StartBelowCm.
	 */
	FHeliJump Fly(float WindKnots, int32 Helis, float StartSinkMS = 0.0f, EHeliInput Input = EHeliInput::Direct, float MinStartAir = 0.0f, float StartBelowCm = UE_BIG_NUMBER)
	{
		FHeliJump Out;
		FFeelRide Ride(WindKnots, DefaultKiteAreaM2);
		if (!Ride.IsValid())
		{
			return Out;
		}
		// For tuning: -HeliAccel= -HeliGain= -HeliRise= -HeliCarrySink= -HeliCarryS= -HeliShare= override the tunables.
		FParse::Value(FCommandLine::Get(), TEXT("HeliAccel="), Ride.Kite->HeliFloatMaxAccelMS2);
		FParse::Value(FCommandLine::Get(), TEXT("HeliGain="), Ride.Kite->HeliFloatGainPerS);
		FParse::Value(FCommandLine::Get(), TEXT("HeliRise="), Ride.Kite->HeliFloatRiseMS);
		FParse::Value(FCommandLine::Get(), TEXT("HeliCarrySink="), Ride.Kite->HeliCarrySinkMS);
		FParse::Value(FCommandLine::Get(), TEXT("HeliCarryS="), Ride.Kite->HeliCarrySeconds);
		FParse::Value(FCommandLine::Get(), TEXT("HeliShare="), Ride.Kite->HeliFloatChainShare);
		const float Side = Ride.RidingSide();
		const float Direction = -Side; // the way MeasureJump sends the kite, and loops it
		bool bStarted = false;
		bool bDone = Helis <= 0;
		float TurnedDeg = 0.0f;
		float TurnAtStart = 0.0f;
		float ApexKiteSeconds = -1.0f;
		float TakeoffKiteSeconds = -1.0f;
		float TakeoffHeightCm = 0.0f;
		int32 HapticsBefore = 0;
		const int32 FirstRecord = Ride.Kite->GetLoopRecordCount();
		Out.Jump = MeasureJump(Ride, EPopTiming::Peak, false, 0.6f, 5.0f, 200.0f, 1.0f, [&](float Air)
		{
			if (TakeoffKiteSeconds < 0.0f)
			{
				TakeoffKiteSeconds = Ride.Kite->GetSimTimeSeconds();
				HapticsBefore = Ride.Pawn->GetHapticCount();
			}
			const float HeightCm = Ride.Board->GetCurrentJumpHeight();
			const float VzMS = 0.01f * static_cast<float>(Ride.Board->Velocity.Z);
			if (ApexKiteSeconds < 0.0f && VzMS < 0.0f)
			{
				ApexKiteSeconds = Ride.Kite->GetSimTimeSeconds();
			}
			if (!bStarted && !bDone && Air >= MinStartAir && HeightCm <= StartBelowCm && VzMS <= -StartSinkMS && ApexKiteSeconds >= 0.0f)
			{
				bStarted = true;
				TurnAtStart = Ride.Kite->GetTurnDeg();
			}
			if (!bStarted)
			{
				Out.ApexBeforeHeliCm = FMath::Max(Out.ApexBeforeHeliCm, HeightCm);
			}
			else
			{
				Out.MaxAfterHeliCm = FMath::Max(Out.MaxAfterHeliCm, HeightCm);
			}
			if (bStarted && !bDone)
			{
				TurnedDeg = FMath::Abs(Ride.Kite->GetTurnDeg() - TurnAtStart);
				if (TurnedDeg >= 360.0f * Helis - 15.0f)
				{
					bDone = true;
					Out.HeliEndAir = Air;
				}
			}
			if (bStarted && !bDone)
			{
				Out.MinHeliElevationDeg = FMath::Min(Out.MinHeliElevationDeg, Ride.Kite->GetElevationDeg());
			}
			const float Steer = bStarted && !bDone ? Direction : 0.0f;
			if (Input == EHeliInput::Direct || Steer == 0.0f)
			{
				Ride.Pawn->SteerKite(Steer);
			}
			else
			{
				Ride.Pawn->OnSteerTriggered(FInputActionValue(PhoneSteer(Input, Steer, *Ride.Pawn)));
			}
			Out.HeliTurns = FMath::Max(Out.HeliTurns, Ride.Kite->GetHeliTurns());
			Out.KiteElevationAtLandingDeg = Ride.Kite->GetElevationDeg();
			Out.Haptics = Ride.Pawn->GetHapticCount() - HapticsBefore;
		});
		Out.SinkMS = Ride.Board->GetLastLandingSinkMS();
		Out.Grade = Ride.Board->GetLastLandingVerdict().Grade;

		// The flight's kite loops, recognised and named as the jump record would.
		FJumpRecord Record;
		Record.ApexHeightCm = Out.Jump.ApexCm;
		Record.AirtimeSeconds = Out.Jump.AirtimeSeconds;
		Record.LandingYawDeg = 0.0f;
		Record.LandingG = Out.Jump.LandingG;
		Record.KiteElevationAtLandingDeg = Out.KiteElevationAtLandingDeg;
		const TArray<FKiteLoopRecord>& Records = Ride.Kite->GetLoopRecords();
		const int32 NewRecords = Ride.Kite->GetLoopRecordCount() - FirstRecord;
		for (int32 Index = FMath::Max(Records.Num() - NewRecords, 0); Index < Records.Num(); ++Index)
		{
			FJumpLoop Loop;
			Loop.Loop = Records[Index];
			Loop.StartSinceTakeoffSeconds = Records[Index].StartTimeSeconds - TakeoffKiteSeconds;
			Loop.StartSinceApexSeconds = ApexKiteSeconds >= 0.0f ? Records[Index].StartTimeSeconds - ApexKiteSeconds : -1.0f;
			Loop.RiderHeightAtStartCm = TakeoffHeightCm;
			Record.Loops.Add(Loop);
		}
		Out.Name = Record.Loops.Num() > 0 ? TrickNaming::Name(TrickRecognition::SignatureFromJump(Record)) : FString(TEXT("Straight air"));
		return Out;
	}

	void Log(const TCHAR* What, float WindKnots, int32 Helis, const FHeliJump& H)
	{
		UE_LOG(LogKiteSurf, Display, TEXT("FEEL heli | %s | %.0f kn | helis %d (kite counted %d) | apex %.2f m, after the heli %.2f m | airtime %.2f s | heli ends %.2f s, %.2f s before touchdown | sink %.2f m/s | landing %.2f g | grade %d | kite %.0f deg, lowest in the helis %.0f | crashed %d | rides away %d at %.1f kn | haptics %d | name %s"),
			What, WindKnots, Helis, H.HeliTurns, H.ApexBeforeHeliCm / 100.0f, H.MaxAfterHeliCm / 100.0f, H.Jump.AirtimeSeconds, H.HeliEndAir, H.HeliEndAir >= 0.0f ? H.Jump.AirtimeSeconds - H.HeliEndAir : -1.0f,
			H.SinkMS, H.Jump.LandingG, static_cast<int32>(H.Grade), H.KiteElevationAtLandingDeg, H.MinHeliElevationDeg, H.Jump.bCrashed, H.Jump.bRidingAway, H.Jump.RideAwayKnots, H.Haptics, *H.Name);
	}
}

// One heli from the apex adds a second or more to the jump in 20 kn, and something in 30 kn; two add
// more than one; each is named and landed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelHeliLoopExtendsHangTime, "KiteSurf.Feel.HeliLoopExtendsHangTime", HeliTest::Flags)

bool FKiteSurfFeelHeliLoopExtendsHangTime::RunTest(const FString& Parameters)
{
	using namespace HeliTest;
	for (const float WindKnots : { 20.0f, 30.0f })
	{
		const FHeliJump None = Fly(WindKnots, 0);
		const FHeliJump One = Fly(WindKnots, 1);
		const FHeliJump Two = Fly(WindKnots, 2);
		const FHeliJump Three = Fly(WindKnots, 3);
		Log(TEXT("no heli"), WindKnots, 0, None);
		Log(TEXT("from the apex"), WindKnots, 1, One);
		Log(TEXT("from the apex"), WindKnots, 2, Two);
		Log(TEXT("from the apex"), WindKnots, 3, Three);
		const FString Kn = FString::Printf(TEXT("%.0f kn"), WindKnots);
		const float MinGain = WindKnots < 25.0f ? 1.0f : 0.5f;
		TestTrue(FString::Printf(TEXT("%s: one heli from the apex adds %.1f s or more (%.2f -> %.2f s)"), *Kn, MinGain, None.Jump.AirtimeSeconds, One.Jump.AirtimeSeconds),
			One.Jump.AirtimeSeconds >= None.Jump.AirtimeSeconds + MinGain);
		TestTrue(FString::Printf(TEXT("%s: two helis hang longer than one (%.2f, %.2f s)"), *Kn, One.Jump.AirtimeSeconds, Two.Jump.AirtimeSeconds), Two.Jump.AirtimeSeconds > One.Jump.AirtimeSeconds);
		TestEqual(Kn + TEXT(": the kite counts one heli"), One.HeliTurns, 1);
		TestEqual(Kn + TEXT(": and two"), Two.HeliTurns, 2);
		TestEqual(Kn + TEXT(": one is named"), One.Name, FString(TEXT("Heli loop")));
		TestEqual(Kn + TEXT(": two are a double"), Two.Name, FString(TEXT("Double heli loop")));
		for (const FHeliJump* H : { &One, &Two, &Three })
		{
			TestFalse(FString::Printf(TEXT("%s: landed, not crashed (%.1f g)"), *Kn, H->Jump.LandingG), H->Jump.bCrashed);
			TestTrue(FString::Printf(TEXT("%s: and ridden away from (%.1f kn)"), *Kn, H->Jump.RideAwayKnots), H->Jump.bRidingAway);
			TestTrue(Kn + TEXT(": a pulse per heli"), H->Haptics >= H->HeliTurns && H->HeliTurns > 0);
		}
	}
	return true;
}

// Each further heli in the same jump floats less, the rider never climbs above the jump's apex, and
// the extra is bounded.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelHeliLoopsDiminish, "KiteSurf.Feel.HeliLoopsDiminish", HeliTest::Flags)

bool FKiteSurfFeelHeliLoopsDiminish::RunTest(const FString& Parameters)
{
	using namespace HeliTest;
	const float WindKnots = 20.0f;
	const FHeliJump None = Fly(WindKnots, 0);
	const FHeliJump One = Fly(WindKnots, 1);
	const FHeliJump Two = Fly(WindKnots, 2);
	const FHeliJump Three = Fly(WindKnots, 3);
	const float Gain1 = One.Jump.AirtimeSeconds - None.Jump.AirtimeSeconds;
	const float Gain2 = Two.Jump.AirtimeSeconds - One.Jump.AirtimeSeconds;
	const float Gain3 = Three.Jump.AirtimeSeconds - Two.Jump.AirtimeSeconds;
	UE_LOG(LogKiteSurf, Display, TEXT("FEEL heli chain | 20 kn | airtime %.2f / %.2f / %.2f / %.2f s | each heli adds %.2f, %.2f, %.2f s"),
		None.Jump.AirtimeSeconds, One.Jump.AirtimeSeconds, Two.Jump.AirtimeSeconds, Three.Jump.AirtimeSeconds, Gain1, Gain2, Gain3);
	TestTrue(FString::Printf(TEXT("The second heli adds less than the first (%.2f < %.2f s)"), Gain2, Gain1), Gain2 < Gain1);
	TestTrue(FString::Printf(TEXT("and the third less than the second (%.2f < %.2f s)"), Gain3, Gain2), Gain3 < Gain2);
	TestTrue(FString::Printf(TEXT("Three helis add at most three times the first (%.2f s)"), Gain1 + Gain2 + Gain3), Gain1 + Gain2 + Gain3 <= 3.0f * Gain1);
	TestEqual(TEXT("Three are a triple"), Three.Name, FString(TEXT("Triple heli loop")));
	for (const FHeliJump* H : { &One, &Two, &Three })
	{
		TestTrue(FString::Printf(TEXT("%d helis: never above the apex (%.2f m after, %.2f m apex)"), H->HeliTurns, H->MaxAfterHeliCm / 100.0f, H->ApexBeforeHeliCm / 100.0f),
			H->MaxAfterHeliCm <= H->ApexBeforeHeliCm + 1.0f);
	}
	// Begun early in the descent, the heli lifts the rider a little, still under the apex.
	const FHeliJump Early = Fly(WindKnots, 1, 3.0f);
	Log(TEXT("begun sinking 3 m/s"), WindKnots, 1, Early);
	TestTrue(FString::Printf(TEXT("Begun sinking 3 m/s: still under the apex (%.2f m, apex %.2f m)"), Early.MaxAfterHeliCm / 100.0f, Early.ApexBeforeHeliCm / 100.0f), Early.MaxAfterHeliCm <= Early.ApexBeforeHeliCm + 1.0f);
	TestTrue(FString::Printf(TEXT("and it still adds hang time (%.2f -> %.2f s)"), None.Jump.AirtimeSeconds, Early.Jump.AirtimeSeconds), Early.Jump.AirtimeSeconds > None.Jump.AirtimeSeconds + 0.5f);
	return true;
}

// A heli finished 1.5 s or less before the water lands softly; one begun too low does not save the
// landing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfFeelHeliLoopSoftLanding, "KiteSurf.Feel.HeliLoopSoftLanding", HeliTest::Flags)

bool FKiteSurfFeelHeliLoopSoftLanding::RunTest(const FString& Parameters)
{
	using namespace HeliTest;
	for (const float WindKnots : { 20.0f, 30.0f })
	{
		const FString Kn = FString::Printf(TEXT("%.0f kn"), WindKnots);
		const FHeliJump None = Fly(WindKnots, 0);
		// A heli from the apex floats so long that it ends 1.8 s (20 kn) and 4 s (30 kn, 14 m up) before
		// the water; these are flown lower, begun on the way down from 5.5 and 7 m.
		const float StartBelowCm = WindKnots < 25.0f ? 550.0f : 700.0f;
		const FHeliJump One = Fly(WindKnots, 1, 0.0f, HeliTest::EHeliInput::Direct, 0.0f, StartBelowCm);
		Log(TEXT("no heli"), WindKnots, 0, None);
		Log(WindKnots < 25.0f ? TEXT("from 5.5 m") : TEXT("from 7 m"), WindKnots, 1, One);
		const float BeforeTouchdown = One.Jump.AirtimeSeconds - One.HeliEndAir;
		TestTrue(FString::Printf(TEXT("%s: the heli ends 1.5 s or less before touchdown (%.2f s)"), *Kn, BeforeTouchdown), One.HeliEndAir >= 0.0f && BeforeTouchdown <= 1.5f);
		TestTrue(FString::Printf(TEXT("%s: it touches down sinking 4 m/s or less (%.2f m/s; no heli %.2f)"), *Kn, One.SinkMS, None.SinkMS), One.SinkMS <= 4.0f);
		TestTrue(FString::Printf(TEXT("%s: at clearly lower g than without (%.2f against %.2f g)"), *Kn, One.Jump.LandingG, None.Jump.LandingG), One.Jump.LandingG <= None.Jump.LandingG - 1.0f);
		// Clean or stomped with the kite in the landing's sweet spot (45 deg or more: not a hot landing);
		// under it the grade is the kite's, sketchy, as for any jump.
		const float SweetSpotDeg = GetDefault<UBoardMovementComponent>()->HotLandingKiteElevationDeg;
		TestFalse(FString::Printf(TEXT("%s: not a crash"), *Kn), One.Jump.bCrashed || One.Grade == ELandingGrade::Crash);
		if (One.KiteElevationAtLandingDeg >= SweetSpotDeg + 1.0f)
		{
			TestTrue(FString::Printf(TEXT("%s: graded clean or stomped with the kite at %.0f deg (%d)"), *Kn, One.KiteElevationAtLandingDeg, static_cast<int32>(One.Grade)),
				One.Grade == ELandingGrade::Clean || One.Grade == ELandingGrade::Stomped);
		}
		TestTrue(FString::Printf(TEXT("%s: and ridden away from (%.1f kn)"), *Kn, One.Jump.RideAwayKnots), One.Jump.bRidingAway);
	}
	// Too late: the bar goes over with the rider well down the fall; the heli has no time to save it.
	const FHeliJump Late = Fly(20.0f, 1, 0.0f, HeliTest::EHeliInput::Direct, 0.0f);
	const FHeliJump None = Fly(20.0f, 0);
	const FHeliJump TooLate = Fly(20.0f, 1, 0.0f, HeliTest::EHeliInput::Direct, None.Jump.AirtimeSeconds - 0.6f);
	Log(TEXT("begun 0.6 s before the no-heli touchdown"), 20.0f, 1, TooLate);
	TestEqual(TEXT("A heli begun 0.6 s before the water never comes round: no heli, no carry"), TooLate.HeliTurns, 0);
	TestTrue(FString::Printf(TEXT("and gains next to no hang time (%.2f against %.2f s with none, %.2f from the apex)"), TooLate.Jump.AirtimeSeconds, None.Jump.AirtimeSeconds, Late.Jump.AirtimeSeconds), TooLate.Jump.AirtimeSeconds < None.Jump.AirtimeSeconds + 0.3f);
	return true;
}

// The phone: a full tilt and the kite stick at its rim both reach the air-loop threshold through the
// rider's steer action, and a heli flown that way floats like one flown with the bar set directly.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchHeliLoopFromPhone, "KiteSurf.Touch.HeliLoopFromTiltAndStick", HeliTest::Flags)

bool FKiteSurfTouchHeliLoopFromPhone::RunTest(const FString& Parameters)
{
	using namespace HeliTest;
	const AKiteRiderPawn* Defaults = GetDefault<AKiteRiderPawn>();
	const float Threshold = GetDefault<UKiteComponent>()->AirLoopFullBarThreshold;
	for (const EHeliInput Input : { EHeliInput::Tilt, EHeliInput::TouchStick })
	{
		const TCHAR* What = Input == EHeliInput::Tilt ? TEXT("tilt") : TEXT("kite stick");
		for (const float Direction : { 1.0f, -1.0f })
		{
			const float Bar = AKiteRiderPawn::ShapeStickSteer(PhoneSteer(Input, Direction, *Defaults), Defaults->StickSteerDeadZone, Defaults->StickSteerFullBarAt);
			TestTrue(FString::Printf(TEXT("A full %s %s reaches the air-loop bar (%.2f >= %.2f)"), What, Direction > 0.0f ? TEXT("right") : TEXT("left"), FMath::Abs(Bar), Threshold), FMath::Abs(Bar) >= Threshold && FMath::Sign(Bar) == Direction);
		}
		const FHeliJump None = Fly(20.0f, 0);
		const FHeliJump One = Fly(20.0f, 1, 0.0f, Input);
		Log(Input == EHeliInput::Tilt ? TEXT("phone tilt") : TEXT("phone kite stick"), 20.0f, 1, One);
		TestEqual(FString::Printf(TEXT("Through the %s: the kite flies one heli"), What), One.HeliTurns, 1);
		TestTrue(FString::Printf(TEXT("Through the %s: it adds a second or more (%.2f -> %.2f s)"), What, None.Jump.AirtimeSeconds, One.Jump.AirtimeSeconds), One.Jump.AirtimeSeconds >= None.Jump.AirtimeSeconds + 1.0f);
	}
	return true;
}

// Naming and scoring: two helis back to back are a double, three a triple, each scored above the last.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTrickNamesDoubleHeliLoop, "KiteSurf.Trick.NamesDoubleHeliLoop", HeliTest::Flags)

bool FKiteSurfTrickNamesDoubleHeliLoop::RunTest(const FString& Parameters)
{
	auto Heli = [](float StartS, int32 Direction = 1, int32 TravelSide = 1)
	{
		FJumpLoop Loop;
		Loop.Loop.Direction = Direction;
		Loop.Loop.StartTimeSeconds = 100.0f + StartS;
		Loop.Loop.DurationSeconds = 1.2f;
		Loop.Loop.TurnDeg = 360.0f * Direction;
		Loop.Loop.bCompleted = true;
		Loop.Loop.StartElevationDeg = 75.0f;
		Loop.Loop.MinElevationDeg = 60.0f;
		Loop.Loop.PeakTensionN = 900.0f;
		Loop.Loop.PeakTensionTimeSeconds = Loop.Loop.StartTimeSeconds + 0.6f;
		Loop.Loop.RiderTravelSide = TravelSide;
		Loop.StartSinceTakeoffSeconds = StartS;
		Loop.StartSinceApexSeconds = StartS - 2.0f;
		Loop.RiderHeightAtStartCm = 800.0f;
		return Loop;
	};
	auto Record = [](const TArray<FJumpLoop>& Loops)
	{
		FJumpRecord R;
		R.ApexHeightCm = 800.0f;
		R.AirtimeSeconds = 6.0f;
		R.LandingYawDeg = 5.0f;
		R.LandingG = 2.5f;
		R.KiteElevationAtLandingDeg = 70.0f;
		R.Loops = Loops;
		return R;
	};
	auto NameOf = [](const FJumpRecord& R) { return TrickNaming::Name(TrickRecognition::SignatureFromJump(R)); };
	auto ScoreOf = [](const FJumpRecord& R) { return TrickScoring::ScoreJump(R, TrickRecognition::SignatureFromJump(R)).Total; };

	const FJumpRecord One = Record({ Heli(2.1f) });
	const FJumpRecord Two = Record({ Heli(2.1f), Heli(3.3f) });
	const FJumpRecord Three = Record({ Heli(2.1f), Heli(3.3f), Heli(4.5f) });
	TestEqual(TEXT("One heli"), NameOf(One), FString(TEXT("Heli loop")));
	TestEqual(TEXT("Two back to back"), NameOf(Two), FString(TEXT("Double heli loop")));
	TestEqual(TEXT("Three back to back"), NameOf(Three), FString(TEXT("Triple heli loop")));
	TestEqual(TEXT("Contra helis chain too"), NameOf(Record({ Heli(2.1f, -1), Heli(3.3f, -1) })), FString(TEXT("Double heli loop")));
	const TArray<FTrickLoop> Kinds = TrickRecognition::ClassifyLoops(Two.Loops);
	TestEqual(TEXT("Two entries"), Kinds.Num(), 2);
	const float S1 = ScoreOf(One), S2 = ScoreOf(Two), S3 = ScoreOf(Three);
	TestTrue(FString::Printf(TEXT("A double scores above a single (%.2f > %.2f)"), S2, S1), S2 > S1);
	TestTrue(FString::Printf(TEXT("and a triple above a double (%.2f > %.2f)"), S3, S2), S3 > S2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
