#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "FeelBench.h"
#include "KiteSurfUnits.h"

#if WITH_DEV_AUTOMATION_TESTS

// The take-off rules of the feel epic's "no lofts, reliable pop" (docs/physics/feel.md,
// docs/jumping.md): when the lines lift a rider off the water, what the edge remembers, what a pop
// is worth, and the late pop. The board is stepped alone with a force put on it in place of the
// kite's, so each rule is tested by itself; KiteSurf.Feel.* measures them on the whole ride.
namespace KitePopTest
{
	using namespace KiteFeel;

	/** Steps the board alone for Seconds with Force (in body weights: X along the water, Z up) on it. Returns whether it left the water. */
	inline bool StepWithPull(FFeelRide& Ride, float AlongBW, float UpBW, float Seconds)
	{
		const float WeightForce = Ride.Board->MassKg * KiteUnits::GravityCmS2;
		bool bAirborne = Ride.IsAirborne();
		for (float T = 0.0f; T < Seconds - 0.5f * FrameSeconds; T += FrameSeconds)
		{
			Ride.Board->AddExternalForce(FVector(AlongBW * WeightForce, 0.0f, UpBW * WeightForce));
			Ride.Board->TickComponent(FrameSeconds, LEVELTICK_All, nullptr);
			bAirborne |= Ride.IsAirborne();
		}
		return bAirborne;
	}

	/** A settled ride on the default rig, crouched for 0.6 s (a full load) if bLoaded. */
	inline void Settle(FFeelRide& Ride, bool bLoaded)
	{
		Ride.Simulate(1.0f);
		Ride.Board->SetLoadHeld(bLoaded);
		StepWithPull(Ride, 0.0f, 0.0f, 0.6f);
	}
}

// Standing on the board, the rider is not picked off by the first pull over their weight, and the
// edge holds against a pull along the water; crouched on the jump button, the lines tear them free
// at 1 + LoadHoldBonus body weights wherever the kite is.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpLiftoffNeedsAHighHardPull, "KiteSurf.Jump.LiftoffNeedsAHighHardPull", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpLiftoffNeedsAHighHardPull::RunTest(const FString& Parameters)
{
	using namespace KitePopTest;
	struct FCase { bool bLoaded; float AlongBW; float UpBW; bool bLifts; const TCHAR* What; };
	const FCase Cases[] = {
		{ false, 0.0f, 1.3f, false, TEXT("1.3 body weights straight up does not lift a standing rider") },
		{ false, 0.0f, 1.7f, true, TEXT("1.7 body weights straight up does") },
		{ false, 2.0f, 2.5f, false, TEXT("2.5 up with 2 along the water (a kite 51 deg up, pulling hard) does not: the edge holds") },
		{ false, 0.5f, 2.5f, true, TEXT("2.5 up with 0.5 along the water (a kite overhead) does") },
		{ false, 4.7f, 5.4f, false, TEXT("5.4 up with 4.7 along the water (the 6 m kite sent in 30 kn) does not") },
		{ false, 10.0f, 7.8f, true, TEXT("but the edge's hold is capped: 7.8 up with 10 along lifts") },
		{ true, 3.0f, 2.3f, false, TEXT("crouched, 2.3 up does not lift") },
		{ true, 3.0f, 2.7f, true, TEXT("crouched, 2.7 up does, whatever the pull along the water: the jump button asks to fly") },
	};
	for (const FCase& Case : Cases)
	{
		FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		Settle(Ride, Case.bLoaded);
		TestFalse(TEXT("On the water before the pull"), Ride.IsAirborne());
		const float DefaultTearOffSeconds = GetDefault<UBoardMovementComponent>()->LoadTearOffSeconds;
		TestTrue(TEXT("The crouch in these cases is shorter than LoadTearOffSeconds"), DefaultTearOffSeconds > 1.5f);
		const bool bLifted = StepWithPull(Ride, Case.AlongBW, Case.UpBW, 0.5f);
		TestEqual(Case.What, bLifted, Case.bLifts);
		if (!Case.bLifts)
		{
			const float HeightCm = static_cast<float>(Ride.Pawn->GetActorLocation().Z - Ride.Board->GetWaterSurfaceHeightCm());
			TestTrue(FString::Printf(TEXT("%s, and the board stays within 22 cm of the water (%.1f cm)"), Case.What, HeightCm), HeightCm <= 22.0f);
		}
	}

	// A crouch held for longer than a jump's setup (a phone's power stick pulled down while riding) is
	// not asking to be torn off: the edge holds as it does for a standing rider, and letting go still pops.
	{
		FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		Settle(Ride, true);
		StepWithPull(Ride, 0.0f, 0.0f, Ride.Board->LoadTearOffSeconds + 1.5f);
		TestFalse(TEXT("Crouched for 4 s, 2.7 up with 3 along the water does not tear the rider off"), StepWithPull(Ride, 3.0f, 2.7f, 0.5f));
		TestEqual(TEXT("and letting go pops"), Ride.Board->Jump(), EJumpRejectReason::None);
		TestTrue(TEXT("a popped take-off"), Ride.IsAirborne() && Ride.Board->WasLastTakeoffPopped());
	}
	return true;
}

// The edge remembers what the lines loaded it with for a moment (EdgeLoadMemorySeconds), so a pop a
// little after the peak of the pull still gets it; a second later it is the legs alone (with what
// the kite pulls with at that moment).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpEdgeLoadIsRemembered, "KiteSurf.Jump.EdgeLoadIsRemembered", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpEdgeLoadIsRemembered::RunTest(const FString& Parameters)
{
	using namespace KitePopTest;
	auto PopAfter = [this](float PullUpBW, float WaitSeconds) -> float
	{
		FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
		if (!Ride.IsValid())
		{
			return 0.0f;
		}
		Settle(Ride, true);
		const bool bTornOff = StepWithPull(Ride, 0.0f, PullUpBW, 0.5f);
		StepWithPull(Ride, 0.0f, 0.0f, WaitSeconds);
		TestFalse(TEXT("The loaded rider held the pull"), bTornOff);
		// The same board speed for every pop: the legs' push grows with it (PopSpeedBonus).
		Ride.Board->Velocity = Ride.Board->Velocity.GetSafeNormal2D() * KnotsToCmS(15.0f);
		TestEqual(TEXT("The pop is accepted"), Ride.Board->Jump(), EJumpRejectReason::None);
		return 0.01f * Ride.Board->Velocity.Z;
	};
	const float LegsOnly = PopAfter(0.0f, 1.0f);
	const float JustAfter = PopAfter(2.0f, 0.05f);
	const float SlightlyLate = PopAfter(2.0f, 0.2f);
	const float TooLate = PopAfter(2.0f, 1.0f);
	UE_LOG(LogKiteSurf, Log, TEXT("EdgeLoadIsRemembered: take-off speed from the legs alone %.2f m/s; after 2 body weights of upward pull, popped 0.05 s later %.2f m/s, 0.2 s later %.2f m/s, 1 s later %.2f m/s"),
		LegsOnly, JustAfter, SlightlyLate, TooLate);
	TestTrue(FString::Printf(TEXT("Popped as the pull eases, the edge release adds at least 2 m/s to the legs (%.2f against %.2f m/s)"), JustAfter, LegsOnly), JustAfter > LegsOnly + 2.0f);
	TestTrue(FString::Printf(TEXT("0.2 s late it still adds at least 1 m/s (%.2f m/s)"), SlightlyLate), SlightlyLate > LegsOnly + 1.0f && SlightlyLate < JustAfter);
	TestTrue(FString::Printf(TEXT("1 s late it is the legs alone again (%.2f against %.2f m/s)"), TooLate, LegsOnly), FMath::Abs(TooLate - LegsOnly) < 0.3f);
	return true;
}

// A fast board and a hard-pulling kite pop higher than a slow board under a slack one.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpFastLoadedEdgePopsHigher, "KiteSurf.Jump.FastLoadedEdgePopsHigher", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpFastLoadedEdgePopsHigher::RunTest(const FString& Parameters)
{
	using namespace KitePopTest;
	auto Pop = [this](float SpeedKnots, float PullAlongBW) -> float
	{
		FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
		if (!Ride.IsValid())
		{
			return 0.0f;
		}
		Settle(Ride, false);
		StepWithPull(Ride, PullAlongBW, 0.0f, 0.1f);
		Ride.Board->Velocity = Ride.Board->Velocity.GetSafeNormal2D() * KnotsToCmS(SpeedKnots);
		TestEqual(TEXT("The pop is accepted"), Ride.Board->Jump(), EJumpRejectReason::None);
		return 0.01f * Ride.Board->Velocity.Z;
	};
	const float Slow = Pop(8.0f, 0.0f);
	const float Fast = Pop(20.0f, 0.0f);
	const float Faster = Pop(30.0f, 0.0f);
	const float FastAndPulled = Pop(20.0f, 10.0f);
	UE_LOG(LogKiteSurf, Log, TEXT("FastLoadedEdgePopsHigher: take-off speed at 8 kn %.2f m/s, at 20 kn %.2f m/s, at 30 kn %.2f m/s; at 20 kn after 10 body weights of pull along the water %.2f m/s"), Slow, Fast, Faster, FastAndPulled);
	const float Bonus = GetDefault<UBoardMovementComponent>()->PopSpeedBonus;
	TestTrue(TEXT("The speed bonus is on by default"), Bonus > 0.05f);
	TestTrue(FString::Printf(TEXT("At 20 kn the legs give more than at 8 kn (%.2f against %.2f m/s)"), Fast, Slow), Fast > Slow + 0.25f);
	TestNearlyEqual(TEXT("and no more above PopFullSpeedKnots (m/s)"), Faster, Fast, 0.05f);
	TestTrue(FString::Printf(TEXT("A hard pull along the water adds to it (%.2f against %.2f m/s)"), FastAndPulled, Fast), FastAndPulled > Fast + 0.3f);
	return true;
}

// Letting go of the jump button a moment after the kite has lifted the rider off still pops
// (LatePopSeconds); later it does not.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpLatePopStillCounts, "KiteSurf.Jump.LatePopStillCounts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpLatePopStillCounts::RunTest(const FString& Parameters)
{
	using namespace KitePopTest;
	for (const bool bInTime : { true, false })
	{
		FFeelRide Ride(DefaultWindKnots, DefaultKiteAreaM2);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		Settle(Ride, false);
		Ride.Pawn->SetLoadHeld(true);
		// Straight up, before the crouch has built: the kite takes the rider off, then just carries them.
		TestTrue(TEXT("Three body weights straight up lift the rider"), StepWithPull(Ride, 0.0f, 3.0f, FrameSeconds));
		TestFalse(TEXT("A lift-off is not a pop"), Ride.Board->WasLastTakeoffPopped());
		StepWithPull(Ride, 0.0f, 1.0f, bInTime ? 0.1f : 0.6f);
		TestTrue(TEXT("Still in the air"), Ride.IsAirborne());
		const int32 Takeoffs = Ride.Board->GetTakeoffCount();
		const float Before = 0.01f * Ride.Board->Velocity.Z;
		TestEqual(bInTime ? TEXT("0.1 s after the lift-off a pop is on offer") : TEXT("0.6 s after it is not"), Ride.Board->CanLatePop(), bInTime);
		const bool bPopped = Ride.Pawn->ReleaseLoadAndPop();
		const float After = 0.01f * Ride.Board->Velocity.Z;
		UE_LOG(LogKiteSurf, Log, TEXT("LatePopStillCounts: button let go %.1f s after the lift-off: popped %d, climbing %.2f m/s before and %.2f m/s after"), bInTime ? 0.1f : 0.6f, bPopped, Before, After);
		TestEqual(TEXT("Letting go of the button pops only in time"), bPopped, bInTime);
		TestEqual(TEXT("It is the same take-off"), Ride.Board->GetTakeoffCount(), Takeoffs);
		if (bInTime)
		{
			TestTrue(FString::Printf(TEXT("The late pop adds the legs' push (%.2f to %.2f m/s)"), Before, After), After > Before + 2.0f);
			TestTrue(TEXT("and the jump counts as popped"), Ride.Board->WasLastTakeoffPopped());
			TestFalse(TEXT("Only once"), Ride.Board->CanLatePop());
			TestEqual(TEXT("A second pop in the air is refused"), Ride.Board->Jump(), EJumpRejectReason::NotPlaning);
		}
		else
		{
			TestNearlyEqual(TEXT("Too late, nothing is added (m/s)"), After, Before, 0.01f);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
