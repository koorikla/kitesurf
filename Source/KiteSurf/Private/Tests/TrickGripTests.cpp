#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfGameMode.h"
#include "KiteSurfUnits.h"
#include "WindComponent.h"
#include "Tricks/BarState.h"
#include "Tricks/JumpRecord.h"
#include "Tricks/TrickTrackerComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// The unhooked rider's grip on a ride (docs/tricks.md 6.4, docs/physics/feel.md workstream E part 3):
// what an unhooked pop does to the hands on the default rig and overpowered.

namespace TrickGripTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A player's ride in steady wind along +X on the 9 m^2, as the game mode starts it. */
	struct FGripRide
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UKiteComponent* Kite = nullptr;
		UBoardMovementComponent* Board = nullptr;
		UTrickTrackerComponent* Tracker = nullptr;
		const float FrameSeconds = 1.0f / 60.0f;

		explicit FGripRide(float WindKnots, float KiteM2 = 9.0f, bool bGusts = false, int32 Seed = 1)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			if (!Pawn)
			{
				return;
			}
			Kite = Pawn->GetKite();
			Board = Pawn->GetBoardMovement();
			Tracker = Pawn->GetTrickTracker();
			if (UWindComponent* Wind = Pawn->GetWind())
			{
				Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(WindKnots), 0.0f, 0.0f);
				Wind->Seed = Seed;
				if (!bGusts)
				{
					Wind->GustStrength = 0.0f;
					Wind->DirectionDriftDeg = 0.0f;
				}
			}
			AKiteSurfGameMode::InitializePlayerRide(Pawn, KiteUnits::KnotsToCmS(WindKnots * 0.7f), 1.0f);
			Kite->SetKiteSize(KiteM2);
			Pawn->bInterpolateRendering = false;
		}

		~FGripRide()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}

		bool IsValid() const { return Pawn && Kite && Board && Tracker; }
		void Frame() { Pawn->Tick(FrameSeconds); }
		bool HasReached(float SimSeconds) const { return Pawn->GetSimTimeSeconds() + 0.5f * Pawn->SimStepSeconds >= SimSeconds; }
		void SimulateUntil(float SimSeconds) { while (!HasReached(SimSeconds)) { Frame(); } }
		float TensionBW() const { return Kite->GetLineTensionN() / (FMath::Max(Board->MassKg, 1.0f) * KiteUnits::GravityMS2); }
	};

	struct FGripOutcome
	{
		bool bTookOff = false;
		bool bLanded = false;
		bool bBarLost = false;
		bool bCrashed = false;
		bool bRecorded = false;
		FJumpRecord Record;
		float ApexM = 0.0f;
		float AirSeconds = 0.0f;
		float PeakBW = 0.0f;
		/** Seconds in the air with the tension over the grip limit, in all and the longest run. */
		float OverSeconds = 0.0f;
		float LongestOverSeconds = 0.0f;
		/** When the bar went, after the pop (s); negative if it did not. */
		float LostAtSeconds = -1.0f;
		float PeakSlip = 0.0f;
		float RideAwayKnots = 0.0f;
		bool bPlaningAfter = false;
	};

	/**
	 * Unhooks at 0.5 s, rides to 6 s, loads for 0.5 s (with SendSteer > 0, the kite's stick that far towards 12 from
	 * the load until 0.3 s after the pop) and pops with the arms at BarAtPop, flies to the touchdown and rides 3 s on.
	 */
	inline FGripOutcome FlyUnhookedPop(FGripRide& Ride, float BarAtPop, float SendSteer = 0.0f)
	{
		FGripOutcome Out;
		AKiteRiderPawn* Pawn = Ride.Pawn;
		Ride.SimulateUntil(0.5f);
		Pawn->PressHook();
		Ride.Frame();
		Ride.SimulateUntil(6.0f);
		Pawn->SheetKite(BarAtPop);
		Ride.Board->SetWeightShift(-1.0f);
		Pawn->SetLoadHeld(true);
		Pawn->SteerKite(-SendSteer * (Ride.Kite->GetClockDeg() >= 0.0f ? 1.0f : -1.0f));
		const float Limit = Pawn->BarTunables.GripLimitBW;
		float Run = 0.0f;
		auto Sample = [&]()
		{
			const float BW = Ride.TensionBW();
			Out.PeakBW = FMath::Max(Out.PeakBW, BW);
			Out.PeakSlip = FMath::Max(Out.PeakSlip, Pawn->GetBarState().OverGripSeconds);
			if (BW > Limit && !Pawn->IsBarLost())
			{
				Out.OverSeconds += Ride.FrameSeconds;
				Run += Ride.FrameSeconds;
				Out.LongestOverSeconds = FMath::Max(Out.LongestOverSeconds, Run);
			}
			else
			{
				Run = 0.0f;
			}
		};
		while (!Ride.HasReached(6.5f))
		{
			Ride.Frame();
			Sample();
		}
		const int32 JumpsBefore = Ride.Board->GetJumpCount();
		const int32 RecordsBefore = Ride.Tracker->GetJumpRecordCount();
		const float PopAt = Pawn->GetSimTimeSeconds();
		if (Pawn->IsBarLost())
		{
			Out.bBarLost = true;
			Out.LostAtSeconds = 0.0f;
		}
		Pawn->ReleaseLoadAndPop();
		Ride.Board->SetWeightShift(0.0f);
		while (Ride.Board->GetJumpCount() == JumpsBefore && !Ride.HasReached(PopAt + 12.0f) && !Ride.Board->IsCrashing())
		{
			if (Ride.HasReached(PopAt + 0.3f))
			{
				Pawn->SteerKite(0.0f);
			}
			Ride.Frame();
			Sample();
			const bool bAir = Ride.Board->GetBoardState() == EBoardState::Airborne;
			Out.bTookOff |= bAir;
			Out.ApexM = FMath::Max(Out.ApexM, KiteUnits::CmToM(Pawn->GetActorLocation().Z - Ride.Board->GetWaterSurfaceHeightCm()));
			Out.AirSeconds += bAir ? Ride.FrameSeconds : 0.0f;
			if (Pawn->IsBarLost() && !Out.bBarLost)
			{
				Out.bBarLost = true;
				Out.LostAtSeconds = Pawn->GetSimTimeSeconds() - PopAt;
			}
		}
		Pawn->SteerKite(0.0f);
		Out.bLanded = Ride.Board->GetJumpCount() != JumpsBefore;
		Out.bRecorded = Ride.Tracker->GetJumpRecordCount() > RecordsBefore && Ride.Tracker->GetLastJumpRecord(Out.Record);
		Out.bCrashed = Ride.Board->IsCrashing() || Out.bBarLost || (Out.bRecorded && Out.Record.Grade == ELandingGrade::Crash);
		const float LandedAt = Pawn->GetSimTimeSeconds();
		Ride.SimulateUntil(LandedAt + 3.0f);
		Out.RideAwayKnots = KiteUnits::CmSToKnots(Ride.Board->Velocity.Size2D());
		Out.bPlaningAfter = Ride.Board->GetBoardState() == EBoardState::Planing;
		return Out;
	}

	inline FString Describe(const FGripOutcome& O)
	{
		return FString::Printf(TEXT("took off %d, apex %.1f m, %.1f s in the air, peak %.2f BW, over the grip %.2f s (longest %.2f s, slip to %.2f s), bar lost %d at %.2f s, landed %d '%s' %s (%s), crashed %d, %.1f kn after 3 s planing %d"),
			O.bTookOff ? 1 : 0, O.ApexM, O.AirSeconds, O.PeakBW, O.OverSeconds, O.LongestOverSeconds, O.PeakSlip, O.bBarLost ? 1 : 0, O.LostAtSeconds, O.bLanded ? 1 : 0,
			*O.Record.TrickName, *UEnum::GetDisplayValueAsText(O.Record.Grade).ToString(), *UEnum::GetDisplayValueAsText(O.Record.LandingCause).ToString(), O.bCrashed ? 1 : 0, O.RideAwayKnots, O.bPlaningAfter ? 1 : 0);
	}
}

using namespace TrickGripTest;

namespace TrickGripTest
{
	struct FEdgeRide
	{
		float PeakBW = 0.0f;
		float PeakSlip = 0.0f;
		/** When the tension first passed the grip limit, and when the bar went (sim s; negative: never). */
		float SlipAt = -1.0f;
		float LostAt = -1.0f;
		bool bCrashed = false;
		float EndKnots = 0.0f;
	};

	/**
	 * Unhooks at 0.5 s and rides Seconds with the board's stick held Edge towards the wind. With ReactSeconds >= 0
	 * the rider lets the edge go that long after the hands first slip, and holds it again once they have their grip back.
	 */
	inline FEdgeRide RideUnhooked(FGripRide& Ride, float Edge, float Seconds, float ReactSeconds = -1.0f)
	{
		FEdgeRide Out;
		Ride.SimulateUntil(0.5f);
		Ride.Pawn->PressHook();
		const float Limit = Ride.Pawn->BarTunables.GripLimitBW;
		float EaseAt = -1.0f;
		while (!Ride.HasReached(0.5f + Seconds) && Out.LostAt < 0.0f)
		{
			const float Now = Ride.Pawn->GetSimTimeSeconds();
			const float Slip = Ride.Pawn->GetBarState().OverGripSeconds;
			if (ReactSeconds >= 0.0f && Slip > 0.0f && EaseAt < 0.0f)
			{
				EaseAt = Now + ReactSeconds;
			}
			else if (Slip <= 0.0f && EaseAt >= 0.0f && Now > EaseAt)
			{
				EaseAt = -1.0f;
			}
			const bool bEased = EaseAt >= 0.0f && Now >= EaseAt;
			Ride.Pawn->EdgeBoard(bEased ? 0.0f : (Ride.Board->Velocity.Y >= 0.0f ? Edge : -Edge));
			if (Edge != 0.0f)
			{
				// Riding against the kite is the kite held low with a slight steer: a centred bar flies it
				// back to 12 (owner decision 2026-12-06), where there is nothing to hold an edge against.
				Ride.Pawn->SteerKite((Ride.Board->Velocity.Y >= 0.0f ? 1.0f : -1.0f) * 0.15f);
			}
			Ride.Frame();
			const float BW = Ride.TensionBW();
			Out.PeakBW = FMath::Max(Out.PeakBW, BW);
			Out.PeakSlip = FMath::Max(Out.PeakSlip, Ride.Pawn->GetBarState().OverGripSeconds);
			if (BW > Limit && Out.SlipAt < 0.0f)
			{
				Out.SlipAt = Ride.Pawn->GetSimTimeSeconds();
			}
			if (Ride.Pawn->IsBarLost())
			{
				Out.LostAt = Ride.Pawn->GetSimTimeSeconds();
			}
		}
		Out.bCrashed = Ride.Board->IsCrashing() || Ride.Pawn->IsBarLost();
		Out.EndKnots = KiteUnits::CmSToKnots(Ride.Board->Velocity.Size2D());
		return Out;
	}
}

namespace TrickGripTest
{
	/** How a sent pop is flown down. */
	struct FSentPopPlan
	{
		bool bUnhook = true;
		/** Crouch (the load button) from the top of the jump to the touchdown. */
		bool bCrouch = true;
		/** The kite's stick from 0.3 s after the pop to the touchdown, towards the side of travel (0: the bar centred). */
		float AirSteer = 0.0f;
		/** The arms from 0.3 s after the pop (the bar's sheet; 0.5 is the middle). */
		float AirBar = 0.5f;
		bool bTrace = false;
	};

	/** The moment before the board touches. */
	struct FSentPopTouchdown
	{
		bool bTookOff = false;
		bool bLanded = false;
		bool bCrashed = false;
		bool bBarLost = false;
		bool bApproach = false;
		float ApexM = 0.0f;
		float AirSeconds = 0.0f;
		float SinkMS = 0.0f;
		float LandingG = 0.0f;
		float KiteClockDeg = 0.0f;
		float KiteElevationDeg = 0.0f;
		float KiteDepthDeg = 0.0f;
		float LineBW = 0.0f;
		float PeakAirBW = 0.0f;
		float PeakSlip = 0.0f;
		float RideAwayKnots = 0.0f;
		bool bPlaningAfter = false;
		FJumpRecord Record;
	};

	/** Rides to 6 s (unhooked from 0.5 s, or hooked in), loads for 0.5 s with the kite sent, pops, and flies the plan to the water and 3 s on. */
	inline FSentPopTouchdown FlySentPop(FGripRide& Ride, const FSentPopPlan& Plan, const TCHAR* Name = TEXT(""))
	{
		FSentPopTouchdown Out;
		AKiteRiderPawn* Pawn = Ride.Pawn;
		Ride.SimulateUntil(0.5f);
		if (Plan.bUnhook)
		{
			Pawn->PressHook();
			Ride.Frame();
		}
		while (!Ride.HasReached(6.0f))
		{
			// Hooked in, riding is a slight steer held towards the kite's side (a centred bar flies it to 12); unhooked, the low park holds it.
			Pawn->SteerKite(Plan.bUnhook ? 0.0f : (Ride.Board->Velocity.Y >= 0.0f ? 1.0f : -1.0f) * 0.15f);
			Ride.Frame();
		}
		Pawn->SheetKite(0.5f);
		Ride.Board->SetWeightShift(-1.0f);
		Pawn->SetLoadHeld(true);
		const float Side = Ride.Kite->GetClockDeg() >= 0.0f ? 1.0f : -1.0f;
		Pawn->SteerKite(-Side);
		Ride.SimulateUntil(6.5f);
		const int32 JumpsBefore = Ride.Board->GetJumpCount();
		const int32 RecordsBefore = Ride.Tracker->GetJumpRecordCount();
		const float PopAt = Pawn->GetSimTimeSeconds();
		Pawn->ReleaseLoadAndPop();
		Ride.Board->SetWeightShift(0.0f);
		float NextTrace = 0.0f;
		while (Ride.Board->GetJumpCount() == JumpsBefore && !Ride.HasReached(PopAt + 20.0f) && !Ride.Board->IsCrashing())
		{
			const bool bAirNow = Ride.Board->GetBoardState() == EBoardState::Airborne;
			if (Ride.HasReached(PopAt + 0.3f))
			{
				Pawn->SteerKite(Plan.AirSteer * Side);
				Pawn->SheetKite(Plan.AirBar);
				Pawn->SetLoadHeld(Plan.bCrouch && bAirNow && Ride.Board->Velocity.Z < 0.0f);
			}
			if (bAirNow)
			{
				// What the board comes down with: read before the step that lands it.
				Out.SinkMS = KiteUnits::CmToM(-Ride.Board->Velocity.Z);
				Out.KiteClockDeg = Ride.Kite->GetClockDeg();
				Out.KiteElevationDeg = Ride.Kite->GetElevationDeg();
				Out.KiteDepthDeg = Ride.Kite->GetWindowDepthDeg();
				Out.LineBW = Ride.TensionBW();
				Out.bApproach |= Ride.Kite->IsLandingApproach();
				Out.PeakAirBW = FMath::Max(Out.PeakAirBW, Out.LineBW);
				const float T = Pawn->GetSimTimeSeconds() - PopAt;
				if (Plan.bTrace && T >= NextTrace)
				{
					NextTrace = T + 0.2f;
					UE_LOG(LogTemp, Display, TEXT("POPTRACE %s t %.2f h %.2f m vz %.2f m/s speed %.1f kn kite clock %.0f el %.0f depth %.0f line %.2f BW approach %d highfall %d slip %.2f"), Name, T,
						KiteUnits::CmToM(Pawn->GetActorLocation().Z - Ride.Board->GetWaterSurfaceHeightCm()), KiteUnits::CmToM(Ride.Board->Velocity.Z), KiteUnits::CmSToKnots(Ride.Board->Velocity.Size2D()),
						Out.KiteClockDeg, Out.KiteElevationDeg, Out.KiteDepthDeg, Out.LineBW, Ride.Kite->IsLandingApproach() ? 1 : 0, Ride.Kite->IsLowParkHighFall() ? 1 : 0, Pawn->GetBarState().OverGripSeconds);
				}
			}
			Ride.Frame();
			const bool bAir = Ride.Board->GetBoardState() == EBoardState::Airborne;
			Out.bTookOff |= bAir;
			Out.ApexM = FMath::Max(Out.ApexM, KiteUnits::CmToM(Pawn->GetActorLocation().Z - Ride.Board->GetWaterSurfaceHeightCm()));
			Out.AirSeconds += bAir ? Ride.FrameSeconds : 0.0f;
			Out.PeakSlip = FMath::Max(Out.PeakSlip, Pawn->GetBarState().OverGripSeconds);
			Out.bBarLost |= Pawn->IsBarLost();
		}
		Out.bLanded = Ride.Board->GetJumpCount() != JumpsBefore;
		Out.LandingG = Ride.Board->GetLastLandingG();
		const bool bRecorded = Ride.Tracker->GetJumpRecordCount() > RecordsBefore && Ride.Tracker->GetLastJumpRecord(Out.Record);
		Out.bCrashed = Ride.Board->IsCrashing() || Out.bBarLost || !Out.bLanded || (bRecorded && Out.Record.Grade == ELandingGrade::Crash);
		// Riding away: out of the crouch, the kite held on the side of travel with a slight steer.
		Pawn->SetLoadHeld(false);
		Pawn->SheetKite(0.5f);
		const float LandedAt = Pawn->GetSimTimeSeconds();
		while (!Ride.HasReached(LandedAt + 3.0f))
		{
			Pawn->SteerKite((Ride.Board->Velocity.Y >= 0.0f ? 1.0f : -1.0f) * 0.15f);
			Ride.Frame();
			Out.bBarLost |= Pawn->IsBarLost();
		}
		Out.bCrashed |= Ride.Board->IsCrashing() || Out.bBarLost;
		Out.RideAwayKnots = KiteUnits::CmSToKnots(Ride.Board->Velocity.Size2D());
		Out.bPlaningAfter = Ride.Board->GetBoardState() == EBoardState::Planing;
		return Out;
	}

	inline FString Describe(const FSentPopTouchdown& O)
	{
		return FString::Printf(TEXT("apex %.1f m, %.1f s in the air, touchdown: sink %.2f m/s, %.1f g, kite clock %.0f, %.0f deg up, %.0f deg in the window, line %.2f BW (most in the air %.2f), approach flown %d, slip to %.2f s, bar lost %d, landed %d %s (%s), crashed %d, %.1f kn after 3 s planing %d"),
			O.ApexM, O.AirSeconds, O.SinkMS, O.LandingG, O.KiteClockDeg, O.KiteElevationDeg, O.KiteDepthDeg, O.LineBW, O.PeakAirBW, O.bApproach ? 1 : 0, O.PeakSlip, O.bBarLost ? 1 : 0, O.bLanded ? 1 : 0,
			*UEnum::GetDisplayValueAsText(O.Record.Grade).ToString(), *UEnum::GetDisplayValueAsText(O.Record.LandingCause).ToString(), O.bCrashed ? 1 : 0, O.RideAwayKnots, O.bPlaningAfter ? 1 : 0);
	}
}

// The sent unhooked pop in steady 30 kn on the 9 m^2 goes to 9.6 m. Under the low park the kite stayed at the
// window's edge, 47 to 50 deg up, the whole way down (0.55 body weights in the lines) and the board came in at
// 9.9 m/s: 12.1 g standing, a crash, and 6.6 g crouched. The landing approach of a hooked-in jump was never flown,
// because the low park came first. Now a high unhooked fall is handed to the airborne hold and its approach
// (UKiteComponent::LowParkHighFallSinkMS): 8.6 m/s, 5.2 g crouched (9.5 g standing, a hard landing ridden away from).
// A landing flown badly still crashes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTrickSentUnhookedPopLandsAt30Kn, "KiteSurf.Trick.SentUnhookedPopLandsAt30Kn", TrickGripTest::Flags)

bool FKiteSurfTrickSentUnhookedPopLandsAt30Kn::RunTest(const FString& Parameters)
{
	auto Fly = [this](const TCHAR* Name, const FSentPopPlan& Plan, float HighFallSinkMS, FSentPopTouchdown& Out)
	{
		FGripRide Ride(30.0f);
		if (!TestTrue(TEXT("Ride set up"), Ride.IsValid()))
		{
			return false;
		}
		if (HighFallSinkMS >= 0.0f)
		{
			Ride.Kite->LowParkHighFallSinkMS = HighFallSinkMS;
		}
		Out = FlySentPop(Ride, Plan, Name);
		const FString What = FString::Printf(TEXT("30 kn, sent pop, %s: %s"), Name, *Describe(Out));
		AddInfo(What);
		UE_LOG(LogTemp, Display, TEXT("GRIP %s"), *What);
		return true;
	};
	FSentPopPlan Crouched;
	Crouched.bTrace = true;
	FSentPopPlan HookedIn;
	HookedIn.bUnhook = false;
	FSentPopPlan Standing;
	Standing.bCrouch = false;
	// Flown badly: the bar pulled in, the kite steered back behind the rider and low, and the legs straight. Crouched,
	// that one is 7.0 g, a sketchy landing (kite too low) that stops the board at 3 kn; it takes the legs to save it.
	FSentPopPlan Bad;
	Bad.bCrouch = false;
	Bad.AirSteer = -1.0f;
	Bad.AirBar = 1.0f;
	FSentPopTouchdown Good, Hooked, Stood, Parked, Badly;
	if (!Fly(TEXT("unhooked, bar centred, crouched"), Crouched, -1.0f, Good) || !Fly(TEXT("hooked in, bar centred, crouched"), HookedIn, -1.0f, Hooked)
		|| !Fly(TEXT("unhooked, bar centred, standing"), Standing, -1.0f, Stood) || !Fly(TEXT("unhooked, crouched, the kite left parked low (as before)"), Crouched, 0.0f, Parked)
		|| !Fly(TEXT("unhooked, standing, bar in and the kite steered low behind"), Bad, -1.0f, Badly))
	{
		return false;
	}

	// The scenario is the high one (9.6 m), with the bar kept.
	TestTrue(FString::Printf(TEXT("The sent unhooked pop is a high one, 8 to 12 m (%.1f m)"), Good.ApexM), Good.bTookOff && Good.ApexM >= 8.0f && Good.ApexM <= 12.0f);
	TestTrue(TEXT("The bar is kept all the way"), !Good.bBarLost && Good.PeakSlip < 0.5f * FBarTunables().GripLimitSeconds);
	// Landed and ridden away from.
	TestTrue(TEXT("Centred and crouched, it lands and is not a crash"), Good.bLanded && !Good.bCrashed && Good.Record.Grade != ELandingGrade::Crash);
	TestTrue(FString::Printf(TEXT("The landing approach is flown unhooked too (kite %.0f deg up at the touchdown)"), Good.KiteElevationDeg), Good.bApproach && Good.KiteElevationDeg >= 40.0f);
	const float MaxG = 6.3f;      // 5.2 measured; 6.6 with the kite left parked, 12.1 standing under it
	const float MaxSinkMS = 9.2f; // 8.6 measured; 9.9 with the kite left parked
	TestTrue(FString::Printf(TEXT("at %.1f g or less (%.2f g)"), MaxG, Good.LandingG), Good.LandingG <= MaxG);
	TestTrue(FString::Printf(TEXT("sinking at %.1f m/s or less (%.2f m/s)"), MaxSinkMS, Good.SinkMS), Good.SinkMS <= MaxSinkMS);
	TestTrue(FString::Printf(TEXT("and rides away planing at 12 kn or more (%.1f kn)"), Good.RideAwayKnots), Good.bPlaningAfter && Good.RideAwayKnots >= 12.0f);
	// What the hand-over is worth: the same jump with the kite left parked low comes down faster and harder.
	TestTrue(FString::Printf(TEXT("The approach slows the fall by 1 m/s or more (%.2f against %.2f m/s parked)"), Good.SinkMS, Parked.SinkMS), Parked.SinkMS - Good.SinkMS >= 1.0f);
	TestTrue(FString::Printf(TEXT("and takes 1 g or more off the landing (%.2f against %.2f g parked)"), Good.LandingG, Parked.LandingG), Parked.LandingG - Good.LandingG >= 1.0f);
	TestTrue(TEXT("The parked kite's approach is never flown (the control is the old flight)"), !Parked.bApproach);
	// The hooked-in jump, for comparison: it lands, and softer still.
	TestTrue(FString::Printf(TEXT("Hooked in, the same send lands (%.2f g)"), Hooked.LandingG), Hooked.bLanded && !Hooked.bCrashed && Hooked.bApproach && Hooked.LandingG <= MaxG);
	// Standing is harder than crouched (9.5 g against 12.1 before; 10 is the legs' limit, so that one is not a floor here).
	TestTrue(FString::Printf(TEXT("Standing it lands harder than crouched (%.2f against %.2f g)"), Stood.LandingG, Good.LandingG), Stood.LandingG > Good.LandingG + 2.0f);
	// The positive control: a landing flown badly still crashes, on the same straight legs that land the centred bar.
	TestTrue(FString::Printf(TEXT("Bar in and the kite low behind, standing: a crash (%.2f g)"), Badly.LandingG), Badly.bCrashed && Badly.LandingG > 10.0f);
	TestTrue(TEXT("where the centred bar, standing, is not"), !Stood.bCrashed);
	return true;
}

// Overpowered and unhooked (the 9 m^2 in 30 kn, the owner's second rig) is hard but not an instant loss. Riding
// in the level's gusts with the hands off keeps the bar; an unhooked pop, sent or not, keeps it and is landed;
// holding the edge against the kite makes the hands slip and loses it, but not at once, and a rider who lets
// the edge go 0.3 s after the slip starts keeps it. Before, any pull over the limit for 0.15 s took the bar:
// lost 1.0 to 14 s after unhooking with the hands off, and 0.5 s after a sent pop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTrickOverpoweredUnhookedIsRecoverable, "KiteSurf.Trick.OverpoweredUnhookedIsRecoverable", TrickGripTest::Flags)

bool FKiteSurfTrickOverpoweredUnhookedIsRecoverable::RunTest(const FString& Parameters)
{
	const float Limit = FBarTunables().GripLimitSeconds;
	for (const int32 Seed : { 1, 2 })
	{
		FGripRide Ride(30.0f, 9.0f, true, Seed);
		if (!TestTrue(TEXT("Ride set up"), Ride.IsValid()))
		{
			return false;
		}
		const FEdgeRide O = RideUnhooked(Ride, 0.0f, 60.0f);
		const FString What = FString::Printf(TEXT("30 kn gusts (seed %d), unhooked, hands off for 60 s: peak %.2f BW, slip to %.2f of the grip, bar lost at %.1f s, %.1f kn at the end"),
			Seed, O.PeakBW, O.PeakSlip / Limit, O.LostAt, O.EndKnots);
		AddInfo(What);
		UE_LOG(LogTemp, Display, TEXT("GRIP %s"), *What);
		TestTrue(What + TEXT(": the bar is kept"), O.LostAt < 0.0f && !O.bCrashed);
		TestTrue(What + TEXT(": with half the grip to spare"), O.PeakSlip < 0.5f * Limit);
	}
	for (const bool bGusts : { false, true })
	{
		for (const float SendSteer : { 0.0f, 1.0f })
		{
			FGripRide Ride(30.0f, 9.0f, bGusts, 1);
			if (!TestTrue(TEXT("Ride set up"), Ride.IsValid()))
			{
				return false;
			}
			const FGripOutcome O = FlyUnhookedPop(Ride, 0.5f, SendSteer);
			const FString What = FString::Printf(TEXT("30 kn%s, unhooked pop%s: %s"), bGusts ? TEXT(" gusts") : TEXT(""), SendSteer > 0.0f ? TEXT(" with the kite sent") : TEXT(""), *Describe(O));
			AddInfo(What);
			UE_LOG(LogTemp, Display, TEXT("GRIP %s"), *What);
			TestTrue(What + TEXT(": took off and landed"), O.bTookOff && O.bLanded);
			TestTrue(What + TEXT(": the bar is kept"), !O.bBarLost);
			TestTrue(What + TEXT(": ridden away from"), O.bPlaningAfter);
			// The sent pop in steady wind goes to 9.6 m and is landed standing here, at 9.5 g, just inside the legs' 10:
			// a hard landing, not a crash (12.1 g until the high fall was handed to the landing approach). Crouched
			// it is 5.2 g: KiteSurf.Trick.SentUnhookedPopLandsAt30Kn.
			TestTrue(What + TEXT(": not a crash"), !O.bCrashed);
		}
	}
	{
		// The edge held against the kite from the moment of unhooking: the hard way to ride overpowered.
		FGripRide Held(30.0f, 9.0f, true, 1);
		FGripRide Eased(30.0f, 9.0f, true, 1);
		if (!TestTrue(TEXT("Rides set up"), Held.IsValid() && Eased.IsValid()))
		{
			return false;
		}
		const FEdgeRide H = RideUnhooked(Held, 0.5f, 20.0f);
		const FEdgeRide E = RideUnhooked(Eased, 0.5f, 20.0f, 0.3f);
		const FString What = FString::Printf(TEXT("30 kn gusts, unhooked, the edge held: peak %.2f BW, over the limit from %.2f s, bar lost at %.2f s; let go 0.3 s after each slip starts: peak %.2f BW, slip to %.2f of the grip, bar lost at %.2f s, %.1f kn at the end"),
			H.PeakBW, H.SlipAt, H.LostAt, E.PeakBW, E.PeakSlip / Limit, E.LostAt, E.EndKnots);
		AddInfo(What);
		UE_LOG(LogTemp, Display, TEXT("GRIP %s"), *What);
		TestTrue(What + TEXT(": holding the edge loses the bar (it is hard)"), H.LostAt > 0.0f);
		TestTrue(What + TEXT(": but not within 0.4 s of the first slip"), H.LostAt - H.SlipAt > 0.4f);
		TestTrue(What + TEXT(": easing the edge keeps it"), E.LostAt < 0.0f && !E.bCrashed);
	}
	// The default rig has room: nothing slips in an unhooked pop in 20 kn.
	{
		FGripRide Ride(20.0f);
		const FGripOutcome O = FlyUnhookedPop(Ride, 0.5f, 1.0f);
		const FString What = FString::Printf(TEXT("20 kn, unhooked pop with the kite sent: %s"), *Describe(O));
		AddInfo(What);
		UE_LOG(LogTemp, Display, TEXT("GRIP %s"), *What);
		TestTrue(What + TEXT(": the bar is kept without a slip"), !O.bBarLost && O.PeakSlip <= 0.0f && O.bLanded && !O.bCrashed);
	}
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
