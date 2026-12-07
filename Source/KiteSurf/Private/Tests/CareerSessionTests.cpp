#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "BoardMovementComponent.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfUnits.h"
#include "School/LessonCatalog.h"
#include "School/LessonDirector.h"
#include "Tricks/FreestyleHeatSubsystem.h"
#include "Tricks/TrickSessionSubsystem.h"
#include "Tricks/TrickTrackerComponent.h"
#include "UI/KiteSurfGameInstance.h"
#include "WindComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// Tests for the career's session director (docs/story.md CR2): a pawn in a throwaway world, stepped
// frame by frame at 60 fps, with an ACareerSessionDirector updated after each pawn tick as its own
// tick would be in the game. Goals bank into a UCareerSubsystem that never writes to disk.
namespace CareerSessionTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const float SessionFrameSeconds = 1.0f / 60.0f;

	struct FSessionFixture
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UCareerSubsystem* Career = nullptr;
		ACareerSessionDirector* Director = nullptr;

		FSessionFixture()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (World && GEngine)
			{
				// A context, so directors can be destroyed (ExitToFreeRide) as in a game.
				GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			}
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			if (Pawn)
			{
				Pawn->bInterpolateRendering = false;
				if (UWindComponent* Wind = Pawn->GetWind())
				{
					// A free ride in 12 kn: the stop's 20 kn has to come from the session's set-up.
					Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(12.0f), 0.0f, 0.0f);
					Wind->GustStrength = 0.0f;
					Wind->DirectionDriftDeg = 0.0f;
				}
			}
			Career = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
			Career->SetWriteToDisk(false);
			Career->SetTravelEnabled(false);
			// Mirror Lagoon, the stop these tests ride, opens with five goals at Shack Bay (docs/story.md section 5).
			const FCareerData& Data = CareerCatalog::Get();
			int32 Banked = 0;
			for (const FCareerSessionDef& Session : Data.FindStop(CareerCatalog::ShackBay)->Sessions)
			{
				for (const FCareerGoal& Goal : Session.Goals)
				{
					if (Banked < Data.GoalsToOpenNext && Career->BankGoal(Goal.Id))
					{
						++Banked;
					}
				}
			}
			Career->ClearCards();
		}

		~FSessionFixture()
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

		/** Starts a Mirror Lagoon session (1-based) with Battery seconds on the clock (the catalogue's when 0). */
		bool Start(int32 SessionNumber = 1, float Battery = 0.0f)
		{
			const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::MirrorLagoon);
			if (!Stop || !Stop->Sessions.IsValidIndex(SessionNumber - 1))
			{
				return false;
			}
			FCareerSessionDef Session = Stop->Sessions[SessionNumber - 1];
			if (Battery > 0.0f)
			{
				Session.BatterySeconds = Battery;
			}
			Director = ACareerSessionDirector::StartInWorld(World, *Stop, Session, Pawn, Career);
			return Director != nullptr;
		}

		void Frame()
		{
			Pawn->Tick(SessionFrameSeconds);
			if (::IsValid(Director))
			{
				Director->UpdateSession(SessionFrameSeconds);
			}
		}
	};

	/**
	 * A scripted rider for Mirror Lagoon's set-up (20 kn, the 9 m Loop): ride with the kite low on the
	 * tack's side, send it to 12 with the edge loaded, pop with the bar in when the kite is high, grab
	 * the board for a second in the air, keep the kite overhead and crouch on the way down; then the
	 * same again. The send-and-pop of the school's director tests (SchoolDirectorTests.cpp) with a grab.
	 */
	struct FGrabJumper
	{
		enum class EPhase { Ride, Send, Air };
		EPhase Phase = EPhase::Ride;
		float PhaseSeconds = 0.0f;
		float AirSeconds = 0.0f;
		float AtTopSeconds = 0.0f;
		float LastClock = 0.0f;
		bool bHasLastClock = false;
		int32 Sends = 0;
		/** Seconds of riding with the kite low before each send. */
		float RideSeconds = 5.0f;
		/** Grab from this long after take-off, for this long (s). */
		float GrabFromSeconds = 0.15f;
		float GrabForSeconds = 1.0f;
		/**
		 * Pop when the kite climbs through this (deg): early, with the kite still pulling up. At 50 the
		 * jumps are 3.8 to 4.0 m with 3 s in the air; at 70 they are 2.4 to 3.1 m, too close to the
		 * goal's 3 m (swept under -nullrhi on the physics of 2026-12-06).
		 */
		float PopElevationDeg = 50.0f;
		/** The most bar the send steers with. */
		float SendMaxSteer = 0.8f;

		void Step(AKiteRiderPawn* Pawn, float Dt)
		{
			UKiteComponent* Kite = Pawn->GetKite();
			UBoardMovementComponent* Board = Pawn->GetBoardMovement();
			const float Clock = Kite->GetClockDeg();
			const float ClockRate = bHasLastClock && Dt > 0.0f ? (Clock - LastClock) / Dt : 0.0f;
			LastClock = Clock;
			bHasLastClock = true;
			// A damped hand on the bar: towards a clock position, easing off as the kite gets there.
			auto SteerTo = [&](float TargetClock, float GainDeg, float MaxSteer)
			{
				Pawn->SteerKite(FMath::Clamp((TargetClock - Clock - 0.6f * ClockRate) / GainDeg, -MaxSteer, MaxSteer));
			};
			PhaseSeconds += Dt;
			const bool bAir = Board->GetBoardState() == EBoardState::Airborne;
			switch (Phase)
			{
			case EPhase::Ride:
				SteerTo(65.0f, 30.0f, 0.6f);
				Pawn->SheetKite(0.7f);
				Pawn->EdgeBoard(0.8f);
				Pawn->SetTrickInput(false, false, false);
				if (PhaseSeconds >= RideSeconds && !bAir && !Board->IsCrashing())
				{
					Phase = EPhase::Send;
					PhaseSeconds = 0.0f;
					AtTopSeconds = 0.0f;
					++Sends;
				}
				break;
			case EPhase::Send:
				SteerTo(0.0f, 25.0f, SendMaxSteer);
				Pawn->SheetKite(0.6f);
				Pawn->EdgeBoard(0.8f);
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
				break;
			case EPhase::Air:
				SteerTo(0.0f, 40.0f, 0.3f);
				if (bAir)
				{
					AirSeconds += Dt;
					Pawn->SetTrickInput(false, AirSeconds >= GrabFromSeconds && AirSeconds < GrabFromSeconds + GrabForSeconds, false);
					if (Board->Velocity.Z < 0.0f)
					{
						Pawn->SetLoadHeld(true);
					}
				}
				if ((!bAir && AirSeconds > 0.2f) || PhaseSeconds > 8.0f)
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

	/** Rides until Done says so or Seconds run out; false on timeout. */
	template <typename FDone>
	bool RideSessionUntil(FSessionFixture& Fx, FGrabJumper& Rider, float Seconds, FDone&& Done)
	{
		for (float T = 0.0f; T < Seconds; T += SessionFrameSeconds)
		{
			Rider.Step(Fx.Pawn, SessionFrameSeconds);
			Fx.Frame();
			if (Done())
			{
				return true;
			}
		}
		return false;
	}

	/** The jumps the trick tracker has recorded, one per line, for a failing test's message. */
	FString SessionJumpLog(const AKiteRiderPawn* Pawn)
	{
		FString Out;
		if (const UTrickTrackerComponent* Tricks = Pawn ? Pawn->GetTrickTracker() : nullptr)
		{
			for (const FJumpRecord& R : Tricks->GetJumpRecords())
			{
				Out += FString::Printf(TEXT("[%s %.1f m, %.1f s, %s, %d grab(s)] "), *R.TrickName, KiteUnits::CmToM(R.ApexHeightCm), R.AirtimeSeconds,
					R.Outcome == EJumpOutcome::Crashed ? TEXT("crashed") : TEXT("landed"), R.Grabs.Num());
			}
		}
		return Out.IsEmpty() ? FString(TEXT("no jumps")) : Out;
	}

	const FCareerSessionRecord* FindRun(const UCareerSubsystem* Career, FName StopId, FName SessionId)
	{
		const FCareerStopRecord* Stop = Career->GetSave().Stops.FindByPredicate([StopId](const FCareerStopRecord& S) { return S.StopId == StopId; });
		return Stop ? Stop->Sessions.FindByPredicate([SessionId](const FCareerSessionRecord& S) { return S.SessionId == SessionId; }) : nullptr;
	}
}

using namespace CareerSessionTest;

// docs/story.md CR2: a scripted ride banks the Warm-up goals of Mirror Lagoon 1 ("Jump 3 m", "Any
// grab") on a pawn under -nullrhi, through the director, the goal tracker and the career subsystem.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerSessionBanksWarmUps, "KiteSurf.Career.SessionBanksMirrorLagoonWarmUps", CareerSessionTest::Flags)

bool FKiteSurfCareerSessionBanksWarmUps::RunTest(const FString& Parameters)
{
	FSessionFixture Fx;
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid()) || !TestTrue(TEXT("Mirror Lagoon 1 starts"), Fx.Start(1)))
	{
		return false;
	}
	const ACareerSessionDirector* Director = Fx.Director;
	const UKiteComponent* Kite = Fx.Pawn->GetKite();
	const UBoardMovementComponent* Board = Fx.Pawn->GetBoardMovement();

	// The stop's set-up, and a riding start.
	TestEqual(TEXT("The session is ML1 at Mirror Lagoon"), Director->GetSessionId(), FName(TEXT("ML1")));
	TestEqual(TEXT("at Mirror Lagoon"), Director->GetStopId(), CareerCatalog::MirrorLagoon);
	TestEqual(TEXT("The run is on"), Director->GetPhase(), ECareerSessionPhase::Running);
	TestNearlyEqual(TEXT("The stop's wind (kn)"), KiteUnits::CmSToKnots(Fx.Pawn->GetWind()->BaseWind.Size()), 20.0f, 0.01f);
	TestEqual(TEXT("The stop's kite"), Kite->GetKiteModel(), EKiteModel::Loop);
	TestNearlyEqual(TEXT("at 9 m2"), Kite->AreaM2, 9.0f, 0.01f);
	TestEqual(TEXT("The stop's board"), Board->GetBoardSize(), EBoardSize::Medium);
	TestNearlyEqual(TEXT("The rider starts riding at planing speed (kn)"), KiteUnits::CmSToKnots(Board->Velocity.Size2D()), Director->StartSpeedKnots, 0.5f);
	TestNearlyEqual(TEXT("A full battery (s)"), Director->GetBatterySecondsLeft(), 150.0f, 0.01f);
	TestEqual(TEXT("Nothing is banked by starting"), Director->GetGoalsBanked(), 0);
	TestTrue(TEXT("The stop counts as visited"), Fx.Career->GetSave().Stops.ContainsByPredicate([](const FCareerStopRecord& S) { return S.StopId == CareerCatalog::MirrorLagoon && S.bVisited; }));

	TArray<FName> Broadcast;
	Fx.Career->OnGoalBanked.AddLambda([&Broadcast](FName GoalId) { Broadcast.Add(GoalId); });
	const int32 FollowersBefore = Fx.Career->GetFollowers();

	FGrabJumper Rider;
	const bool bBanked = RideSessionUntil(Fx, Rider, 100.0f, [&]()
	{
		return Fx.Career->IsGoalBanked(TEXT("ML1.Jump3")) && Fx.Career->IsGoalBanked(TEXT("ML1.AnyGrab"));
	});
	if (!TestTrue(FString::Printf(TEXT("The scripted ride banks Jump 3 m and Any grab inside the battery. Jumps: %s"), *SessionJumpLog(Fx.Pawn)), bBanked))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("Banked after %d send(s), %.1f s into the battery. Jumps: %s"), Rider.Sends, Director->GetBestThree().GetElapsed(), *SessionJumpLog(Fx.Pawn)));

	TestTrue(TEXT("Both were banked by this run"), Director->GetBankedThisRun().Contains(FName(TEXT("ML1.Jump3"))) && Director->GetBankedThisRun().Contains(FName(TEXT("ML1.AnyGrab"))));
	TestTrue(TEXT("The subsystem broadcast both"), Broadcast.Contains(FName(TEXT("ML1.Jump3"))) && Broadcast.Contains(FName(TEXT("ML1.AnyGrab"))));
	TestTrue(TEXT("The tracker has both met"), Director->GetTracker().IsMet(TEXT("ML1.Jump3")) && Director->GetTracker().IsMet(TEXT("ML1.AnyGrab")));
	TestFalse(TEXT("The Sick goal (three different grabs) is not banked by one grab"), Fx.Career->IsGoalBanked(TEXT("ML1.ThreeGrabs")));
	TestTrue(TEXT("Two Warm-up goals pay 200 followers or more"), Fx.Career->GetFollowers() >= FollowersBefore + 200);
	TestTrue(TEXT("They banked at a landing, with the battery still running"), Director->IsRunActive() && Board->GetBoardState() != EBoardState::Airborne);
	TestTrue(TEXT("The landed jump scores in the best-three session"), Director->GetScore() > 0.0f && Director->GetBestThree().GetJumps().Num() >= 1);
	const FString Line = Director->GetStatusLine();
	TestTrue(FString::Printf(TEXT("The status line has the stop, the clock and the goals: '%s'"), *Line),
		Line.StartsWith(TEXT("MIRROR LAGOON 1  ")) && Line.Contains(TEXT(" pts")) && Line.Contains(FString::Printf(TEXT("goals %d/4"), Director->GetGoalsBanked())));
	TestTrue(TEXT("The last notice names a banked goal's tier"), Director->GetNotice().StartsWith(TEXT("WARM-UP: ")) || Director->GetNotice().StartsWith(TEXT("SOLID: ")));
	return true;
}

// docs/story.md section 3: the run ends on the battery; a jump in the air when it dies is waited for
// and counts (overtime), the run's best-three total is recorded, and the ride goes on.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerSessionEndsOnBattery, "KiteSurf.Career.SessionEndsOnTheBatteryWithOvertime", CareerSessionTest::Flags)

bool FKiteSurfCareerSessionEndsOnBattery::RunTest(const FString& Parameters)
{
	// A first ride finds when the scripted rider's first jump is in the air; the ride is deterministic,
	// so a second one with a battery that dies in the middle of that jump meets the horn in the air.
	float TakeoffAt = 0.0f;
	float LandingAt = 0.0f;
	{
		FSessionFixture Probe;
		if (!TestTrue(TEXT("Probe fixture"), Probe.IsValid() && Probe.Start(1)))
		{
			return false;
		}
		FGrabJumper Rider;
		const bool bJumped = RideSessionUntil(Probe, Rider, 60.0f, [&]() { return Probe.Director->GetBestThree().GetJumps().Num() >= 1; });
		if (!TestTrue(FString::Printf(TEXT("The probe ride lands a counting jump. Jumps: %s"), *SessionJumpLog(Probe.Pawn)), bJumped))
		{
			return false;
		}
		const FJumpRecord& Jump = Probe.Director->GetBestThree().GetJumps()[0];
		TakeoffAt = Probe.Director->GetBestThree().SessionTimeOf(Jump.TakeoffTimeSeconds);
		LandingAt = TakeoffAt + Jump.AirtimeSeconds;
	}
	if (!TestTrue(FString::Printf(TEXT("The probe's jump has airtime to split (take-off %.2f s, landing %.2f s)"), TakeoffAt, LandingAt), LandingAt - TakeoffAt > 0.5f))
	{
		return false;
	}

	const float Battery = 0.5f * (TakeoffAt + LandingAt);
	FSessionFixture Fx;
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid() && Fx.Start(1, Battery)))
	{
		return false;
	}
	FGrabJumper Rider;
	bool bSawOvertime = false;
	bool bOvertimeInAir = false;
	const bool bFinished = RideSessionUntil(Fx, Rider, Battery + 20.0f, [&]()
	{
		if (Fx.Director->GetPhase() == ECareerSessionPhase::Overtime)
		{
			bOvertimeInAir = bOvertimeInAir || (!bSawOvertime && Fx.Pawn->GetBoardMovement()->GetBoardState() == EBoardState::Airborne);
			bSawOvertime = true;
		}
		return Fx.Director->GetPhase() == ECareerSessionPhase::Finished;
	});
	if (!TestTrue(TEXT("The run finishes"), bFinished))
	{
		return false;
	}
	const ACareerSessionDirector* Director = Fx.Director;
	TestTrue(TEXT("The battery died with the rider in the air: overtime"), bSawOvertime && bOvertimeInAir);
	TestEqual(TEXT("No battery left (s)"), Director->GetBatterySecondsLeft(), 0.0f);
	TestTrue(FString::Printf(TEXT("The run ended at the landing, after the battery (%.2f s of %.2f s)"), Director->GetBestThree().GetElapsed(), Battery),
		Director->GetBestThree().GetElapsed() > Battery && Director->GetBestThree().GetElapsed() < Battery + 10.0f);
	TestEqual(TEXT("The overtime jump counts"), Director->GetBestThree().GetJumps().Num(), 1);
	const float Total = Director->GetScore();
	TestTrue(TEXT("and scores"), Total > 0.0f);
	TestTrue(TEXT("Its goals bank at the overtime landing"), Fx.Career->IsGoalBanked(TEXT("ML1.Jump3")) || Fx.Career->IsGoalBanked(TEXT("ML1.AnyGrab")));

	const FCareerSessionRecord* Run = FindRun(Fx.Career, CareerCatalog::MirrorLagoon, TEXT("ML1"));
	if (TestNotNull(TEXT("The run is recorded"), Run))
	{
		TestEqual(TEXT("One attempt"), Run->Attempts, 1);
		TestNearlyEqual(TEXT("with the run's best-three total as the session's best"), Run->BestScore, Total, 0.001f);
	}
	TestTrue(TEXT("The status line says so"), Director->GetStatusLine().StartsWith(TEXT("BATTERY DEAD")));

	// Free ride after the battery: the ride goes on with the stop's set-up; nothing more is scored or recorded.
	const int32 BankedAtEnd = Fx.Career->GetGoalsBanked(CareerCatalog::MirrorLagoon);
	const int32 RecordsAtEnd = Fx.Pawn->GetTrickTracker()->GetJumpRecordCount();
	RideSessionUntil(Fx, Rider, 25.0f, [&]() { return Fx.Pawn->GetTrickTracker()->GetJumpRecordCount() > RecordsAtEnd; });
	TestTrue(TEXT("The rider jumps again after the battery"), Fx.Pawn->GetTrickTracker()->GetJumpRecordCount() > RecordsAtEnd);
	TestEqual(TEXT("The session is still finished"), Director->GetPhase(), ECareerSessionPhase::Finished);
	TestEqual(TEXT("A jump after the battery does not score"), Director->GetScore(), Total);
	TestEqual(TEXT("or bank"), Fx.Career->GetGoalsBanked(CareerCatalog::MirrorLagoon), BankedAtEnd);
	TestEqual(TEXT("Still one attempt"), FindRun(Fx.Career, CareerCatalog::MirrorLagoon, TEXT("ML1"))->Attempts, 1);
	for (int32 I = 0; I < 13 * 60; ++I)
	{
		Rider.Step(Fx.Pawn, SessionFrameSeconds);
		Fx.Frame();
	}
	TestNearlyEqual(TEXT("The stop's wind stays for the free ride (kn)"), KiteUnits::CmSToKnots(Fx.Pawn->GetWind()->BaseWind.Size()), 20.0f, 0.01f);
	TestTrue(TEXT("The finished run's line goes away"), Director->GetStatusLine().IsEmpty());
	return true;
}

// docs/story.md section 3: a goal stays banked if the run is abandoned or retried.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerAbandonedRunKeepsGoals, "KiteSurf.Career.GoalBankedInAbandonedRunStaysBanked", CareerSessionTest::Flags)

bool FKiteSurfCareerAbandonedRunKeepsGoals::RunTest(const FString& Parameters)
{
	FSessionFixture Fx;
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid() && Fx.Start(1)))
	{
		return false;
	}
	FGrabJumper Rider;
	const bool bBanked = RideSessionUntil(Fx, Rider, 100.0f, [&]() { return Fx.Career->IsGoalBanked(TEXT("ML1.Jump3")); });
	if (!TestTrue(FString::Printf(TEXT("The ride banks Jump 3 m. Jumps: %s"), *SessionJumpLog(Fx.Pawn)), bBanked))
	{
		return false;
	}
	const int32 Banked = Fx.Career->GetGoalsBanked(CareerCatalog::MirrorLagoon);
	const int32 Followers = Fx.Career->GetFollowers();
	TestTrue(TEXT("The battery is far from dead"), Fx.Director->IsRunActive() && Fx.Director->GetBatterySecondsLeft() > 30.0f);

	// Retry: a new run of the same session; what was banked is still banked and is not banked twice.
	TestTrue(TEXT("Retry restarts the session"), Fx.Director->Retry());
	TestTrue(TEXT("Jump 3 m is still banked after a retry"), Fx.Career->IsGoalBanked(TEXT("ML1.Jump3")));
	TestEqual(TEXT("The new run has banked nothing itself"), Fx.Director->GetBankedThisRun().Num(), 0);
	TestFalse(TEXT("and its tracker starts unmet"), Fx.Director->GetTracker().IsMet(TEXT("ML1.Jump3")));
	TestEqual(TEXT("but the session shows the goals banked before"), Fx.Director->GetGoalsBanked(), Banked);
	TestNearlyEqual(TEXT("A full battery again (s)"), Fx.Director->GetBatterySecondsLeft(), 150.0f, 0.01f);
	TestEqual(TEXT("and no score"), Fx.Director->GetScore(), 0.0f);
	const FCareerSessionRecord* Run = FindRun(Fx.Career, CareerCatalog::MirrorLagoon, TEXT("ML1"));
	if (TestNotNull(TEXT("The run given up is recorded"), Run))
	{
		TestEqual(TEXT("as one attempt"), Run->Attempts, 1);
		TestEqual(TEXT("that scored nothing"), Run->BestScore, 0.0f);
	}

	// Abandon: leave for the free ride in the middle of the run.
	for (int32 I = 0; I < 120; ++I)
	{
		Rider.Step(Fx.Pawn, SessionFrameSeconds);
		Fx.Frame();
	}
	ACareerSessionDirector* Director = Fx.Director;
	Director->ExitToFreeRide();
	TestTrue(TEXT("The director is gone"), !IsValid(Director));
	TestNull(TEXT("No session is on"), ACareerSessionDirector::FindInWorld(Fx.World));
	TestTrue(TEXT("Jump 3 m is still banked after the run is abandoned"), Fx.Career->IsGoalBanked(TEXT("ML1.Jump3")));
	TestEqual(TEXT("with every other goal banked in it"), Fx.Career->GetGoalsBanked(CareerCatalog::MirrorLagoon), Banked);
	TestEqual(TEXT("and its followers"), Fx.Career->GetFollowers(), Followers);
	TestEqual(TEXT("Two attempts now"), FindRun(Fx.Career, CareerCatalog::MirrorLagoon, TEXT("ML1"))->Attempts, 2);
	TestNearlyEqual(TEXT("The free ride's wind is back (kn)"), KiteUnits::CmSToKnots(Fx.Pawn->GetWind()->BaseWind.Size()), 12.0f, 0.01f);

	// And the next run of the session starts with it banked.
	if (TestTrue(TEXT("The session starts again"), Fx.Start(1)))
	{
		TestEqual(TEXT("with the goals banked before"), Fx.Director->GetGoalsBanked(), Banked);
	}
	return true;
}

// docs/story.md section 3: the battery runs on the board's simulation time, so the pause menu pauses it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerClockPauses, "KiteSurf.Career.SessionClockPausesWithThePauseMenu", CareerSessionTest::Flags)

bool FKiteSurfCareerClockPauses::RunTest(const FString& Parameters)
{
	FSessionFixture Fx;
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid() && Fx.Start(1)))
	{
		return false;
	}
	FGrabJumper Rider;
	for (int32 I = 0; I < 120; ++I)
	{
		Rider.Step(Fx.Pawn, SessionFrameSeconds);
		Fx.Frame();
	}
	const float LeftBefore = Fx.Director->GetBatterySecondsLeft();
	TestNearlyEqual(TEXT("Two seconds of riding take two seconds of battery (s)"), LeftBefore, 148.0f, 0.02f);

	// The pause menu pauses the world (AKiteSurfHUD::TogglePause: SetGamePaused, or in a world with no
	// game mode the world settings' pauser). Paused actors do not tick: neither the rider nor the director.
	TestFalse(TEXT("The director does not tick while paused"), Fx.Director->PrimaryActorTick.bTickEvenWhenPaused);
	TestFalse(TEXT("nor the rider"), Fx.Pawn->PrimaryActorTick.bTickEvenWhenPaused);
	TestFalse(TEXT("nor the board"), Fx.Pawn->GetBoardMovement()->PrimaryComponentTick.bTickEvenWhenPaused);
	APlayerState* Pauser = Fx.World->SpawnActor<APlayerState>();
	Fx.World->GetWorldSettings()->SetPauserPlayerState(Pauser);
	if (!TestTrue(TEXT("The world is paused"), Fx.World->IsPaused()))
	{
		return false;
	}
	// Five seconds of frames go by on the wall clock; the ride does not step.
	for (int32 I = 0; I < 300; ++I)
	{
		Fx.Director->UpdateSession(SessionFrameSeconds);
	}
	TestEqual(TEXT("The battery stands still while paused (s)"), Fx.Director->GetBatterySecondsLeft(), LeftBefore);
	TestEqual(TEXT("The run is still on"), Fx.Director->GetPhase(), ECareerSessionPhase::Running);

	Fx.World->GetWorldSettings()->SetPauserPlayerState(nullptr);
	TestFalse(TEXT("The world runs again"), Fx.World->IsPaused());
	// Even unpaused, frames in which the ride does not step move nothing: the clock is the board's.
	for (int32 I = 0; I < 60; ++I)
	{
		Fx.Director->UpdateSession(SessionFrameSeconds);
	}
	TestEqual(TEXT("The battery follows the board's clock, not the frame time (s)"), Fx.Director->GetBatterySecondsLeft(), LeftBefore);
	for (int32 I = 0; I < 60; ++I)
	{
		Rider.Step(Fx.Pawn, SessionFrameSeconds);
		Fx.Frame();
	}
	TestNearlyEqual(TEXT("A second of riding after the pause takes a second (s)"), Fx.Director->GetBatterySecondsLeft(), LeftBefore - 1.0f, 0.02f);
	return true;
}

// docs/story.md CR2: one mode at a time. Starting a lesson ends a career session and the other way
// round; so do the best-three session and the freestyle heat.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerOneModeAtATime, "KiteSurf.Career.LessonAndSessionEndEachOther", CareerSessionTest::Flags)

bool FKiteSurfCareerOneModeAtATime::RunTest(const FString& Parameters)
{
	FSessionFixture Fx;
	const FLessonDef* A3 = LessonCatalog::Find(TEXT("A3"));
	if (!TestTrue(TEXT("Fixture and lesson A3"), Fx.IsValid() && A3) || !TestTrue(TEXT("Mirror Lagoon 1 starts"), Fx.Start(1)))
	{
		return false;
	}
	FGrabJumper Rider;
	for (int32 I = 0; I < 60; ++I)
	{
		Rider.Step(Fx.Pawn, SessionFrameSeconds);
		Fx.Frame();
	}

	// A lesson starts: the session ends, its gear is put back, and the lesson's set-up is what the rider has.
	ACareerSessionDirector* Session = Fx.Director;
	ALessonDirector* Lesson = ALessonDirector::StartInWorld(Fx.World, *A3, Fx.Pawn);
	if (!TestNotNull(TEXT("The lesson starts during the session"), Lesson))
	{
		return false;
	}
	TestTrue(TEXT("The session's director is gone"), !IsValid(Session));
	TestNull(TEXT("No career session is on"), ACareerSessionDirector::FindInWorld(Fx.World));
	TestTrue(TEXT("The lesson runs"), Lesson->IsRunning() && Lesson->GetLessonId() == FName(TEXT("A3")));
	TestNearlyEqual(TEXT("with the lesson's wind, not the stop's (kn)"), KiteUnits::CmSToKnots(Fx.Pawn->GetWind()->BaseWind.Size()), Lesson->GetWindKnots(), 0.01f);
	const FCareerSessionRecord* Run = FindRun(Fx.Career, CareerCatalog::MirrorLagoon, TEXT("ML1"));
	TestTrue(TEXT("The session ended as a run given up"), Run && Run->Attempts == 1);

	// A session starts: the lesson ends, and the stop's set-up is what the rider has.
	if (!TestTrue(TEXT("A session starts during the lesson"), Fx.Start(2)))
	{
		return false;
	}
	TestTrue(TEXT("The lesson's director is gone"), !IsValid(Lesson));
	int32 LessonsRunning = 0;
	for (TActorIterator<ALessonDirector> It(Fx.World); It; ++It)
	{
		LessonsRunning += It->IsRunning() ? 1 : 0;
	}
	TestEqual(TEXT("No lesson runs"), LessonsRunning, 0);
	TestTrue(TEXT("Mirror Lagoon 2 is on"), Fx.Director->IsRunActive() && Fx.Director->GetSessionId() == FName(TEXT("ML2")));
	TestNearlyEqual(TEXT("with the stop's wind (kn)"), KiteUnits::CmSToKnots(Fx.Pawn->GetWind()->BaseWind.Size()), 20.0f, 0.01f);
	TestEqual(TEXT("and the stop's kite"), Fx.Pawn->GetKite()->GetKiteModel(), EKiteModel::Loop);

	// A second session replaces the first: one director.
	ACareerSessionDirector* Second = Fx.Director;
	TestTrue(TEXT("Mirror Lagoon 3 starts over Mirror Lagoon 2"), Fx.Start(3));
	TestTrue(TEXT("The second session's director is gone"), !IsValid(Second));
	int32 Directors = 0;
	for (TActorIterator<ACareerSessionDirector> It(Fx.World); It; ++It)
	{
		++Directors;
	}
	TestEqual(TEXT("One career director in the world"), Directors, 1);

	// The best-three session and the freestyle heat.
	UTrickSessionSubsystem* Sessions = Fx.World->GetSubsystem<UTrickSessionSubsystem>();
	UFreestyleHeatSubsystem* Heats = Fx.World->GetSubsystem<UFreestyleHeatSubsystem>();
	if (TestTrue(TEXT("The world has the session and heat subsystems"), Sessions && Heats))
	{
		TestEqual(TEXT("A heat is refused while the battery runs"), Heats->StartHeat(7, Fx.Pawn->GetTrickTracker()), EHeatStartResult::CareerActive);
		ACareerSessionDirector* Third = Fx.Director;
		TestTrue(TEXT("A best-three session starts"), Sessions->StartSession(90.0f, Fx.Pawn->GetTrickTracker()));
		TestTrue(TEXT("and ends the career session"), !IsValid(Third) && !ACareerSessionDirector::FindInWorld(Fx.World));
		TestTrue(TEXT("A career session starts"), Fx.Start(1));
		TestFalse(TEXT("and ends the best-three session"), Sessions->IsSessionActive());
	}
	return true;
}

// docs/story.md CR2: UCareerSubsystem::StartSession, what kitesurf.Career <stop> <session> calls.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerStartSession, "KiteSurf.Career.SessionStartsFromTheSubsystem", CareerSessionTest::Flags)

bool FKiteSurfCareerStartSession::RunTest(const FString& Parameters)
{
	// What the console types.
	const FCareerStopDef* Lagoon = UCareerSubsystem::FindStopByText(TEXT("mirrorlagoon"));
	if (!TestNotNull(TEXT("A stop is found by its id in any case"), Lagoon))
	{
		return false;
	}
	TestEqual(TEXT("It is Mirror Lagoon"), Lagoon->Id, CareerCatalog::MirrorLagoon);
	TestTrue(TEXT("A stop is found by its number"), UCareerSubsystem::FindStopByText(TEXT("2")) == Lagoon);
	TestNull(TEXT("An unknown stop is not"), UCareerSubsystem::FindStopByText(TEXT("Atlantis")));
	const FCareerSessionDef* Second = UCareerSubsystem::FindSessionByText(*Lagoon, TEXT("2"));
	TestTrue(TEXT("A session is found by its number"), Second && Second->Id == FName(TEXT("ML2")));
	TestTrue(TEXT("and by its id"), UCareerSubsystem::FindSessionByText(*Lagoon, TEXT("ml2")) == Second);
	TestNull(TEXT("A fourth session is not"), UCareerSubsystem::FindSessionByText(*Lagoon, TEXT("4")));

	FSessionFixture Fx;
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid()))
	{
		return false;
	}
	UCareerSubsystem* Career = Fx.Career;
	TestFalse(TEXT("An unknown session does not start"), Career->StartSession(CareerCatalog::MirrorLagoon, TEXT("ML9")));
	TestFalse(TEXT("nor a session of another stop"), Career->StartSession(CareerCatalog::TradewindChannel, TEXT("ML1")));
	TestEqual(TEXT("Nothing is pending"), Career->GetPendingSessionId(), FName());
	// With no game world (and travel off) the session waits for its rider, as a lesson does.
	TestTrue(TEXT("Mirror Lagoon 2 starts"), Career->StartSession(CareerCatalog::MirrorLagoon, TEXT("ML2")));
	TestEqual(TEXT("and is pending"), Career->GetPendingSessionId(), FName(TEXT("ML2")));
	TestEqual(TEXT("at its stop"), Career->GetPendingStopId(), CareerCatalog::MirrorLagoon);

	// The ride level starts it on the rider (what AKiteSurfGameMode does once the rider spawns).
	ACareerSessionDirector* Director = Career->StartPendingSession(Fx.Pawn);
	if (!TestNotNull(TEXT("A director is spawned for the pending session"), Director))
	{
		return false;
	}
	TestEqual(TEXT("In the rider's world"), Director->GetWorld(), Fx.World);
	TestEqual(TEXT("On the rider"), Director->GetRider(), Fx.Pawn);
	TestTrue(TEXT("Running ML2"), Director->IsRunActive() && Director->GetSessionId() == FName(TEXT("ML2")));
	TestTrue(TEXT("It banks into the subsystem that started it"), Director->GetCareerSubsystem() == Career);
	TestEqual(TEXT("The pending session is consumed"), Career->GetPendingSessionId(), FName());
	TestNull(TEXT("Nothing pending: nothing to start"), Career->StartPendingSession(Fx.Pawn));
	TestTrue(TEXT("The first director still runs"), IsValid(Director) && Director->IsRunActive());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
