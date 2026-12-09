#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "BoardMovementComponent.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerCourse.h"
#include "Career/CareerMap.h"
#include "Career/CareerRules.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfUnits.h"
#include "UI/KiteSurfSaveGame.h"
#include "Tricks/TrickTrackerComponent.h"
#include "UI/KiteSurfCareerMapWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "WindComponent.h"

// Tradewind Channel as content (docs/story.md CR9): its three sessions ridden by scripted reference
// rides on the stop's set-up (25 kn, the 7 m Loop) under -nullrhi, a stronger ride for the Sick goals,
// and the signature challenge, Beat the ferry, started from the stop panel and raced on its course.
namespace CareerTradewindTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const float TradewindFrameSeconds = 1.0f / 60.0f;

	/** A rider in a throwaway world, the free ride in 12 kn (the stop's 25 kn comes from the set-up), and a career that never writes to disk. */
	struct FTradewindFixture
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UCareerSubsystem* Career = nullptr;
		ACareerSessionDirector* Director = nullptr;

		explicit FTradewindFixture(const FCareerSave& Save = FCareerSave())
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (World && GEngine)
			{
				GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			}
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			if (Pawn)
			{
				Pawn->bInterpolateRendering = false;
				if (UWindComponent* Wind = Pawn->GetWind())
				{
					Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(12.0f), 0.0f, 0.0f);
					Wind->GustStrength = 0.0f;
					Wind->DirectionDriftDeg = 0.0f;
				}
			}
			Career = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
			Career->SetWriteToDisk(false);
			Career->SetTravelEnabled(false);
			UKiteSurfSaveGame* SaveGame = NewObject<UKiteSurfSaveGame>();
			SaveGame->Career = Save;
			Career->LoadFromSaveGame(*SaveGame);
		}

		~FTradewindFixture()
		{
			if (World)
			{
				if (GEngine)
				{
					GEngine->DestroyWorldContext(World);
				}
				World->DestroyWorld(false);
			}
		}

		bool IsValid() const { return World && Pawn && Career; }

		bool StartSession(int32 Number)
		{
			const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::TradewindChannel);
			if (!Stop || !Stop->Sessions.IsValidIndex(Number - 1))
			{
				return false;
			}
			Director = ACareerSessionDirector::StartInWorld(World, *Stop, Stop->Sessions[Number - 1], Pawn, Career);
			return Director != nullptr;
		}

		void Frame()
		{
			Pawn->Tick(TradewindFrameSeconds);
			if (::IsValid(Director))
			{
				Director->UpdateSession(TradewindFrameSeconds);
			}
		}
	};

	/**
	 * The scripted rider. Three things it can do, as a player would at this stop:
	 * - Jump: ride with the kite low on the tack's side and the edge loaded, send it to 12, pop as it
	 *   climbs through PopElevationDeg, optionally grab or take the board off in the air, keep the kite
	 *   overhead and crouch on the way down (CareerSessionTests' grab jumper at 25 kn).
	 * - Downloop: ride a few seconds, then hold the bar over against the kite's side so it loops down
	 *   through the window, the board kept on a broad reach until the loop comes round; the next loop
	 *   goes the other way (the school's B6 downlooper).
	 * - Downwind: the kite held low on the tack's side and the board held BelowBeamDeg below a beam reach
	 *   with the carve stick (KiteSurf.Feel.DownwindKeepsPlaning's line).
	 */
	struct FTradewindRider
	{
		enum class EMode { Jump, Downloop, Downwind };
		enum class EPhase { Ride, Send, Air, Loop };
		EMode Mode = EMode::Jump;
		EPhase Phase = EPhase::Ride;
		float PhaseSeconds = 0.0f;
		float AirSeconds = 0.0f;
		float AtTopSeconds = 0.0f;
		float LastClock = 0.0f;
		bool bHasLastClock = false;
		float Side = 1.0f;
		int32 Sends = 0;
		int32 LoopsBefore = 0;

		// Jump.
		float RideSeconds = 5.0f;
		float PopElevationDeg = 50.0f;
		bool bGrab = false;
		bool bBoardOff = false;
		/**
		 * Stronger big-air technique: ride fast on a beam reach (rather than stalling upwind into the
		 * harness), send the kite hard with full bar, pop as it climbs through SendClockDeg (or on
		 * lift-off), and centre the bar in the air so the overhead hold carries the jump and lands softly.
		 */
		bool bFastSend = false;
		float SendClockDeg = 25.0f;
		// Downwind.
		float BelowBeamDeg = 30.0f;
		float DownwindClockDeg = 60.0f;

		float CourseBelowBeam(const AKiteRiderPawn* Pawn) const
		{
			const FVector V = Pawn->GetBoardMovement()->Velocity;
			const float YawDeg = FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
			return V.Y >= 0.0f ? 90.0f - YawDeg : 90.0f + YawDeg;
		}

		void Step(AKiteRiderPawn* Pawn, float Dt)
		{
			UKiteComponent* Kite = Pawn->GetKite();
			UBoardMovementComponent* Board = Pawn->GetBoardMovement();
			const float Clock = Kite->GetClockDeg();
			const float ClockRate = bHasLastClock && Dt > 0.0f ? (Clock - LastClock) / Dt : 0.0f;
			LastClock = Clock;
			bHasLastClock = true;
			auto SteerTo = [&](float TargetClock, float GainDeg, float MaxSteer)
			{
				Pawn->SteerKite(FMath::Clamp((TargetClock - Clock - 0.6f * ClockRate) / GainDeg, -MaxSteer, MaxSteer));
			};
			// The tack it is on: +1 to +Y (the start's), the board's own velocity says.
			const float Vy = Board->Velocity.Y;
			const float Tack = FMath::Abs(Vy) < 50.0f ? Side : (Vy > 0.0f ? 1.0f : -1.0f);
			auto HoldBelowBeam = [&](float Deg)
			{
				// Positive edge turns the board upwind on the +Y tack.
				Pawn->EdgeBoard(Tack * FMath::Clamp((CourseBelowBeam(Pawn) - Deg) * 0.04f, -0.6f, 0.6f));
			};
			PhaseSeconds += Dt;
			const bool bAir = Board->GetBoardState() == EBoardState::Airborne;

			if (Mode == EMode::Downwind)
			{
				SteerTo(DownwindClockDeg * Tack, 30.0f, 0.6f);
				Pawn->SheetKite(0.7f);
				HoldBelowBeam(BelowBeamDeg);
				Pawn->SetTrickInput(false, false, false);
				return;
			}
			if (Mode == EMode::Downloop)
			{
				if (Phase != EPhase::Loop)
				{
					SteerTo(50.0f * Side, 40.0f, 0.4f);
					Pawn->SheetKite(0.85f);
					HoldBelowBeam(10.0f);
					if (PhaseSeconds > 5.0f)
					{
						Phase = EPhase::Loop;
						PhaseSeconds = 0.0f;
						LoopsBefore = Kite->GetLoopRecordCount();
					}
					return;
				}
				Pawn->SheetKite(0.85f);
				Pawn->SteerKite(-Side);
				HoldBelowBeam(60.0f);
				if (Kite->GetLoopRecordCount() > LoopsBefore || PhaseSeconds > 12.0f)
				{
					Side = -Side;
					Phase = EPhase::Ride;
					PhaseSeconds = 0.0f;
				}
				return;
			}

			switch (Phase)
			{
			case EPhase::Ride:
			case EPhase::Loop:
				if (bFastSend)
				{
					SteerTo(55.0f * Tack, 30.0f, 0.6f);
					Pawn->SheetKite(0.75f);
					HoldBelowBeam(0.0f);
					Board->SetWeightShift(0.0f);
					Pawn->SetLoadHeld(PhaseSeconds >= RideSeconds - 0.4f && !bAir && !Board->IsCrashing());
				}
				else
				{
					SteerTo(65.0f * Tack, 30.0f, 0.6f);
					Pawn->SheetKite(0.7f);
					Pawn->EdgeBoard(0.8f * Tack);
				}
				Pawn->SetTrickInput(false, false, false);
				if (PhaseSeconds >= RideSeconds && !bAir && !Board->IsCrashing())
				{
					Phase = EPhase::Send;
					PhaseSeconds = 0.0f;
					AtTopSeconds = 0.0f;
					Side = Tack;
					++Sends;
				}
				break;
			case EPhase::Send:
				if (bFastSend)
				{
					Pawn->SteerKite(-Side);
					Pawn->SheetKite(0.75f);
					Pawn->EdgeBoard(0.0f);
					Board->SetWeightShift(-1.0f);
					Pawn->SetLoadHeld(true);
					if (bAir || Clock * Side <= SendClockDeg || PhaseSeconds > 4.0f)
					{
						Pawn->SheetKite(1.0f);
						Pawn->ReleaseLoadAndPop();
						Pawn->SteerKite(0.0f);
						Board->SetWeightShift(0.0f);
						Phase = EPhase::Air;
						PhaseSeconds = 0.0f;
						AirSeconds = 0.0f;
					}
				}
				else
				{
					SteerTo(0.0f, 25.0f, 0.8f);
					Pawn->SheetKite(0.6f);
					Pawn->EdgeBoard(0.8f * Side);
					Board->SetWeightShift(-1.0f);
					Pawn->SetLoadHeld(true);
					AtTopSeconds = Kite->GetElevationDeg() >= PopElevationDeg ? AtTopSeconds + Dt : 0.0f;
					if (AtTopSeconds >= 0.1f || PhaseSeconds > 6.0f)
					{
						Pawn->SheetKite(1.0f);
						Pawn->ReleaseLoadAndPop();
						Board->SetWeightShift(0.0f);
						Phase = EPhase::Air;
						PhaseSeconds = 0.0f;
						AirSeconds = 0.0f;
					}
				}
				break;
			case EPhase::Air:
				if (bFastSend)
				{
					Pawn->SteerKite(0.0f);
					Pawn->SheetKite(1.0f);
					Pawn->EdgeBoard(0.0f);
				}
				else
				{
					SteerTo(0.0f, 40.0f, 0.3f);
				}
				if (bAir)
				{
					AirSeconds += Dt;
					const bool bHolding = AirSeconds >= 0.15f && AirSeconds < 1.15f;
					Pawn->SetTrickInput(bBoardOff && bHolding, (bGrab || bBoardOff) && bHolding, false);
					if (Board->Velocity.Z < 0.0f)
					{
						Pawn->SetLoadHeld(true);
					}
				}
				if ((!bAir && AirSeconds > 0.2f) || PhaseSeconds > (bFastSend ? 10.0f : 8.0f))
				{
					Pawn->SetTrickInput(false, false, false);
					Pawn->SetLoadHeld(false);
					Phase = EPhase::Ride;
					PhaseSeconds = 0.0f;
				}
				break;
			}
		}
	};

	/** The jumps the trick tracker recorded, for the log. */
	FString TradewindJumpLog(const AKiteRiderPawn* Pawn)
	{
		FString Out;
		if (const UTrickTrackerComponent* Tricks = Pawn ? Pawn->GetTrickTracker() : nullptr)
		{
			for (const FJumpRecord& R : Tricks->GetJumpRecords())
			{
				Out += FString::Printf(TEXT("[%s %.1f m, %.1f s, %.0f m, %s] "), *R.TrickName, KiteUnits::CmToM(R.ApexHeightCm), R.AirtimeSeconds,
					KiteUnits::CmToM(R.DistanceCm), R.Outcome == EJumpOutcome::Crashed ? TEXT("crashed") : TEXT("landed"));
			}
		}
		return Out.IsEmpty() ? FString(TEXT("no jumps")) : Out;
	}

	/** Rides a session's battery with Policy (called each frame before the pawn ticks, with the seconds into the run), until the run ends. */
	template <typename FPolicy>
	void RideTradewindBattery(FTradewindFixture& Fx, FPolicy&& Policy, float MaxSeconds = 200.0f)
	{
		for (float T = 0.0f; T < MaxSeconds && Fx.Director && Fx.Director->IsRunActive(); T += TradewindFrameSeconds)
		{
			Policy(T);
			Fx.Frame();
		}
	}

	/** Which of the session's goals this career has banked, "id=yes/no" each. */
	FString TradewindGoalLine(const UCareerSubsystem* Career, const FCareerSessionDef& Session)
	{
		FString Out;
		for (const FCareerGoal& Goal : Session.Goals)
		{
			Out += FString::Printf(TEXT("%s=%s "), *Goal.Id.ToString(), Career->IsGoalBanked(Goal.Id) ? TEXT("yes") : TEXT("no"));
		}
		return Out;
	}

	/** A session's reference ride: the policy for it (Strong: the Sick ride). */
	template <typename FCheck>
	void RideTradewindSession(FAutomationTestBase& Test, int32 Number, bool bStrong, FCheck&& Check)
	{
		FTradewindFixture Fx;
		if (!Test.TestTrue(TEXT("Fixture"), Fx.IsValid()) || !Test.TestTrue(FString::Printf(TEXT("TC%d starts"), Number), Fx.StartSession(Number)))
		{
			return;
		}
		const FCareerSessionDef& Session = *Fx.Director->GetSession();
		FTradewindRider Rider;
		if (bStrong)
		{
			Rider.bFastSend = true;
			Rider.RideSeconds = 4.0f;
		}
		float PeakKnots = 0.0f;
		if (Number == 1)
		{
			// Open water: ride and jump.
			RideTradewindBattery(Fx, [&](float) { Rider.Step(Fx.Pawn, TradewindFrameSeconds); PeakKnots = FMath::Max(PeakKnots, KiteUnits::CmSToKnots(Fx.Pawn->GetBoardMovement()->Velocity.Size2D())); });
		}
		else if (Number == 2)
		{
			// Swell: three downloops first, then jumps.
			Rider.Mode = FTradewindRider::EMode::Downloop;
			RideTradewindBattery(Fx, [&](float)
			{
				if (Rider.Mode == FTradewindRider::EMode::Downloop && Fx.Director->GetTracker().IsMet(TEXT("TC2.Downloops")))
				{
					Rider.Mode = FTradewindRider::EMode::Jump;
					Rider.Phase = FTradewindRider::EPhase::Ride;
					Rider.PhaseSeconds = 0.0f;
				}
				Rider.Step(Fx.Pawn, TradewindFrameSeconds);
			});
		}
		else
		{
			// Chase the ferry: downwind through the first three gates, then jumps with the board off.
			Rider.Mode = FTradewindRider::EMode::Downwind;
			Rider.bBoardOff = true;
			RideTradewindBattery(Fx, [&](float)
			{
				if (Rider.Mode == FTradewindRider::EMode::Downwind && Fx.Director->GetCourseRun().GetGatesPassed() >= 3)
				{
					Rider.Mode = FTradewindRider::EMode::Jump;
					Rider.Phase = FTradewindRider::EPhase::Ride;
					Rider.PhaseSeconds = 0.0f;
				}
				Rider.Step(Fx.Pawn, TradewindFrameSeconds);
			});
		}
		Test.AddInfo(FString::Printf(TEXT("TC%d %s ride: %s| peak %.1f kn, %d send(s), %d water loop(s), %d gate(s), best three %.1f, phase %s. Jumps: %s"),
			Number, bStrong ? TEXT("strong") : TEXT("reference"), *TradewindGoalLine(Fx.Career, Session), PeakKnots, Rider.Sends,
			Fx.Director->GetTracker().GetStats().WaterLoops, Fx.Director->GetCourseRun().GetGatesPassed(), Fx.Director->GetScore(),
			*UEnum::GetValueAsString(Fx.Director->GetPhase()), *TradewindJumpLog(Fx.Pawn)));
		Check(Fx, Session);
	}

	/** A save with Mirror Lagoon's goals banked, so Tradewind Channel is open; Extra goals of Tradewind too. */
	FCareerSave OpenTradewind(int32 TradewindGoals)
	{
		const FCareerData& Data = CareerCatalog::Get();
		FCareerSave Save;
		for (const FCareerSessionDef& S : Data.FindStop(CareerCatalog::MirrorLagoon)->Sessions)
		{
			for (const FCareerGoal& G : S.Goals)
			{
				CareerRules::BankGoal(Save, G.Id, Data);
			}
		}
		int32 Banked = 0;
		for (const FCareerSessionDef& S : Data.FindStop(CareerCatalog::TradewindChannel)->Sessions)
		{
			for (const FCareerGoal& G : S.Goals)
			{
				if (Banked < TradewindGoals)
				{
					CareerRules::BankGoal(Save, G.Id, Data);
					++Banked;
				}
			}
		}
		return Save;
	}
}

using namespace CareerTradewindTest;

// docs/story.md CR9 acceptance for Tradewind Channel: the reference ride of each session banks every
// Warm-up and Solid goal on the stop's set-up.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerRideTradewindChannel, "KiteSurf.Career.RideTradewindChannel", CareerTradewindTest::Flags)

bool FKiteSurfCareerRideTradewindChannel::RunTest(const FString& Parameters)
{
	const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::TradewindChannel);
	if (!TestNotNull(TEXT("Tradewind Channel"), Stop) || !TestEqual(TEXT("three sessions"), Stop->Sessions.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("The stop is playable"), Stop->IsPlayable());
	TestEqual(TEXT("The catalogue validates"), CareerCatalog::Validate(CareerCatalog::Get()).Num(), 0);
	for (int32 Number = 1; Number <= 3; ++Number)
	{
		RideTradewindSession(*this, Number, false, [&](FTradewindFixture& Fx, const FCareerSessionDef& Session)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Goal.Tier != ECareerTier::Sick)
				{
					TestTrue(FString::Printf(TEXT("TC%d's reference ride banks %s (%s)"), Number, *Goal.Id.ToString(), *Goal.Title.ToString()), Fx.Career->IsGoalBanked(Goal.Id));
				}
			}
		});
	}
	return true;
}

// Each Sick goal passed by a stronger scripted ride, or listed as unproven in docs/story.md.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerRideTradewindChannelSick, "KiteSurf.Career.RideTradewindChannelSick", CareerTradewindTest::Flags)

bool FKiteSurfCareerRideTradewindChannelSick::RunTest(const FString& Parameters)
{
	// Proven Sick goals: the strong ride (beam reach at planing speed, full-bar send, centred bar in
	// the air) clears all four Tradewind Channel Sick goals with margin, including TC3.Jump (11.0-11.4 m
	// vs 6 m) and TC3.BeatBrock (26.2 vs 13.4).
	static const TArray<FName> Proven = { TEXT("TC1.Fly"), TEXT("TC2.LineOfFour"), TEXT("TC3.BeatBrock"), TEXT("TC3.Jump") };
	for (int32 Number = 1; Number <= 3; ++Number)
	{
		RideTradewindSession(*this, Number, true, [&](FTradewindFixture& Fx, const FCareerSessionDef& Session)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Goal.Tier == ECareerTier::Sick && Proven.Contains(Goal.Id))
				{
					TestTrue(FString::Printf(TEXT("The strong ride banks %s (%s)"), *Goal.Id.ToString(), *Goal.Title.ToString()), Fx.Career->IsGoalBanked(Goal.Id));
				}
			}
		});
	}
	return true;
}

// The road (docs/story.md section 5): Tradewind Channel opens with five goals banked at Mirror Lagoon,
// its challenge with five of its own; RACE on the stop panel then starts Beat the ferry, and a scripted
// downwind ride through the six gates inside the ferry's time stamps the pass.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerTradewindFerryChallenge, "KiteSurf.Career.TradewindFerryChallenge", CareerTradewindTest::Flags)

bool FKiteSurfCareerTradewindFerryChallenge::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	const FName TC = CareerCatalog::TradewindChannel;
	const FCareerStopDef* Stop = Data.FindStop(TC);
	if (!TestNotNull(TEXT("Tradewind Channel"), Stop))
	{
		return false;
	}

	// The map node opens by the doc's rule.
	{
		FCareerSave Save;
		TestFalse(TEXT("A new save: Tradewind Channel is locked"), CareerRules::IsStopOpen(Save, TC, Data));
		const FCareerStopDef* Lagoon = Data.FindStop(CareerCatalog::MirrorLagoon);
		int32 Banked = 0;
		for (const FCareerSessionDef& S : Lagoon->Sessions)
		{
			for (const FCareerGoal& G : S.Goals)
			{
				if (Banked < Data.GoalsToOpenNext - 1)
				{
					CareerRules::BankGoal(Save, G.Id, Data);
					++Banked;
				}
			}
		}
		TestFalse(TEXT("Four goals at Mirror Lagoon: still locked"), CareerRules::IsStopOpen(Save, TC, Data));
		CareerRules::BankGoal(Save, Lagoon->Sessions.Last().Goals.Last().Id, Data);
		TestTrue(TEXT("The fifth opens it"), CareerRules::IsStopOpen(Save, TC, Data));
		TestFalse(TEXT("but not its challenge"), CareerRules::IsChallengeOpen(Save, TC, Data));
	}

	// The panel: no RACE with four goals banked here, RACE with five.
	FTradewindFixture Locked(OpenTradewind(Data.GoalsToOpenNext - 1));
	{
		UKiteSurfCareerMapWidget* Map = CreateWidget<UKiteSurfCareerMapWidget>(Locked.World, UKiteSurfCareerMapWidget::StaticClass());
		if (TestNotNull(TEXT("Map created"), Map))
		{
			Map->SetCareerSubsystem(Locked.Career);
			Map->FocusStop(TC);
			TestTrue(TEXT("The stop's sessions can start"), Map->CanStartFocused());
			TestFalse(TEXT("Four goals: no RACE"), Map->CanStartFocusedChallenge());
			TestFalse(TEXT("and the subsystem refuses it"), Locked.Career->StartChallenge(TC));
			TestTrue(TEXT("The panel says the stamp is locked"), Map->GetChallengeText().ToString().Contains(TEXT("locked")));
		}
	}

	FTradewindFixture Fx(OpenTradewind(Data.GoalsToOpenNext));
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid()))
	{
		return false;
	}
	UKiteSurfCareerMapWidget* Map = CreateWidget<UKiteSurfCareerMapWidget>(Fx.World, UKiteSurfCareerMapWidget::StaticClass());
	if (!TestNotNull(TEXT("Map created"), Map))
	{
		return false;
	}
	Map->SetCareerSubsystem(Fx.Career);
	Map->FocusStop(TC);
	TestTrue(TEXT("Five goals: RACE shows"), Map->CanStartFocusedChallenge());
	TestEqual(TEXT("labelled with the challenge"), Map->GetChallengeLabel().ToString(), FString(TEXT("RACE  ·  Beat the ferry")));
	TestTrue(TEXT("The panel says the stamp is open"), Map->GetChallengeText().ToString().EndsWith(TEXT("Beat the ferry: open")));
	FKiteMenuNavigator& Nav = Map->GetNavigator();
	Nav.Select(Map->GetChallengeItem());
	Nav.HandleKey(EKeys::Enter);
	const FName RaceId = CareerCatalog::ChallengeSessionId(*Stop);
	TestEqual(TEXT("RACE starts it: the challenge is pending"), Fx.Career->GetPendingSessionId(), RaceId);
	TestEqual(TEXT("at its stop"), Fx.Career->GetPendingStopId(), TC);

	// The ride level picks it up as it does a session.
	Fx.Director = Fx.Career->StartPendingSession(Fx.Pawn);
	if (!TestNotNull(TEXT("The challenge begins on the rider"), Fx.Director))
	{
		return false;
	}
	ACareerSessionDirector* Director = Fx.Director;
	TestTrue(TEXT("as a challenge"), Director->IsChallenge());
	TestTrue(TEXT("on the ferry course"), Director->HasCourse() && Director->GetCourseRun().GetCourse().Id == Stop->Challenge.Course);
	TestTrue(FString::Printf(TEXT("The status line races the ferry: '%s'"), *Director->GetStatusLine()), Director->GetStatusLine().Contains(TEXT("GATE 0/6")) && Director->GetStatusLine().Contains(TEXT("FERRY")));
	const int32 GoalsBefore = CareerRules::GoalsBanked(Fx.Career->GetSave(), TC, Data);
	TestTrue(FString::Printf(TEXT("The stamp's time is the ferry's (%.1f s)"), Director->GetCourseRun().GetFerrySeconds()),
		FMath::Abs(Director->GetCourseRun().GetFerrySeconds() - Stop->Challenge.Target) < 1.0f);
	// The arrival cards fill the queue; the HUD would have shown them by the finish.
	Fx.Career->ClearCards();

	FTradewindRider Rider;
	Rider.Mode = FTradewindRider::EMode::Downwind;
	FString Track;
	float NextLog = 0.0f;
	RideTradewindBattery(Fx, [&](float T)
	{
		Rider.Step(Fx.Pawn, TradewindFrameSeconds);
		if (T >= NextLog)
		{
			const FVector2D P = Director->GetCourseRun().GetLastPosition();
			Track += FString::Printf(TEXT("[%.0fs %.0f,%.0f %.1fkn %s] "), T, P.X, P.Y, KiteUnits::CmSToKnots(Fx.Pawn->GetBoardMovement()->Velocity.Size2D()), *Director->GetCourseLine());
			NextLog += 5.0f;
		}
	});
	const FCareerCourseRun& Run = Director->GetCourseRun();
	AddInfo(FString::Printf(TEXT("Race track (s, m downwind, m across): %s"), *Track));
	AddInfo(FString::Printf(TEXT("Course %.1f s against the ferry's %.1f s and the stamp's %.0f s; Brock %.0f s. '%s'"), Run.GetCourseSeconds(), Run.GetFerrySeconds(),
		Stop->Challenge.Target, Data.FindStopRecord(TC)->Value, *Director->GetChallengeLine()));
	TestEqual(TEXT("All six gates"), Run.GetGatesPassed(), 6);
	TestEqual(TEXT("without a fault"), Run.GetFault(), ECareerCourseFault::None);
	TestEqual(TEXT("The race is over at the last gate"), Director->GetPhase(), ECareerSessionPhase::Finished);
	TestTrue(TEXT("inside the stamp's time: won"), Director->IsChallengeWon());
	TestTrue(FString::Printf(TEXT("The line says so: '%s'"), *Director->GetChallengeLine()), Director->GetChallengeLine().StartsWith(TEXT("STAMP!")));
	TestEqual(TEXT("and it is the status line"), Director->GetStatusLine(), Director->GetChallengeLine());
	const FCareerStopRecord* Record = Fx.Career->GetSave().FindStop(TC);
	TestTrue(TEXT("The pass is stamped"), Record && Record->bStamp);
	TestTrue(TEXT("with the time as the challenge best"), Record && Record->bHasChallengeBest && FMath::IsNearlyEqual(Record->ChallengeBest, Run.GetCourseSeconds(), 0.01f));
	TestEqual(TEXT("A challenge banks no goals"), CareerRules::GoalsBanked(Fx.Career->GetSave(), TC, Data), GoalsBefore);
	TestTrue(TEXT("and keeps no run of its own"), !Record || !Record->FindSession(RaceId));
	TestTrue(TEXT("Captain Odd's stamp card is waiting"), Fx.Career->GetCardQueue().GetWaiting().Contains(FName(TEXT("Stamp.Tradewind")))
		|| Fx.Career->IsCardSeen(TEXT("Stamp.Tradewind")) || Fx.Career->GetCardQueue().GetShowing() == FName(TEXT("Stamp.Tradewind")));
	TestTrue(TEXT("The map shows the stamp and the best time"), CareerMap::ChallengeStatus(Fx.Career->GetSave(), TC, Data).ToString().Contains(TEXT("stamped  ·  best")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
