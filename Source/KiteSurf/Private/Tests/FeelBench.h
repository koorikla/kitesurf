#pragma once
#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping


#include "CoreMinimal.h"
#include "Engine/World.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurf.h"
#include "KiteSurfGameMode.h"
#include "KiteWaterSurface.h"
#include "WindComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// The benchmark also builds against the project's older commits, to measure how the feel has moved
// (docs/physics/feel.md): there FEEL_LEGACY is defined, the components tick themselves and the
// ride starts with the bar where the game mode put it.
#ifndef FEEL_LEGACY
#define FEEL_LEGACY 0
#endif
#ifndef FEEL_SELF_TICK
#define FEEL_SELF_TICK FEEL_LEGACY   // the kite and the board tick themselves
#endif
#ifndef FEEL_NO_SEED
#define FEEL_NO_SEED FEEL_LEGACY     // the wind has no seed
#endif
#ifndef FEEL_NO_NEUTRAL
#define FEEL_NO_NEUTRAL FEEL_LEGACY  // the bar has no middle it returns to
#endif
#ifndef FEEL_NO_LANDING_G
#define FEEL_NO_LANDING_G FEEL_LEGACY
#endif

/**
 * The feel benchmark's rig (docs/physics/feel.md): the ride a player gets, flown by scripted hands
 * that do what a player does, with the numbers a player would notice.
 *
 * Unlike KiteScenario::FScenarioRide this leaves everything as the game starts it: the bar at the
 * middle of its throw, the gusts the level has, no assist switched on for the test. What it measures
 * is what a player meets.
 */
namespace KiteFeel
{
	constexpr float FrameSeconds = 1.0f / 60.0f;
	constexpr float CmSPerKnot = 51.44f;
	constexpr float GravityMS2 = 9.81f;
	/** The gear screen's defaults: every level starts with these unless the player changes them. */
	constexpr float DefaultWindKnots = 20.0f;
	constexpr float DefaultKiteAreaM2 = 9.0f;

	inline float KnotsToCmS(float Knots) { return Knots * CmSPerKnot; }
	inline float CmSToKnots(float CmS) { return CmS / CmSPerKnot; }

	/** The water the ride is on. The test world has no Water plugin body, so waves are a sum of sines standing still. */
	enum class ESea : uint8
	{
		Flat,
		OpenWater,   // L_OpenWater's wave range (scripts/editor/make_open_water_level.py): up to 0.3 m of amplitude, 8 to 40 m long
		Storm,       // L_StormWater's: up to 1.5 m of amplitude, 12 to 50 m long, with its chop
	};

	/** A sea of a few sine waves in different directions, standing still: swell, wave faces and chop to ride across. */
	class FFeelSea : public IKiteWaterSurface
	{
	public:
		struct FWave { float AmplitudeCm; float WavelengthCm; float DirectionDeg; };

		explicit FFeelSea(ESea Sea)
		{
			if (Sea == ESea::Storm)
			{
				Waves = { { 150.0f, 5000.0f, 10.0f }, { 70.0f, 2500.0f, -35.0f }, { 35.0f, 1600.0f, 60.0f }, { 20.0f, 1200.0f, -80.0f } };
			}
			else if (Sea == ESea::OpenWater)
			{
				Waves = { { 30.0f, 4000.0f, 10.0f }, { 15.0f, 1800.0f, -35.0f }, { 8.0f, 1100.0f, 60.0f }, { 4.0f, 800.0f, -80.0f } };
			}
		}

		virtual void SampleWaterSurface(const FVector2D& PositionXY, float& OutHeight, FVector& OutNormal) const override
		{
			OutHeight = 0.0f;
			FVector2D Slope = FVector2D::ZeroVector;
			for (const FWave& Wave : Waves)
			{
				const FVector2D Direction(FMath::Cos(FMath::DegreesToRadians(Wave.DirectionDeg)), FMath::Sin(FMath::DegreesToRadians(Wave.DirectionDeg)));
				const float K = 2.0f * PI / Wave.WavelengthCm;
				const float Phase = K * FVector2D::DotProduct(PositionXY, Direction);
				OutHeight += Wave.AmplitudeCm * FMath::Sin(Phase);
				Slope += Direction * (Wave.AmplitudeCm * K * FMath::Cos(Phase));
			}
			OutNormal = FVector(-Slope.X, -Slope.Y, 1.0f).GetSafeNormal();
		}

		virtual float GetWaterHeight(const FVector2D& PositionXY) const override
		{
			float Height = 0.0f;
			FVector Normal = FVector::UpVector;
			SampleWaterSurface(PositionXY, Height, Normal);
			return Height;
		}

		virtual FVector GetWaterNormal(const FVector2D& PositionXY) const override
		{
			float Height = 0.0f;
			FVector Normal = FVector::UpVector;
			SampleWaterSurface(PositionXY, Height, Normal);
			return Normal;
		}

	private:
		TArray<FWave> Waves;
	};

	struct FFeelRide
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UKiteComponent* Kite = nullptr;
		UBoardMovementComponent* Board = nullptr;
		UWindComponent* Wind = nullptr;

		// Running tallies, kept by Frame().
		int32 UnpoppedTakeoffs = 0;
		int32 PoppedTakeoffs = 0;
		int32 KiteCrashes = 0;
		int32 RiderCrashes = 0;
		float MaxHeightCm = 0.0f;
		/** The highest the board was above the water under it while not in the air: how far a crest threw it without a take-off. */
		float MaxClearOfWaterCm = 0.0f;
		/** The deepest the board was under the water's surface. */
		float MaxUnderWaterCm = 0.0f;
		float MaxTensionN = 0.0f;
		float PlaningSeconds = 0.0f;
		float AirborneSeconds = 0.0f;
		float FloatingSeconds = 0.0f;
		float Seconds = 0.0f;
		bool bNaN = false;

		/** KiteAreaM2 0 rigs the size the gear screen recommends for the wind. bGusts leaves the wind's gusts and direction drift as the game has them. */
		FFeelRide(float WindKnots, float KiteAreaM2 = 0.0f, EKiteModel Model = EKiteModel::Loop, bool bGusts = false, int32 Seed = 1, float TackSide = 1.0f)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			if (!Pawn)
			{
				return;
			}
			Kite = Pawn->GetKite();
			Board = Pawn->GetBoardMovement();
			Wind = Pawn->GetWind();
			if (!Kite || !Board || !Wind)
			{
				return;
			}
			Wind->BaseWind = FVector(KnotsToCmS(WindKnots), 0.0f, 0.0f);
#if !FEEL_NO_SEED
			Wind->Seed = Seed;
#endif
			if (!bGusts)
			{
				Wind->GustStrength = 0.0f;
				Wind->DirectionDriftDeg = 0.0f;
			}
			Kite->SetKiteModel(Model);
			Kite->SetKiteSize(KiteAreaM2 > 0.0f ? KiteAreaM2 : UKiteComponent::RecommendKiteSizeM2(WindKnots));
			// For tuning, the loop assists from the command line; without the switches the kite is as the game has it.
			FParse::Value(FCommandLine::Get(), TEXT("KiteLoopRoundBefore="), Kite->AirLoopRoundBeforeWaterSeconds);
			FParse::Value(FCommandLine::Get(), TEXT("KiteLoopHurry="), Kite->AirLoopMaxHurry);
			FParse::Value(FCommandLine::Get(), TEXT("KiteLoopClearance="), Kite->LoopPullOutClearanceCm);
			FParse::Value(FCommandLine::Get(), TEXT("KiteLoopPullOutHurry="), Kite->LoopPullOutMaxHurry);
			FParse::Value(FCommandLine::Get(), TEXT("KiteLoopMinWind="), Kite->AirLoopMinWindMS);
			FParse::Value(FCommandLine::Get(), TEXT("KiteDownwindShare="), Kite->DownwindDriveShare);
			FParse::Value(FCommandLine::Get(), TEXT("KiteDownwindFrom="), Kite->DownwindDriveFromDeg);
			FParse::Value(FCommandLine::Get(), TEXT("KiteDownwindFull="), Kite->DownwindDriveFullDeg);
			AKiteSurfGameMode::InitializeRide(Pawn, KnotsToCmS(12.0f), TackSide);
#if !FEEL_NO_NEUTRAL
			// As AKiteSurfGameMode::InitializePlayerRide leaves a player's bar: at the middle.
			StartSheet = Pawn->BarNeutralSheet;
#endif
#if !FEEL_LEGACY
			// And a player's rider: relaxed on the board until the stick is held.
			Board->bRelaxedStance = true;
#endif
			Pawn->SheetKite(StartSheet);
		}

		~FFeelRide()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}

		bool IsValid() const { return Pawn && Kite && Board && Wind; }

		/** Puts the ride on a sea with waves. */
		void SetSea(ESea Sea)
		{
			if (Sea != ESea::Flat)
			{
				Board->SetWaterSurface(MakeShared<FFeelSea>(Sea));
			}
		}

		/** Puts the rider at rest in the water with the kite parked overhead: where a water start begins. */
		void PlaceAtRest()
		{
			Board->Velocity = FVector::ZeroVector;
			Board->SetBoardState(EBoardState::Displacement);
			Kite->SetWindowPosition(0.0f, 8.0f);
		}

		void Frame()
		{
#if FEEL_SELF_TICK
			Kite->UpdateKite(FrameSeconds);
			Pawn->Tick(FrameSeconds);
			Board->TickComponent(FrameSeconds, LEVELTICK_All, nullptr);
#else
			Pawn->Tick(FrameSeconds);
#endif
			Seconds += FrameSeconds;
			const bool bAirborne = Board->GetBoardState() == EBoardState::Airborne;
			if (bAirborne && !bWasAirborne)
			{
				// A take-off the script did not ask for with a pop this frame is one the kite made.
				(bPoppedThisFrame ? PoppedTakeoffs : UnpoppedTakeoffs)++;
				TakeoffLocation = Pawn->GetActorLocation();
			}
			if (!bAirborne && bWasAirborne)
			{
				++Landings;
				LastJumpDistanceCm = FVector::Dist2D(Pawn->GetActorLocation(), TakeoffLocation);
			}
			bWasAirborne = bAirborne;
			bPoppedThisFrame = false;
			if (Kite->IsCrashed() && !bKiteWasCrashed)
			{
				++KiteCrashes;
			}
			bKiteWasCrashed = Kite->IsCrashed();
			if (Board->IsCrashing() && !bRiderWasCrashing)
			{
				++RiderCrashes;
			}
			bRiderWasCrashing = Board->IsCrashing();
			const float ClearCm = static_cast<float>(Pawn->GetActorLocation().Z) - Board->GetWaterSurfaceHeightCm();
			MaxUnderWaterCm = FMath::Max(MaxUnderWaterCm, -ClearCm);
			if (!bAirborne && !Board->IsFloating())
			{
				MaxClearOfWaterCm = FMath::Max(MaxClearOfWaterCm, ClearCm);
			}
			if (bAirborne)
			{
				AirborneSeconds += FrameSeconds;
				MaxHeightCm = FMath::Max(MaxHeightCm, Board->GetCurrentJumpHeight());
			}
			else if (Board->IsFloating())
			{
				FloatingSeconds += FrameSeconds;
			}
			else if (Board->IsPlaning())
			{
				PlaningSeconds += FrameSeconds;
			}
			MaxTensionN = FMath::Max(MaxTensionN, Kite->GetLineTensionN());
			bNaN |= Pawn->GetActorLocation().ContainsNaN() || Kite->GetKiteWorldPosition().ContainsNaN() || Board->Velocity.ContainsNaN();
		}

		void Simulate(float InSeconds)
		{
			const int32 Frames = FMath::RoundToInt(InSeconds / FrameSeconds);
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				Frame();
			}
		}

		float SpeedKnots() const { return CmSToKnots(Board->Velocity.Size2D()); }
		float BodyWeights(float TensionN) const { return TensionN / (Board->MassKg * GravityMS2); }
		bool IsAirborne() const { return Board->GetBoardState() == EBoardState::Airborne; }

		/** The side of the window the rider is riding towards: +1 when the board is moving to the right looking downwind. */
		float RidingSide() const
		{
			const FVector Crosswind = FVector::CrossProduct(FVector::UpVector, Kite->GetDownwindDir());
			const float Across = FVector::DotProduct(Board->Velocity, Crosswind);
			return Across >= 0.0f ? 1.0f : -1.0f;
		}

		/**
		 * A player's hands keeping the kite in a band of the window on one side: the bar goes towards the
		 * band when the kite is above it and away when it is below, and inside it is held a little
		 * towards the kite's side (HoldSteer). A centred bar flies the kite back to 12 (owner decision
		 * 2026-12-06), so riding powered is a slight steer held, not a bar let go. Returns the bar it set.
		 */
		float HoldKiteBetween(float Side, float LowClockDeg, float HighClockDeg, float BarAmount = 1.0f)
		{
			const float Clock = Kite->GetClockDeg() * Side;
			float Bar = Side * HoldSteer;
			if (Clock < LowClockDeg)
			{
				Bar = Side * BarAmount;
			}
			else if (Clock > HighClockDeg)
			{
				Bar = -Side * BarAmount;
			}
			Pawn->SteerKite(Bar);
			return Bar;
		}

		/** Lets go of the jump button: the pop. */
		bool Pop()
		{
			bPoppedThisFrame = Pawn->ReleaseLoadAndPop();
			return bPoppedThisFrame;
		}

		/** The nose's direction, for how fast it is turning. */
		FVector Nose() const { return Kite->GetKiteHeading(); }

		float StartSheet = 0.7f;
		/** The slight steer a player holds towards the kite's side to keep it low: just past the dead zone, it lowers the kite gently and the band's other edge catches it. */
		float HoldSteer = 0.15f;
		/**
		 * MeasureJump's ride before the jump is flown with the kite parked in its band by the hold
		 * (UKiteComponent::bParkHoldAssist, the kite school's auto-park) and the bar let go there, as
		 * every jump was until 2026-12-06, in place of the slight steer held. The hold goes off again as
		 * the bar goes over for the send, so the jump, its landing and the ride away are the player's.
		 */
		bool bParkKiteBeforeJump = false;
		int32 Landings = 0;
		float LastJumpDistanceCm = 0.0f;

	private:
		FVector TakeoffLocation = FVector::ZeroVector;
		bool bWasAirborne = false;
		bool bPoppedThisFrame = false;
		bool bKiteWasCrashed = false;
		bool bRiderWasCrashing = false;
	};

	/** What sending the kite from one side of the window to the other measured. */
	struct FKiteResponse
	{
		float LatencySeconds = -1.0f;     // bar over to the nose being 2 deg from where it would have been with the bar left alone
		float SecondsToZenith = -1.0f;    // bar over to 12 o'clock
		float SecondsToFarSide = -1.0f;   // bar over to 45 deg on the other side
		float PeakWindowDegPerS = 0.0f;   // fastest the kite moved round the rider
		float PeakTurnDegPerS = 0.0f;     // fastest the nose turned, smoothed over a tenth of a second
		float PeakTensionBW = 0.0f;
		float MaxHeightCm = 0.0f;
	};

	/**
	 * Bar hard over away from the kite, from a settled ride, until the kite is 45 deg down the other
	 * side. Twin is a second ride built the same way: it is flown with the same hands up to the send and
	 * then left with the bar where it was, and the latency is how long the two kites take to part.
	 */
	inline FKiteResponse MeasureSendAcross(FFeelRide& Ride, FFeelRide& Twin, float SettleSeconds = 3.0f, float TimeoutSeconds = 8.0f)
	{
		FKiteResponse Out;
		float SmoothedTurnRate = 0.0f;
		const float Side = FMath::Sign(Ride.Kite->GetClockDeg()) != 0.0f ? FMath::Sign(Ride.Kite->GetClockDeg()) : 1.0f;
		for (float T = 0.0f; T < SettleSeconds; T += FrameSeconds)
		{
			Twin.Pawn->SteerKite(Ride.HoldKiteBetween(Side, 50.0f, 65.0f, 0.5f));
			Ride.Frame();
			Twin.Frame();
		}
		// The two rides are the same ride until now, or the latency means nothing.
		const bool bTwinned = FVector::DotProduct(Ride.Nose(), Twin.Nose()) > 0.99999f;
		Ride.Pawn->SteerKite(-Side);
		FVector LastDir = (Ride.Kite->GetKiteWorldPosition() - Ride.Pawn->GetActorLocation()).GetSafeNormal();
		FVector LastNose = Ride.Nose();
		const float StartHeight = Ride.MaxHeightCm;
		Ride.MaxHeightCm = 0.0f;
		for (float T = FrameSeconds; T <= TimeoutSeconds; T += FrameSeconds)
		{
			Ride.Frame();
			const FVector NoseNow = Ride.Nose();
			const float TurnRate = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(NoseNow, LastNose), -1.0f, 1.0f))) / FrameSeconds;
			LastNose = NoseNow;
			SmoothedTurnRate += (TurnRate - SmoothedTurnRate) * FMath::Min(FrameSeconds / 0.1f, 1.0f);
			Out.PeakTurnDegPerS = FMath::Max(Out.PeakTurnDegPerS, SmoothedTurnRate);
			if (bTwinned && Out.LatencySeconds < 0.0f)
			{
				Twin.Frame();
				if (FVector::DotProduct(NoseNow, Twin.Nose()) < FMath::Cos(FMath::DegreesToRadians(2.0f)))
				{
					Out.LatencySeconds = T;
				}
			}
			const FVector Dir = (Ride.Kite->GetKiteWorldPosition() - Ride.Pawn->GetActorLocation()).GetSafeNormal();
			const float MovedDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dir, LastDir), -1.0f, 1.0f)));
			Out.PeakWindowDegPerS = FMath::Max(Out.PeakWindowDegPerS, MovedDeg / FrameSeconds);
			LastDir = Dir;
			Out.PeakTensionBW = FMath::Max(Out.PeakTensionBW, Ride.BodyWeights(Ride.Kite->GetLineTensionN()));
			const float Clock = Ride.Kite->GetClockDeg() * Side;
			if (Out.SecondsToZenith < 0.0f && Clock <= 0.0f)
			{
				Out.SecondsToZenith = T;
			}
			if (Clock <= -45.0f)
			{
				Out.SecondsToFarSide = T;
				break;
			}
		}
		Out.MaxHeightCm = Ride.MaxHeightCm;
		Ride.MaxHeightCm = FMath::Max(Ride.MaxHeightCm, StartHeight);
		Ride.Pawn->SteerKite(0.0f);
		return Out;
	}

	/** What a kite loop flown from the water measured. */
	struct FLoopResult
	{
		bool bCompleted = false;
		float SecondsFor360 = -1.0f;
		float MeanTurnDegPerS = 0.0f;
		float PeakTensionBW = 0.0f;
		float MaxHeightCm = 0.0f;
		bool bKiteCrashed = false;
		bool bRiderCrashed = false;
	};

	/** Bar hard over towards the kite, held raw (the loop button), from a settled ride, until the nose has gone once round. */
	inline FLoopResult MeasureWaterLoop(FFeelRide& Ride, float SettleSeconds = 3.0f, float TimeoutSeconds = 8.0f)
	{
		FLoopResult Out;
		const float Side = FMath::Sign(Ride.Kite->GetClockDeg()) != 0.0f ? FMath::Sign(Ride.Kite->GetClockDeg()) : 1.0f;
		for (float T = 0.0f; T < SettleSeconds; T += FrameSeconds)
		{
			Ride.HoldKiteBetween(Side, 40.0f, 55.0f, 0.5f);
			Ride.Frame();
		}
		const int32 KiteCrashesBefore = Ride.KiteCrashes;
		const int32 RiderCrashesBefore = Ride.RiderCrashes;
		Ride.MaxHeightCm = 0.0f;
		Ride.Kite->SetLoopHeld(true);
		Ride.Pawn->SteerKite(Side);
		float TurnedDeg = 0.0f;
		for (float T = FrameSeconds; T <= TimeoutSeconds; T += FrameSeconds)
		{
			Ride.Frame();
			TurnedDeg = FMath::Abs(Ride.Kite->GetTurnDeg());
			Out.PeakTensionBW = FMath::Max(Out.PeakTensionBW, Ride.BodyWeights(Ride.Kite->GetLineTensionN()));
			if (TurnedDeg >= 360.0f)
			{
				Out.bCompleted = true;
				Out.SecondsFor360 = T;
				Out.MeanTurnDegPerS = 360.0f / T;
				break;
			}
			if (Ride.Kite->IsCrashed())
			{
				break;
			}
		}
		Ride.Kite->SetLoopHeld(false);
		Ride.Pawn->SteerKite(0.0f);
		Ride.Simulate(4.0f);
		Out.MaxHeightCm = Ride.MaxHeightCm;
		Out.bKiteCrashed = Ride.KiteCrashes > KiteCrashesBefore;
		Out.bRiderCrashed = Ride.RiderCrashes > RiderCrashesBefore;
		return Out;
	}

	/** What a water start measured. */
	struct FWaterStart
	{
		float SecondsToPlaning = -1.0f;
		float PlaningShare = 0.0f;       // of the 20 s after getting up
		int32 UnpoppedTakeoffs = 0;
		float MaxHeightCm = 0.0f;
		float EndSpeedKnots = 0.0f;
	};

	/**
	 * From rest in the water with the kite at 12: dive the kite to one side and keep it working there,
	 * as a player would. The board is left alone.
	 */
	inline FWaterStart MeasureWaterStart(FFeelRide& Ride, float TimeoutSeconds = 30.0f, float RideOnSeconds = 20.0f)
	{
		FWaterStart Out;
		Ride.PlaceAtRest();
		Ride.Simulate(2.0f);
		const float Side = 1.0f;
		// The hands dive the kite and keep it low, between 50 and 65 on the clock, with a slight steer
		// held inside the band (HoldKiteBetween): a centred bar flies the kite back to 12.
		const float WaterStartLowClockDeg = 50.0f;
		const float WaterStartHighClockDeg = 65.0f;
		const int32 TakeoffsBefore = Ride.UnpoppedTakeoffs;
		Ride.MaxHeightCm = 0.0f;
		float PlaningFor = 0.0f;
		for (float T = 0.0f; T < TimeoutSeconds; T += FrameSeconds)
		{
			Ride.HoldKiteBetween(Side, WaterStartLowClockDeg, WaterStartHighClockDeg);
			Ride.Frame();
			PlaningFor = (Ride.Board->IsPlaning() && !Ride.Board->IsFloating() && !Ride.IsAirborne()) ? PlaningFor + FrameSeconds : 0.0f;
			if (PlaningFor >= 2.0f)
			{
				Out.SecondsToPlaning = T - 2.0f;
				break;
			}
		}
		if (Out.SecondsToPlaning >= 0.0f)
		{
			const float PlaningBefore = Ride.PlaningSeconds;
			for (float T = 0.0f; T < RideOnSeconds; T += FrameSeconds)
			{
				Ride.HoldKiteBetween(Side, WaterStartLowClockDeg, WaterStartHighClockDeg);
				Ride.Frame();
			}
			Out.PlaningShare = (Ride.PlaningSeconds - PlaningBefore) / RideOnSeconds;
		}
		Out.UnpoppedTakeoffs = Ride.UnpoppedTakeoffs - TakeoffsBefore;
		Out.MaxHeightCm = Ride.MaxHeightCm;
		Out.EndSpeedKnots = Ride.SpeedKnots();
		Ride.Pawn->SteerKite(0.0f);
		return Out;
	}

	/** What a stretch of ordinary riding measured. */
	struct FCruise
	{
		float PlaningShare = 0.0f;
		float MeanSpeedKnots = 0.0f;
		float UpwindMS = 0.0f;           // made good against the wind, mean
		int32 UnpoppedTakeoffs = 0;
		int32 KiteCrashes = 0;
		int32 RiderCrashes = 0;
		float MaxHeightCm = 0.0f;
		float MaxTensionBW = 0.0f;
		float MeanPullBW = 0.0f;         // the lines' pull over the ride: what the rider leans against
		float LowPullBW = 0.0f;          // the pull is above this nine tenths of the time
		float HighPullBW = 0.0f;         // and below this nine tenths of the time
		float SlackShare = 0.0f;         // share of the ride with under a quarter of a body weight in the lines: nothing dragging the rider
		float EndHeadingAboveBeamDeg = 0.0f; // where the board points at the end, upwind of a beam reach
		float MeanStick = 0.0f;          // how much of the carve stick the edge took, mean (0 left alone, 1 held hard over)
	};

	/** How the board is ridden on a cruise. */
	enum class ECruiseEdge : uint8
	{
		Relaxed, // the board is pointed and the stick left alone: a rider standing on it
		Hard,    // the stick held upwind as far as it takes to keep the course: a rider driving the edge in
	};

	/**
	 * Ordinary riding: the kite kept between LowClockDeg and HighClockDeg on the riding side with
	 * BarAmount of the bar (and a slight steer held inside the band), or left alone with bHandsOff (the
	 * kite then flies to 12 and parks), and the board pointed AboveBeamDeg upwind of
	 * a beam reach (negative bears away). With ECruiseEdge::Hard the script keeps that course with the
	 * carve stick, as a player holding an edge does; relaxed, it points the board once and lets it be.
	 */
	inline FCruise MeasureCruise(FFeelRide& Ride, float RideSeconds, bool bHandsOff = false, float AboveBeamDeg = 0.0f, ECruiseEdge Edge = ECruiseEdge::Relaxed, float LowClockDeg = 35.0f, float HighClockDeg = 60.0f, float BarAmount = 1.0f, float HeldSteer = 0.0f)
	{
		// HeldSteer, if not 0, replaces the band: that much bar held towards the kite's side the whole
		// ride and nothing else, the least a player does to ride powered.
		FCruise Out;
		const float Side = Ride.RidingSide();
		const float BeamYaw = Ride.Pawn->GetActorRotation().Yaw;
		if (AboveBeamDeg != 0.0f)
		{
			const FRotator Heading(0.0f, BeamYaw + AboveBeamDeg * Side, 0.0f);
			Ride.Pawn->SetActorRotation(Heading);
			Ride.Board->Velocity = Heading.Vector() * Ride.Board->Velocity.Size2D();
		}
		const auto HeadingAboveBeam = [&]() { return Side * FRotator::NormalizeAxis(Ride.Pawn->GetActorRotation().Yaw - BeamYaw); };
		const FVector Start = Ride.Pawn->GetActorLocation();
		const float PlaningBefore = Ride.PlaningSeconds;
		double SpeedSum = 0.0;
		double PullSum = 0.0;
		double StickSum = 0.0;
		TArray<float> Pulls;
		int32 Frames = 0;
		int32 SlackFrames = 0;
		for (float T = 0.0f; T < RideSeconds; T += FrameSeconds)
		{
			if (HeldSteer != 0.0f)
			{
				Ride.Pawn->SteerKite(Side * HeldSteer);
			}
			else if (!bHandsOff)
			{
				Ride.HoldKiteBetween(Side, LowClockDeg, HighClockDeg, BarAmount);
			}
			if (Edge == ECruiseEdge::Hard)
			{
				// The stick towards the wind while the board points below the course, eased off over the
				// last 5 deg; positive carve input turns the board to its left, which is upwind on this tack
				// when Side is +1.
				const float Stick = FMath::Clamp((AboveBeamDeg - HeadingAboveBeam()) / 5.0f, -1.0f, 1.0f);
				Ride.Pawn->EdgeBoard(Side * Stick);
				StickSum += FMath::Abs(Stick);
			}
			Ride.Frame();
			SpeedSum += Ride.SpeedKnots();
			const float PullBW = Ride.BodyWeights(Ride.Kite->GetLineTensionN());
			PullSum += PullBW;
			Pulls.Add(PullBW);
			SlackFrames += PullBW < 0.25f ? 1 : 0;
			++Frames;
		}
		if (Edge == ECruiseEdge::Hard)
		{
			Ride.Pawn->EdgeBoard(0.0f);
		}
		Out.PlaningShare = (Ride.PlaningSeconds - PlaningBefore) / RideSeconds;
		Out.MeanSpeedKnots = Frames > 0 ? static_cast<float>(SpeedSum / Frames) : 0.0f;
		Out.UpwindMS = 0.01f * (-(Ride.Pawn->GetActorLocation() - Start).X) / RideSeconds;
		Out.UnpoppedTakeoffs = Ride.UnpoppedTakeoffs;
		Out.KiteCrashes = Ride.KiteCrashes;
		Out.RiderCrashes = Ride.RiderCrashes;
		Out.MaxHeightCm = Ride.MaxHeightCm;
		Out.MaxTensionBW = Ride.BodyWeights(Ride.MaxTensionN);
		if (Frames > 0)
		{
			Pulls.Sort();
			Out.MeanPullBW = static_cast<float>(PullSum / Frames);
			Out.LowPullBW = Pulls[FMath::Clamp(Frames / 10, 0, Frames - 1)];
			Out.HighPullBW = Pulls[FMath::Clamp(Frames - 1 - Frames / 10, 0, Frames - 1)];
			Out.SlackShare = static_cast<float>(SlackFrames) / Frames;
			Out.MeanStick = static_cast<float>(StickSum / Frames);
		}
		Out.EndHeadingAboveBeamDeg = HeadingAboveBeam();
		return Out;
	}

	/** What a deliberate jump measured. */
	struct FJump
	{
		bool bLeftTheWater = false;
		bool bPopped = false;
		float SendFromClockDeg = 0.0f;   // where on the clock the kite was, on the riding side, when the send began
		float SendSeconds = 0.0f;        // bar over to leaving the water
		float ApexCm = 0.0f;
		float AirtimeSeconds = 0.0f;
		float DistanceCm = 0.0f;
		float LandingG = 0.0f;
		bool bCrashed = false;
		bool bKiteCrashed = false;
		int32 Loops = 0;
		float PeakKiteSpeedMS = 0.0f;    // the kite's speed relative to the rider while they are in the air
		float MeanAirspeedMS = 0.0f;     // the air over the canopy, averaged over the time in the air
		float LoopPeakPullBW = 0.0f;     // the hardest the lines pulled while the loop's bar was over: the yank
		float LoopSeconds = 0.0f;        // how long the loop's bar was over
		float LoopHeightLossCm = 0.0f;   // the rider's height when the loop's bar went over, less their height as the nose came round
		float PopUpPullBW = 0.0f;        // the lines' upward pull as the rider left the water
		float TakeoffSpeedMS = 0.0f;     // the rider's upward speed just after
		float RideAwayKnots = 0.0f;      // board speed 3 s after the landing
		bool bRidingAway = false;        // planing 3 s after the landing
	};

	/** When the script lets go of the jump button. */
	enum class EPopTiming : uint8
	{
		Early,   // as the kite passes 30 deg short of 12
		Peak,    // as the lines' upward pull starts to ease: a rider who feels the lift
		Late,    // as the kite passes 10 deg beyond 12
		Hold,    // never: the button stays held and the kite tears the loaded edge free
		NoSend,  // the one-button pop: the kite is left where it flies, the button held 0.4 s and let go
	};

	/**
	 * The jump a player does: ride, hold the jump button to load the edge, send the kite hard back
	 * over the top, let go to pop when Timing says (or be lifted first), pull the bar in, and in the air leave the bar centred. With bLoop the bar is held hard
	 * over the way the kite was sent once the climb has run out, LoopAfterSeconds into the air at the
	 * earliest, until the nose has gone once round: one kite loop. LoopBelowClimbCmS is the climb that
	 * counts as run out (a large number starts the loop LoopAfterSeconds into the air whatever the
	 * climb: a loop thrown on the way up), LoopWay -1 loops against the way the kite was sent, and
	 * AirFrame, if set, is called after every frame in the air with the seconds in it.
	 */
	inline FJump MeasureJump(FFeelRide& Ride, EPopTiming Timing = EPopTiming::Peak, bool bLoop = false, float LoopAfterSeconds = 0.6f, float SettleSeconds = 5.0f,
		float LoopBelowClimbCmS = 200.0f, float LoopWay = 1.0f, TFunctionRef<void(float)> AirFrame = [](float) {})
	{
		FJump Out;
		const float Side = Ride.RidingSide();
		const bool bHoldBefore = Ride.Kite->bParkHoldAssist;
		const float HoldSteerBefore = Ride.HoldSteer;
		if (Ride.bParkKiteBeforeJump)
		{
			Ride.Kite->bParkHoldAssist = true;
			Ride.HoldSteer = 0.0f;
		}
		for (float T = 0.0f; T < SettleSeconds; T += FrameSeconds)
		{
			// The held steer rests the kite at the low edge of this band, about where the hold used to park
			// it (sent from clock 62 against 58 in 20 kn, 58 against 59 in 30 kn), but not as still, and
			// the loop jump is sensitive to that (bParkKiteBeforeJump, KiteSurf.Feel.AirLoopCompletes).
			Ride.HoldKiteBetween(Side, 45.0f, 60.0f, 0.5f);
			Ride.Frame();
		}
		Ride.Kite->bParkHoldAssist = bHoldBefore;
		Ride.HoldSteer = HoldSteerBefore;
		Out.SendFromClockDeg = Ride.Kite->GetClockDeg() * Side;
		const int32 LandingsBefore = Ride.Landings;
		const int32 RiderCrashesBefore = Ride.RiderCrashes;
		const int32 KiteCrashesBefore = Ride.KiteCrashes;
		float TurnedDeg = 0.0f;
		bool bLoopStarted = false;
		bool bLoopDone = false;
		float LoopStartHeightCm = 0.0f;
		double AirspeedSum = 0.0;
		int32 AirFrames = 0;
		Ride.Pawn->SetLoadHeld(true);
		Ride.Pawn->SteerKite(Timing == EPopTiming::NoSend ? 0.0f : -Side);
		float T = 0.0f;
		float PeakUpN = 0.0f;
		for (; T < 4.0f; T += FrameSeconds)
		{
			if (Timing == EPopTiming::NoSend)
			{
				// No send: the kite is kept where it flies, which takes the slight steer held.
				Ride.HoldKiteBetween(Side, 45.0f, 60.0f, 0.5f);
			}
			Ride.Frame();
			const float UpN = Ride.Kite->GetLineForce().Z / 100.0f;
			const float Clock = Ride.Kite->GetClockDeg() * Side;
			Out.PopUpPullBW = Ride.BodyWeights(UpN);
			if (Ride.IsAirborne())
			{
				break;
			}
			PeakUpN = FMath::Max(PeakUpN, UpN);
			const bool bEasing = Ride.BodyWeights(PeakUpN) >= 1.0f && UpN < 0.9f * PeakUpN;
			if ((Timing == EPopTiming::Early && Clock <= 30.0f) || (Timing == EPopTiming::Peak && (bEasing || Clock <= -30.0f)) || (Timing == EPopTiming::Late && Clock <= -10.0f) || (Timing == EPopTiming::NoSend && T >= 0.4f))
			{
				break;
			}
		}
		Out.SendSeconds = T;
		Out.bPopped = Ride.Pop(); // already in the air, this only lets the button go
		Ride.Pawn->SheetKite(1.0f);
		Ride.Pawn->SteerKite(0.0f);
		float Air = 0.0f;
		for (T = 0.0f; T < 30.0f; T += FrameSeconds)
		{
			Ride.Frame();
			if (Ride.IsAirborne())
			{
				if (!Out.bLeftTheWater)
				{
					Out.TakeoffSpeedMS = 0.01f * Ride.Board->Velocity.Z;
				}
				Out.bLeftTheWater = true;
				Air += FrameSeconds;
				Out.ApexCm = FMath::Max(Out.ApexCm, Ride.Board->GetCurrentJumpHeight());
				TurnedDeg = FMath::Max(TurnedDeg, FMath::Abs(Ride.Kite->GetTurnDeg()));
				AirspeedSum += 0.01f * Ride.Kite->GetAirspeedCmS();
				++AirFrames;
				Out.PeakKiteSpeedMS = FMath::Max(Out.PeakKiteSpeedMS, 0.01f * ((Ride.Kite->GetKiteVelocity() - Ride.Board->Velocity).Size()));
				if (bLoop)
				{
					// One loop, started as the climb runs out: the bar hard over the way the kite was sent
					// until the nose has nearly gone round, then let go.
					if (!bLoopStarted && Air >= LoopAfterSeconds && Ride.Board->Velocity.Z < LoopBelowClimbCmS)
					{
						bLoopStarted = true;
						LoopStartHeightCm = Ride.Board->GetCurrentJumpHeight();
					}
					if (!bLoopDone && TurnedDeg >= 345.0f)
					{
						bLoopDone = true;
						Out.LoopHeightLossCm = LoopStartHeightCm - Ride.Board->GetCurrentJumpHeight();
					}
					Ride.Pawn->SteerKite(bLoopStarted && !bLoopDone ? -Side * LoopWay : 0.0f);
					if (bLoopStarted && !bLoopDone)
					{
						Out.LoopPeakPullBW = FMath::Max(Out.LoopPeakPullBW, Ride.BodyWeights(Ride.Kite->GetLineTensionN()));
						Out.LoopSeconds += FrameSeconds;
					}
				}
				AirFrame(Air);
			}
			else if (Out.bLeftTheWater || T > 1.0f)
			{
				break;
			}
		}
		Ride.Pawn->SteerKite(0.0f);
		Ride.Pawn->SheetKite(Ride.StartSheet);
		Out.AirtimeSeconds = Air;
		Out.DistanceCm = Ride.LastJumpDistanceCm;
#if !FEEL_NO_LANDING_G
		Out.LandingG = Ride.Landings > LandingsBefore ? Ride.Board->GetLastLandingG() : 0.0f;
#endif
		// Riding away is the kite steered back down and held low on the side of travel: a centred bar
		// would park it at 12 and the board would stop under it.
		const float AwaySide = Ride.RidingSide();
		for (float Away = 0.0f; Away < 3.0f; Away += FrameSeconds)
		{
			Ride.HoldKiteBetween(AwaySide, 45.0f, 60.0f, 0.5f);
			Ride.Frame();
		}
		Ride.Pawn->SteerKite(0.0f);
		Out.RideAwayKnots = Ride.SpeedKnots();
		Out.bRidingAway = Ride.Board->IsPlaning() && !Ride.Board->IsFloating() && !Ride.IsAirborne();
		Out.bCrashed = Ride.RiderCrashes > RiderCrashesBefore;
		Out.bKiteCrashed = Ride.KiteCrashes > KiteCrashesBefore;
		Out.Loops = FMath::FloorToInt((TurnedDeg + 15.0f) / 360.0f);
		Out.MeanAirspeedMS = AirFrames > 0 ? static_cast<float>(AirspeedSum / AirFrames) : 0.0f;
		return Out;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
