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

// Shack Bay as content (docs/story.md CR9): its three sessions ridden by scripted reference rides on
// the stop's set-up (18 kn, the 10 m Boost) under -nullrhi, a stronger ride for the Sick goals, and
// the signature challenge, Round Bob, started from the stop panel and raced round the buoy.
namespace CareerShackBayTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const float ShackFrameSeconds = 1.0f / 60.0f;

	/** A rider in a throwaway world, the free ride in 12 kn (the stop's 18 kn comes from the set-up), and a career that never writes to disk. */
	struct FShackFixture
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UCareerSubsystem* Career = nullptr;
		ACareerSessionDirector* Director = nullptr;

		explicit FShackFixture(const FCareerSave& Save = FCareerSave())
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

		~FShackFixture()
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
			const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::ShackBay);
			if (!Stop || !Stop->Sessions.IsValidIndex(Number - 1))
			{
				return false;
			}
			Director = ACareerSessionDirector::StartInWorld(World, *Stop, Stop->Sessions[Number - 1], Pawn, Career);
			return Director != nullptr;
		}

		void Frame()
		{
			Pawn->Tick(ShackFrameSeconds);
			if (::IsValid(Director))
			{
				Director->UpdateSession(ShackFrameSeconds);
			}
		}
	};

	/**
	 * The scripted rider, as a player would ride this stop:
	 * - Jump: ride with the kite low on the tack's side and the edge loaded, send it to 12, pop as it
	 *   climbs through PopElevationDeg, keep the kite overhead and crouch on the way down
	 *   (CareerTradewindTests' jumper).
	 * - Leg: the kite held on the tack's side and the board held CourseDeg above a beam reach (negative:
	 *   below it) on the tack Side; a leg on the other tack starts with a turn: bar out and head up to slow
	 *   down, fly the kite over the top and dive it down the new side (the school's A5 tacker).
	 */
	struct FShackRider
	{
		enum class EMode { Jump, Leg };
		enum class EPhase { Ride, Send, Air, Slow, Cross, Dive };
		EMode Mode = EMode::Jump;
		EPhase Phase = EPhase::Ride;
		float PhaseSeconds = 0.0f;
		float AirSeconds = 0.0f;
		float AtTopSeconds = 0.0f;
		float LastClock = 0.0f;
		bool bHasLastClock = false;
		float Side = 1.0f;
		int32 Sends = 0;
		int32 Turns = 0;

		// Jump.
		float RideSeconds = 5.0f;
		float PopElevationDeg = 50.0f;
		// Leg.
		float LegSide = 1.0f;
		float CourseDeg = 0.0f;
		float LegClockDeg = 55.0f;
		float LegBar = 0.85f;
		float SlowToMS = 5.0f;

		static float CourseAboveBeam(const AKiteRiderPawn* Pawn)
		{
			const FVector V = Pawn->GetBoardMovement()->Velocity;
			const float YawDeg = FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
			return V.Y >= 0.0f ? YawDeg - 90.0f : -90.0f - YawDeg;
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
			const float Vy = Board->Velocity.Y;
			const float Tack = FMath::Abs(Vy) < 50.0f ? Side : (Vy > 0.0f ? 1.0f : -1.0f);
			auto HoldCourse = [&](float Deg)
			{
				Pawn->EdgeBoard(Tack * FMath::Clamp((Deg - CourseAboveBeam(Pawn)) * 0.04f, -0.6f, 0.6f));
			};
			const float SpeedMS = KiteUnits::CmToM(Board->Velocity.Size2D());
			PhaseSeconds += Dt;
			const bool bAir = Board->GetBoardState() == EBoardState::Airborne;

			if (Mode == EMode::Leg)
			{
				Pawn->SetTrickInput(false, false, false);
				const bool bCrossed = -Side * Clock > 0.0f;
				switch (Phase)
				{
				case EPhase::Slow:
					Pawn->SheetKite(0.2f);
					SteerTo(Side * 40.0f, 40.0f, 0.4f);
					HoldCourse(35.0f);
					if (SpeedMS < SlowToMS || PhaseSeconds > 5.0f)
					{
						Phase = EPhase::Cross;
						PhaseSeconds = 0.0f;
					}
					return;
				case EPhase::Cross:
					Pawn->SheetKite(0.6f);
					Pawn->SteerKite(-Side * 0.6f);
					Pawn->EdgeBoard(0.0f);
					if (bCrossed && -Side * Clock > 15.0f)
					{
						Phase = EPhase::Dive;
						PhaseSeconds = 0.0f;
					}
					return;
				case EPhase::Dive:
					Pawn->SheetKite(0.85f);
					Pawn->SteerKite(-Side);
					Pawn->EdgeBoard(0.0f);
					if (-Side * Clock > 35.0f || PhaseSeconds > 4.0f)
					{
						Side = -Side;
						Phase = EPhase::Ride;
						PhaseSeconds = 0.0f;
						++Turns;
					}
					return;
				default:
					break;
				}
				// Riding the leg: turn first when on the other tack (the kite's side says which).
				if (LegSide != Side && !bAir)
				{
					Phase = SlowToMS > 0.0f ? EPhase::Slow : EPhase::Cross;
					PhaseSeconds = 0.0f;
					return;
				}
				SteerTo(LegClockDeg * Side, 40.0f, 0.4f);
				Pawn->SheetKite(LegBar);
				HoldCourse(CourseDeg);
				return;
			}

			switch (Phase)
			{
			case EPhase::Ride:
			default:
				SteerTo(65.0f * Tack, 30.0f, 0.6f);
				Pawn->SheetKite(0.7f);
				Pawn->EdgeBoard(0.8f * Tack);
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
				break;
			case EPhase::Air:
				SteerTo(0.0f, 40.0f, 0.3f);
				if (bAir)
				{
					AirSeconds += Dt;
					if (Board->Velocity.Z < 0.0f)
					{
						Pawn->SetLoadHeld(true);
					}
				}
				if ((!bAir && AirSeconds > 0.2f) || PhaseSeconds > 8.0f)
				{
					Pawn->SetLoadHeld(false);
					Phase = EPhase::Ride;
					PhaseSeconds = 0.0f;
				}
				break;
			}
		}

		void StartLeg(float InSide, float InCourseDeg)
		{
			if (Mode != EMode::Leg)
			{
				Mode = EMode::Leg;
				Phase = EPhase::Ride;
				PhaseSeconds = 0.0f;
			}
			LegSide = InSide;
			CourseDeg = InCourseDeg;
		}

		void StartJumping()
		{
			Mode = EMode::Jump;
			Phase = EPhase::Ride;
			PhaseSeconds = 0.0f;
		}
	};

	FString ShackJumpLog(const AKiteRiderPawn* Pawn)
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

	template <typename FPolicy>
	void RideShackBattery(FShackFixture& Fx, FPolicy&& Policy, float MaxSeconds = 200.0f)
	{
		for (float T = 0.0f; T < MaxSeconds && Fx.Director && Fx.Director->IsRunActive(); T += ShackFrameSeconds)
		{
			Policy(T);
			Fx.Frame();
		}
	}

	FString ShackGoalLine(const UCareerSubsystem* Career, const FCareerSessionDef& Session)
	{
		FString Out;
		for (const FCareerGoal& Goal : Session.Goals)
		{
			Out += FString::Printf(TEXT("%s=%s "), *Goal.Id.ToString(), Career->IsGoalBanked(Goal.Id) ? TEXT("yes") : TEXT("no"));
		}
		return Out;
	}

	/** A session's reference ride (Strong: the Sick ride). */
	template <typename FCheck>
	void RideShackSession(FAutomationTestBase& Test, int32 Number, bool bStrong, FCheck&& Check)
	{
		FShackFixture Fx;
		if (!Test.TestTrue(TEXT("Fixture"), Fx.IsValid()) || !Test.TestTrue(FString::Printf(TEXT("SB%d starts"), Number), Fx.StartSession(Number)))
		{
			return;
		}
		const FCareerSessionDef& Session = *Fx.Director->GetSession();
		FShackRider Rider;
		Rider.PopElevationDeg = bStrong ? 40.0f : 50.0f;
		float PeakKnots = 0.0f;
		float MaxUpwind = -1000.0f;
		const float StartUpwind = Fx.Director->GetTracker().GetStats().GetUpwindNetM();
		auto Observe = [&]()
		{
			PeakKnots = FMath::Max(PeakKnots, KiteUnits::CmSToKnots(Fx.Pawn->GetBoardMovement()->Velocity.Size2D()));
			MaxUpwind = FMath::Max(MaxUpwind, Fx.Director->GetTracker().GetStats().GetUpwindNetM() - StartUpwind);
		};
		if (Number == 1)
		{
			// First clip: ride a beam reach for 300 m, then jump.
			Rider.StartLeg(1.0f, 0.0f);
			RideShackBattery(Fx, [&](float)
			{
				if (Rider.Mode == FShackRider::EMode::Leg && Fx.Director->GetTracker().IsMet(TEXT("SB1.Ride")))
				{
					Rider.StartJumping();
				}
				Rider.Step(Fx.Pawn, ShackFrameSeconds);
				Observe();
			});
		}
		else if (Number == 2)
		{
			// Buzz learns to fly: a beam reach at speed, three turns, then jumps.
			Rider.StartLeg(1.0f, 0.0f);
			float LegStart = 0.0f;
			RideShackBattery(Fx, [&](float T)
			{
				if (Rider.Mode == FShackRider::EMode::Leg)
				{
					if (Fx.Director->GetTracker().IsMet(TEXT("SB2.Turns")) && Fx.Director->GetTracker().IsMet(TEXT("SB2.HoldSpeed")))
					{
						Rider.StartJumping();
					}
					else if (Fx.Director->GetTracker().IsMet(TEXT("SB2.HoldSpeed")) && Rider.Phase == FShackRider::EPhase::Ride && T - LegStart > 8.0f)
					{
						Rider.StartLeg(-Rider.Side, 0.0f);
						LegStart = T;
					}
				}
				Rider.Step(Fx.Pawn, ShackFrameSeconds);
				Observe();
			});
		}
		else
		{
			// Hold your ground: upwind on the start's tack, then jumps.
			Rider.StartLeg(1.0f, bStrong ? 25.0f : 20.0f);
			const FName Last = bStrong ? FName(TEXT("SB3.UpwindSick")) : FName(TEXT("SB3.Upwind2"));
			RideShackBattery(Fx, [&](float)
			{
				if (Rider.Mode == FShackRider::EMode::Leg && Fx.Director->GetTracker().IsMet(Last))
				{
					Rider.StartJumping();
				}
				Rider.Step(Fx.Pawn, ShackFrameSeconds);
				Observe();
			});
		}
		Test.AddInfo(FString::Printf(TEXT("SB%d %s ride: %s| peak %.1f kn, most upwind %.0f m, ride %.0f m, %d send(s), %d turn(s), best three %.1f, phase %s. Jumps: %s"),
			Number, bStrong ? TEXT("strong") : TEXT("reference"), *ShackGoalLine(Fx.Career, Session), PeakKnots, MaxUpwind,
			Fx.Director->GetTracker().GetStats().BestCleanRideM, Rider.Sends, Rider.Turns, Fx.Director->GetScore(),
			*UEnum::GetValueAsString(Fx.Director->GetPhase()), *ShackJumpLog(Fx.Pawn)));
		Check(Fx, Session);
	}

	/** A save with Extra goals of Shack Bay banked. */
	FCareerSave ShackSave(int32 ShackGoals)
	{
		const FCareerData& Data = CareerCatalog::Get();
		FCareerSave Save;
		int32 Banked = 0;
		for (const FCareerSessionDef& S : Data.FindStop(CareerCatalog::ShackBay)->Sessions)
		{
			for (const FCareerGoal& G : S.Goals)
			{
				if (Banked < ShackGoals)
				{
					CareerRules::BankGoal(Save, G.Id, Data);
					++Banked;
				}
			}
		}
		return Save;
	}
}

using namespace CareerShackBayTest;

// docs/story.md CR9 acceptance for Shack Bay: the reference ride of each session banks every Warm-up
// and Solid goal on the stop's set-up.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerRideShackBay, "KiteSurf.Career.RideShackBay", CareerShackBayTest::Flags)

bool FKiteSurfCareerRideShackBay::RunTest(const FString& Parameters)
{
	const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::ShackBay);
	if (!TestNotNull(TEXT("Shack Bay"), Stop) || !TestEqual(TEXT("three sessions"), Stop->Sessions.Num(), 3))
	{
		return false;
	}
	TestTrue(TEXT("The stop is playable"), Stop->IsPlayable());
	TestEqual(TEXT("The catalogue validates"), CareerCatalog::Validate(CareerCatalog::Get()).Num(), 0);
	for (int32 Number = 1; Number <= 3; ++Number)
	{
		RideShackSession(*this, Number, false, [&](FShackFixture& Fx, const FCareerSessionDef& Session)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Goal.Tier != ECareerTier::Sick)
				{
					TestTrue(FString::Printf(TEXT("SB%d's reference ride banks %s (%s)"), Number, *Goal.Id.ToString(), *Goal.Title.ToString()), Fx.Career->IsGoalBanked(Goal.Id));
				}
			}
		});
	}
	return true;
}

// Each Sick goal passed by a stronger scripted ride, or listed as unproven in docs/story.md.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerRideShackBaySick, "KiteSurf.Career.RideShackBaySick", CareerShackBayTest::Flags)

bool FKiteSurfCareerRideShackBaySick::RunTest(const FString& Parameters)
{
	// Proven Sick goals; the rest are listed as unproven in docs/story.md (CR9, Shack Bay).
	// SB2.BeatBrock is not: Brock's clip is 125 % of the reference ride's best three (13.8 against 11.0), and
	// the strong ride's straight airs score less (6.0).
	static const TArray<FName> Proven = { TEXT("SB1.CleanLandings"), TEXT("SB3.UpwindSick") };
	for (int32 Number = 1; Number <= 3; ++Number)
	{
		RideShackSession(*this, Number, true, [&](FShackFixture& Fx, const FCareerSessionDef& Session)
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

// The road (docs/story.md section 5): Shack Bay is home and open on a new save, Mirror Lagoon opens with
// five goals banked here, and so does Round Bob; RACE on the stop panel then starts it, and a scripted
// ride upwind round Bob and back through the beach line inside the battery stamps the pass.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerShackBayRoundBob, "KiteSurf.Career.ShackBayRoundBob", CareerShackBayTest::Flags)

bool FKiteSurfCareerShackBayRoundBob::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	const FName SB = CareerCatalog::ShackBay;
	const FCareerStopDef* Stop = Data.FindStop(SB);
	if (!TestNotNull(TEXT("Shack Bay"), Stop))
	{
		return false;
	}

	// The map nodes open by the doc's rule.
	{
		FCareerSave Save;
		TestTrue(TEXT("A new save: Shack Bay, home, is open"), CareerRules::IsStopOpen(Save, SB, Data));
		TestEqual(TEXT("and it is where CONTINUE goes"), CareerRules::ContinueStop(Save, Data), SB);
		TestFalse(TEXT("Mirror Lagoon is locked"), CareerRules::IsStopOpen(Save, CareerCatalog::MirrorLagoon, Data));
		Save = ShackSave(Data.GoalsToOpenNext - 1);
		TestFalse(TEXT("Four goals here: still locked"), CareerRules::IsStopOpen(Save, CareerCatalog::MirrorLagoon, Data));
		TestFalse(TEXT("and Round Bob too"), CareerRules::IsChallengeOpen(Save, SB, Data));
		Save = ShackSave(Data.GoalsToOpenNext);
		TestTrue(TEXT("The fifth opens Mirror Lagoon"), CareerRules::IsStopOpen(Save, CareerCatalog::MirrorLagoon, Data));
		TestTrue(TEXT("and Round Bob"), CareerRules::IsChallengeOpen(Save, SB, Data));
	}

	// The panel: no RACE with four goals banked, RACE with five.
	{
		FShackFixture Locked(ShackSave(Data.GoalsToOpenNext - 1));
		UKiteSurfCareerMapWidget* Map = CreateWidget<UKiteSurfCareerMapWidget>(Locked.World, UKiteSurfCareerMapWidget::StaticClass());
		if (TestNotNull(TEXT("Map created"), Map))
		{
			Map->SetCareerSubsystem(Locked.Career);
			Map->FocusStop(SB);
			TestTrue(TEXT("The stop's sessions can start"), Map->CanStartFocused());
			TestFalse(TEXT("Four goals: no RACE"), Map->CanStartFocusedChallenge());
			TestFalse(TEXT("and the subsystem refuses it"), Locked.Career->StartChallenge(SB));
		}
	}

	FShackFixture Fx(ShackSave(Data.GoalsToOpenNext));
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
	Map->FocusStop(SB);
	TestTrue(TEXT("Five goals: RACE shows"), Map->CanStartFocusedChallenge());
	TestEqual(TEXT("labelled with the challenge"), Map->GetChallengeLabel().ToString(), FString(TEXT("RACE  ·  Round Bob")));
	FKiteMenuNavigator& Nav = Map->GetNavigator();
	Nav.Select(Map->GetChallengeItem());
	Nav.HandleKey(EKeys::Enter);
	const FName RaceId = CareerCatalog::ChallengeSessionId(*Stop);
	TestEqual(TEXT("RACE starts it: the challenge is pending"), Fx.Career->GetPendingSessionId(), RaceId);

	Fx.Director = Fx.Career->StartPendingSession(Fx.Pawn);
	if (!TestNotNull(TEXT("The challenge begins on the rider"), Fx.Director))
	{
		return false;
	}
	ACareerSessionDirector* Director = Fx.Director;
	TestTrue(TEXT("as a challenge"), Director->IsChallenge());
	TestTrue(TEXT("on the Round Bob course"), Director->HasCourse() && Director->GetCourseRun().GetCourse().Id == Stop->Challenge.Course);
	const int32 GoalsBefore = CareerRules::GoalsBanked(Fx.Career->GetSave(), SB, Data);
	Fx.Career->ClearCards();

	// The race: out on the start's tack (+Y) upwind, tack onto the lay line, cross upwind of Bob going
	// to -Y (he stays on the right), bear away down his -Y side, gybe below him to +Y, and run home
	// downwind through the beach line.
	const FCareerCourseDef& Course = Director->GetCourseRun().GetCourse();
	const FVector2D Bob = Course.Marks[1].A;
	FShackRider Rider;
	Rider.StartLeg(1.0f, 25.0f);
	int32 Stage = 0;
	FString Track;
	float NextLog = 0.0f;
	RideShackBattery(Fx, [&](float T)
	{
		const FVector2D P = Director->GetCourseRun().GetLastPosition();
		const int32 Next = Director->GetCourseRun().GetMarksPassed();
		if (Stage == 0)
		{
			// Tack when the other tack, at the ground this one makes good, crosses Bob's line 20 m upwind of him.
			const float MadeGood = P.Y > 20.0f ? -P.X / P.Y : 0.4f;
			if (P.Y > 20.0f && -P.X + MadeGood * (P.Y - Bob.Y) >= -Bob.X + 10.0f)
			{
				Stage = 1;
				Rider.StartLeg(-1.0f, 25.0f);
			}
		}
		else if (Stage == 1)
		{
			// Past Bob to his -Y side: bear away down it; level with him and below: gybe.
			if (P.Y < Bob.Y - 5.0f && Rider.Phase == FShackRider::EPhase::Ride)
			{
				Rider.StartLeg(-1.0f, -60.0f);
			}
			if (P.Y < Bob.Y && P.X > Bob.X - 5.0f)
			{
				// A gybe at speed: straight into the kite's crossing, no slowing down.
				Stage = 2;
				Rider.SlowToMS = 0.0f;
				Rider.StartLeg(1.0f, -30.0f);
			}
		}
		else if (Stage == 2)
		{
			// Across below Bob until he is rounded, then home.
			if (Next >= 2)
			{
				Stage = 3;
				Rider.SlowToMS = 5.0f;
			}
		}
		else if (Stage == 3 && Rider.Phase == FShackRider::EPhase::Ride)
		{
			// Downwind inside the beach line's width.
			if (Rider.Side > 0.0f && P.Y > 30.0f)
			{
				Rider.StartLeg(-1.0f, -50.0f);
			}
			else if (Rider.Side < 0.0f && P.Y < -30.0f)
			{
				Rider.StartLeg(1.0f, -50.0f);
			}
			else
			{
				Rider.StartLeg(Rider.Side, -50.0f);
			}
		}
		Rider.Step(Fx.Pawn, ShackFrameSeconds);
		if (T >= NextLog)
		{
			Track += FString::Printf(TEXT("[%.0fs %.0f,%.0f %.1fkn st%d %.0fdeg %s] "), T, P.X, P.Y, KiteUnits::CmSToKnots(Fx.Pawn->GetBoardMovement()->Velocity.Size2D()), Stage, Director->GetCourseRun().GetRoundingDegrees(), *Director->GetCourseLine());
			NextLog += 2.0f;
		}
	});
	const FCareerCourseRun& Run = Director->GetCourseRun();
	AddInfo(FString::Printf(TEXT("Round Bob track (s, m downwind, m across): %s"), *Track));
	AddInfo(FString::Printf(TEXT("Course %.1f s against the stamp's %.0f s; Brock %.0f s; %d turn(s). '%s'"), Run.GetCourseSeconds(),
		Stop->Challenge.Target, Data.FindStopRecord(SB)->Value, Rider.Turns, *Director->GetChallengeLine()));
	TestEqual(TEXT("All three marks"), Run.GetMarksPassed(), Course.Marks.Num());
	TestEqual(TEXT("without a fault"), Run.GetFault(), ECareerCourseFault::None);
	TestEqual(TEXT("The race is over at the beach line"), Director->GetPhase(), ECareerSessionPhase::Finished);
	TestTrue(TEXT("inside the battery: won"), Director->IsChallengeWon());
	const FCareerStopRecord* Record = Fx.Career->GetSave().FindStop(SB);
	TestTrue(TEXT("The pass is stamped"), Record && Record->bStamp);
	TestEqual(TEXT("A challenge banks no goals"), CareerRules::GoalsBanked(Fx.Career->GetSave(), SB, Data), GoalsBefore);
	TestTrue(TEXT("Mags's stamp card is waiting"), Fx.Career->GetCardQueue().GetWaiting().Contains(FName(TEXT("Stamp.ShackBay")))
		|| Fx.Career->IsCardSeen(TEXT("Stamp.ShackBay")) || Fx.Career->GetCardQueue().GetShowing() == FName(TEXT("Stamp.ShackBay")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
