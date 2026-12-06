#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"

#if WITH_DEV_AUTOMATION_TESTS

// A kite loop thrown on the way up (docs/physics/feel.md, workstream E part 2). A player loops when
// they like, and a megaloop is thrown in the climb: the 9 m^2 in 20 and in 30 kn, popped early in
// the send and at the peak of the pull, the bar hard over 0.3 and 0.6 s after the take-off whatever
// the climb (4.8 to 9.1 m/s up at that moment), the way the kite was sent and against it, held until
// the nose is round and then let go. Every one has to bring the nose once round, yank, keep the kite
// out of the water, land without a crash and be ridden away from.
//
// Before the catch (UKiteComponent::AirLoopMaxFeltDriftShare, AirLoopCatchWindM): in 20 kn the loop
// came round and 7 of the 8 landings were crashes at 10.7 to 17.1 g (the yank turns the board's speed
// into drift downwind faster than the wind, and the kite has no air left to hold the rider up); in
// 30 kn none of the 8 came round (lines slack for 1.8 to 2.6 s), all crashed and half put the kite in
// the water. With it: 20 kn 1.64 to 2.75 body weights, landed at 2.9 to 9.4 g; 30 kn 2.86 to 7.2,
// landed at 5.1 to 6.4 g; all ridden away from at 8.5 kn or more.
//
// -KiteLoopSweep logs the same loops and the ones from the apex on the other rigs as "FEEL sweep"
// lines, with -KiteCatchM= and -KiteFeltShare= setting the tunables: for tuning, nothing asserted.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfPhysicsAirLoopFromClimbCompletes, "KiteSurf.Physics.AirLoopFromClimbCompletes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfPhysicsAirLoopFromClimbCompletes::RunTest(const FString& Parameters)
{
	using namespace KiteFeel;
	const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("KiteLoopTrace"));
	// -KiteLoopSweep: the tunables from the command line, and the loops from the apex as well, for tuning.
	if (FParse::Param(FCommandLine::Get(), TEXT("KiteLoopSweep")))
	{
		struct FRig { float WindKnots; float AreaM2; };
		for (const FRig& Rig : { FRig{ 20.0f, 9.0f }, FRig{ 30.0f, 9.0f }, FRig{ 25.0f, 7.0f }, FRig{ 35.0f, 5.0f }, FRig{ 18.0f, 10.0f } })
		{
			for (const float BelowClimb : { 200.0f, UE_BIG_NUMBER })
			{
				for (const float Way : { 1.0f, -1.0f })
				{
					FFeelRide Ride(Rig.WindKnots, Rig.AreaM2);
					FParse::Value(FCommandLine::Get(), TEXT("KiteCatchM="), Ride.Kite->AirLoopCatchWindM);
					FParse::Value(FCommandLine::Get(), TEXT("KiteFeltShare="), Ride.Kite->AirLoopMaxFeltDriftShare);
					FParse::Value(FCommandLine::Get(), TEXT("KiteWindShare="), Ride.Kite->AirLoopDriftWindShare);
					const FJump J = MeasureJump(Ride, EPopTiming::Peak, true, 0.6f, 5.0f, BelowClimb, Way);
					UE_LOG(LogKiteSurf, Display, TEXT("FEEL sweep | %.0f kn %.0f m2 %s %s | loops %d in %.2f s | pull %.2f BW | apex %.1f m | airtime %.1f s | distance %.0f m | landing %.1f g | crashed %d | kite crashed %d | rides away %d at %.1f kn"),
						Rig.WindKnots, Rig.AreaM2, BelowClimb > 1000.0f ? TEXT("climb") : TEXT("apex"), Way > 0.0f ? TEXT("with") : TEXT("against"), J.Loops, J.LoopSeconds, J.LoopPeakPullBW, J.ApexCm / 100.0f, J.AirtimeSeconds, J.DistanceCm / 100.0f, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots);
				}
			}
		}
	}
	for (const float WindKnots : { 20.0f, 30.0f })
	{
		for (const EPopTiming Timing : { EPopTiming::Early, EPopTiming::Peak })
		{
			for (const float AfterSeconds : { 0.3f, 0.6f })
			{
				for (const float Way : { 1.0f, -1.0f })
				{
					FFeelRide Ride(WindKnots, DefaultKiteAreaM2);
					TestTrue(TEXT("Ride created"), Ride.IsValid());
					if (!Ride.IsValid())
					{
						return false;
					}
					FParse::Value(FCommandLine::Get(), TEXT("KiteCatchM="), Ride.Kite->AirLoopCatchWindM);
					FParse::Value(FCommandLine::Get(), TEXT("KiteFeltShare="), Ride.Kite->AirLoopMaxFeltDriftShare);
					const FString Name = FString::Printf(TEXT("%.0f kn, popped %s, loop %.1f s into the air %s the send"), WindKnots, Timing == EPopTiming::Early ? TEXT("early") : TEXT("at the peak"), AfterSeconds, Way > 0.0f ? TEXT("with") : TEXT("against"));
					float ClimbAtLoopMS = 0.0f;
					bool bSeen = false;
					float SlackSeconds = 0.0f;
					const FJump J = MeasureJump(Ride, Timing, true, AfterSeconds, 5.0f, UE_BIG_NUMBER, Way, [&](float Air)
					{
						if (!bSeen && Air >= AfterSeconds)
						{
							bSeen = true;
							ClimbAtLoopMS = 0.01f * Ride.Board->Velocity.Z;
						}
						SlackSeconds += Ride.Kite->AreLinesTaut() ? 0.0f : FrameSeconds;
						if (bTrace)
						{
							const FVector Off = Ride.Kite->GetKiteWorldPosition() - Ride.Pawn->GetActorLocation();
							const FVector Rel = 0.01f * (Ride.Kite->GetKiteVelocity() - Ride.Board->Velocity);
							UE_LOG(LogKiteSurf, Display, TEXT("LOOPTRACE %s | t %.2f | h %.1f m vz %.1f | rider v %.1f %.1f | clock %.0f elev %.0f | off %.1f %.1f %.1f len %.1f | krel %.1f %.1f %.1f | nose %.2f %.2f %.2f | turn %.0f | pull %.2f BW taut %d | airspeed %.1f aoa %.1f | looping %d steer %.2f"),
								*Name, Air, Ride.Board->GetCurrentJumpHeight() / 100.0f, 0.01f * Ride.Board->Velocity.Z, 0.01f * Ride.Board->Velocity.X, 0.01f * Ride.Board->Velocity.Y, Ride.Kite->GetClockDeg(), Ride.Kite->GetElevationDeg(),
								0.01f * Off.X, 0.01f * Off.Y, 0.01f * Off.Z, 0.01f * Ride.Kite->LineLengthCm, Rel.X, Rel.Y, Rel.Z, Ride.Nose().X, Ride.Nose().Y, Ride.Nose().Z, Ride.Kite->GetTurnDeg(),
								Ride.BodyWeights(Ride.Kite->GetLineTensionN()), Ride.Kite->AreLinesTaut(), 0.01f * Ride.Kite->GetAirspeedCmS(), Ride.Kite->GetAngleOfAttackDeg(), Ride.Kite->IsLooping(), Ride.Kite->GetAppliedSteer());
						}
					});
					UE_LOG(LogKiteSurf, Display, TEXT("FEEL climb loop | %s | climbing %.1f m/s at the bar | loops %d in %.2f s | loop pull %.2f BW | slack %.2f s | apex %.1f m | airtime %.1f s | landing %.1f g | crashed %d | kite crashed %d | rides away %d at %.1f kn"),
						*Name, ClimbAtLoopMS, J.Loops, J.LoopSeconds, J.LoopPeakPullBW, SlackSeconds, J.ApexCm / 100.0f, J.AirtimeSeconds, J.LandingG, J.bCrashed, J.bKiteCrashed, J.bRidingAway, J.RideAwayKnots);
					const float MinPullBW = WindKnots < 25.0f ? 1.3f : 2.3f; // 20% under the weakest measured (1.64, 2.86)
					TestTrue(Name + TEXT(": the loop comes round"), J.Loops >= 1);
					TestTrue(FString::Printf(TEXT("%s: it pulls %.1f body weights or more (%.2f)"), *Name, MinPullBW, J.LoopPeakPullBW), J.LoopPeakPullBW >= MinPullBW);
					TestFalse(Name + TEXT(": the kite stays out of the water"), J.bKiteCrashed);
					TestFalse(FString::Printf(TEXT("%s: the landing is not a crash (%.1f g)"), *Name, J.LandingG), J.bCrashed);
					TestTrue(FString::Printf(TEXT("%s: and is ridden away from, hands off: planing 3 s after (%.1f kn)"), *Name, J.RideAwayKnots), J.bRidingAway);
					TestFalse(Name + TEXT(": nothing went NaN"), Ride.bNaN);
				}
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
