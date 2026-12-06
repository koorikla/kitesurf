#pragma once
#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping


#include "FeelBench.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * The jump guide's pop sweep (docs/jumping.md, "Jump guide"): the feel benchmark's ride, loaded and
 * sent as a player does, with the jump button let go at a chosen moment of the send. The guide's POP
 * window is checked against what these jumps reach.
 */
namespace KiteJumpSweep
{
	// Named one by one: in a unity build other tests' namespaces (their own FrameSeconds) are in scope too.
	using KiteFeel::FFeelRide;
	using KiteFeel::FrameSeconds;

	/** How the rider rode into the jump. */
	struct FBuild
	{
		float SettleSeconds = 5.0f;
		/** The stick held to keep the board this far upwind of the beam reach for the settle; under 0 leaves the stick alone. */
		float EdgeAboveBeamDeg = -1.0f;
		/** The band the hands keep the kite in before the send (clock deg on the riding side). */
		float KiteLowClockDeg = 45.0f;
		float KiteHighClockDeg = 60.0f;
		/** How long the jump button is held before the kite is sent (s). */
		float LoadBeforeSendSeconds = 0.0f;
		/** How much of the bar the send uses. */
		float SendBar = 1.0f;
	};

	/** What the ride read at the moment the button was let go, and what the jump did. */
	struct FPop
	{
		bool bPopped = false;          // the release counted as a pop (a late pop just after a tear-off does too)
		bool bTornOff = false;         // the lines tore the loaded edge free before the button was let go
		bool bLeftTheWater = false;
		float SendSeconds = 0.0f;      // the send to the release, or to the tear-off
		float ClockDeg = 0.0f;         // the kite's clock at the release, positive on the riding side
		float ElevationDeg = 0.0f;
		float EdgeLoadBW = 0.0f;       // UBoardMovementComponent::GetHeldEdgeLoad in body weights
		float SpeedKnots = 0.0f;
		float SpeedAtSendKnots = 0.0f;
		float EdgeLoadAtSendBW = 0.0f;
		float ApexCm = 0.0f;
		float AirtimeSeconds = 0.0f;
		float LandingG = 0.0f;
		bool bCrashed = false;
	};

	inline float EdgeLoadBW(const FFeelRide& Ride)
	{
		// The board's forces are kg*cm/s^2: 100 to the newton.
		return Ride.BodyWeights(Ride.Board->GetHeldEdgeLoad() / 100.0f);
	}

	/**
	 * Ride, hold the jump button, send the kite back over the top and let the button go when ShouldPop
	 * says so (it is asked every frame of the send, on the water). Then the bar comes in and is left
	 * centred, as in KiteFeel::MeasureJump. OnSend, when set, sees the ride as the kite is sent.
	 */
	inline FPop FlyJump(FFeelRide& Ride, const FBuild& Build, TFunctionRef<bool(const FFeelRide&, float Side, float SendSeconds)> ShouldPop, TFunction<void(const FFeelRide&)> OnSend = nullptr)
	{
		FPop Out;
		const float Side = Ride.RidingSide();
		const float BeamYaw = Ride.Pawn->GetActorRotation().Yaw;
		const auto Hands = [&]()
		{
			Ride.HoldKiteBetween(Side, Build.KiteLowClockDeg, Build.KiteHighClockDeg, 0.5f);
			if (Build.EdgeAboveBeamDeg >= 0.0f)
			{
				const float AboveBeam = Side * FRotator::NormalizeAxis(Ride.Pawn->GetActorRotation().Yaw - BeamYaw);
				Ride.Pawn->EdgeBoard(Side * FMath::Clamp((Build.EdgeAboveBeamDeg - AboveBeam) / 5.0f, -1.0f, 1.0f));
			}
		};
		for (float T = 0.0f; T < Build.SettleSeconds; T += FrameSeconds)
		{
			Hands();
			Ride.Frame();
		}
		const int32 LandingsBefore = Ride.Landings;
		const int32 CrashesBefore = Ride.RiderCrashes;
		Ride.Pawn->SetLoadHeld(true);
		for (float T = 0.0f; T < Build.LoadBeforeSendSeconds && !Ride.IsAirborne(); T += FrameSeconds)
		{
			Hands();
			Ride.Frame();
		}
		Ride.Pawn->EdgeBoard(0.0f);
		if (OnSend) { OnSend(Ride); }
		Out.SpeedAtSendKnots = Ride.SpeedKnots();
		Out.EdgeLoadAtSendBW = EdgeLoadBW(Ride);
		Ride.Pawn->SteerKite(-Side * Build.SendBar);
		float T = 0.0f;
		for (; T < 6.0f; T += FrameSeconds)
		{
			if (!Ride.IsAirborne())
			{
				Out.ClockDeg = Ride.Kite->GetClockDeg() * Side;
				Out.ElevationDeg = Ride.Kite->GetElevationDeg();
				Out.EdgeLoadBW = EdgeLoadBW(Ride);
				Out.SpeedKnots = Ride.SpeedKnots();
			}
			if (Ride.IsAirborne())
			{
				Out.bTornOff = true;
				break;
			}
			if (ShouldPop(Ride, Side, T))
			{
				break;
			}
			Ride.Frame();
		}
		Out.SendSeconds = T;
		Out.bPopped = Ride.Pop();
		Ride.Pawn->SheetKite(1.0f);
		Ride.Pawn->SteerKite(0.0f);
		for (T = 0.0f; T < 30.0f; T += FrameSeconds)
		{
			Ride.Frame();
			if (Ride.IsAirborne())
			{
				Out.bLeftTheWater = true;
				Out.AirtimeSeconds += FrameSeconds;
				Out.ApexCm = FMath::Max(Out.ApexCm, Ride.Board->GetCurrentJumpHeight());
			}
			else if (Out.bLeftTheWater || T > 1.0f)
			{
				break;
			}
		}
		Ride.Pawn->SheetKite(Ride.StartSheet);
		Out.LandingG = Ride.Landings > LandingsBefore ? Ride.Board->GetLastLandingG() : 0.0f;
		Ride.Simulate(1.0f);
		Out.bCrashed = Ride.RiderCrashes > CrashesBefore;
		return Out;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
