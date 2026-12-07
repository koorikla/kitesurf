#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "BoardMovementComponent.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerCourse.h"
#include "Career/CareerCourseActor.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "Career/CareerTracker.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfUnits.h"
#include "UI/KiteSurfGameInstance.h"
#include "WindComponent.h"

// Courses and the shore (docs/story.md CR7): gates and roundings on synthetic tracks in both
// directions, the jump-over predicate, course time, the drift line and the sand ending a run, and a
// scripted downwind ride through Tradewind Channel's six gates on a pawn under -nullrhi.
namespace CareerCourseTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const float CourseFrameSeconds = 1.0f / 60.0f;

	/** Feeds a run a straight track from From to To in Steps steps, starting at Seconds, 0.1 s apart. */
	float Drive(FCareerCourseRun& Run, const FVector2D& From, const FVector2D& To, int32 Steps, float Seconds)
	{
		for (int32 I = 1; I <= Steps; ++I)
		{
			Seconds += 0.1f;
			Run.AddPosition(FMath::Lerp(From, To, float(I) / Steps), Seconds);
		}
		return Seconds;
	}

	/** Feeds a run a circle round Centre of Radius, from bearing StartDeg through SweepDeg (+ is Unreal's clockwise seen from above). */
	float Circle(FCareerCourseRun& Run, const FVector2D& Centre, float Radius, float StartDeg, float SweepDeg, float Seconds)
	{
		const int32 Steps = FMath::Max(FMath::CeilToInt(FMath::Abs(SweepDeg) / 5.0f), 1);
		for (int32 I = 1; I <= Steps; ++I)
		{
			const float A = FMath::DegreesToRadians(StartDeg + SweepDeg * I / Steps);
			Seconds += 0.1f;
			Run.AddPosition(Centre + Radius * FVector2D(FMath::Cos(A), FMath::Sin(A)), Seconds);
		}
		return Seconds;
	}

	FCareerCourseDef OneMark(const FCareerCourseMark& Mark)
	{
		FCareerCourseDef C;
		C.Id = TEXT("Test.Course");
		C.Marks.Add(Mark);
		return C;
	}

	FCareerGoal CourseGoal(const TCHAR* Id, ECareerGoalType Type, float Target)
	{
		FCareerGoal G;
		G.Id = Id;
		G.Title = FText::FromString(Id);
		G.Type = Type;
		G.Target = Target;
		return G;
	}

	/** A pawn in a throwaway world with a career that never writes to disk; CareerSessionTests' fixture, for a course session. */
	struct FCourseFixture
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UCareerSubsystem* Career = nullptr;
		ACareerSessionDirector* Director = nullptr;

		FCourseFixture()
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
					Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(20.0f), 0.0f, 0.0f);
					Wind->GustStrength = 0.0f;
					Wind->DirectionDriftDeg = 0.0f;
				}
			}
			Career = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
			Career->SetWriteToDisk(false);
			Career->SetTravelEnabled(false);
		}

		~FCourseFixture()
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

		bool Start(const FCareerStopDef& Stop, const FCareerSessionDef& Session)
		{
			Director = ACareerSessionDirector::StartInWorld(World, Stop, Session, Pawn, Career);
			return Director != nullptr;
		}

		void Frame()
		{
			Pawn->Tick(CourseFrameSeconds);
			if (::IsValid(Director))
			{
				Director->UpdateSession(CourseFrameSeconds);
			}
		}
	};

	/**
	 * A rider going downwind: the kite held low on the tack's side and the carve stick left alone, so
	 * the relaxed stance drags the board round onto its broad reach (docs/physics/feel.md), and the bar
	 * sheeted in enough to keep planing: the relaxed reach, about 8 deg below a beam reach at 20 kn.
	 * Bearing away further stalled the board until the kite's downwind drive (UKiteComponent::
	 * DownwindDriveShare, KiteSurf.Feel.DownwindKeepsPlaning) kept a low kite powered 30 to 60 deg below
	 * the beam; CR9 laid the ferry course 30 deg below it, which BelowBeamDeg holds with the carve stick.
	 */
	struct FDownwinder
	{
		float LastClock = 0.0f;
		bool bHasLastClock = false;
		float KiteClockDeg = 60.0f;
		float Edge = 0.0f;
		/** Above 0: the board held this far below a beam reach with the carve stick instead of Edge (the ferry course's deep line, CR9). */
		float BelowBeamDeg = 0.0f;

		void Step(AKiteRiderPawn* Pawn, float Dt)
		{
			const UKiteComponent* Kite = Pawn->GetKite();
			const float Clock = Kite->GetClockDeg();
			const float ClockRate = bHasLastClock && Dt > 0.0f ? (Clock - LastClock) / Dt : 0.0f;
			LastClock = Clock;
			bHasLastClock = true;
			Pawn->SteerKite(FMath::Clamp((KiteClockDeg - Clock - 0.6f * ClockRate) / 30.0f, -0.6f, 0.6f));
			Pawn->SheetKite(0.7f);
			if (BelowBeamDeg > 0.0f)
			{
				// On the start's tack (+Y), downwind is +X: positive carve turns the board back upwind.
				const FVector V = Pawn->GetBoardMovement()->Velocity;
				const float Below = 90.0f - FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
				Pawn->EdgeBoard(FMath::Clamp((Below - BelowBeamDeg) * 0.04f, -0.6f, 0.6f));
			}
			else
			{
				Pawn->EdgeBoard(Edge);
			}
			Pawn->SetTrickInput(false, false, false);
		}
	};
}

using namespace CareerCourseTest;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseGateBothDirections, "KiteSurf.Career.CourseGateCrossingBothDirections", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseGateBothDirections::RunTest(const FString& Parameters)
{
	// A gate 20 m wide across the wind at the start, passed going downwind (+X), and the same line passed going upwind.
	const FVector2D A(0.0f, 10.0f);
	const FVector2D B(0.0f, -10.0f);
	TestTrue(TEXT("Downwind through the middle passes the downwind gate"), CareerCourse::PassesGate(FVector2D(-5, 0), FVector2D(5, 0), A, B));
	TestFalse(TEXT("Upwind through the middle does not"), CareerCourse::PassesGate(FVector2D(5, 0), FVector2D(-5, 0), A, B));
	TestTrue(TEXT("Upwind through the middle passes the upwind gate (B to A)"), CareerCourse::PassesGate(FVector2D(5, 0), FVector2D(-5, 0), B, A));
	TestFalse(TEXT("Downwind does not pass the upwind gate"), CareerCourse::PassesGate(FVector2D(-5, 0), FVector2D(5, 0), B, A));
	TestFalse(TEXT("Downwind outside the buoys (12 m off the middle) does not pass"), CareerCourse::PassesGate(FVector2D(-5, 12), FVector2D(5, 12), A, B));
	TestFalse(TEXT("Downwind outside the other buoy does not pass"), CareerCourse::PassesGate(FVector2D(-5, -12), FVector2D(5, -12), A, B));
	TestTrue(TEXT("A diagonal crossing inside the buoys passes"), CareerCourse::PassesGate(FVector2D(-5, 8), FVector2D(5, -8), A, B));
	TestFalse(TEXT("A step that stays upwind of the line does not pass"), CareerCourse::PassesGate(FVector2D(-5, 0), FVector2D(-1, 0), A, B));

	// On a run: crossing the wrong way first does nothing; then the right way passes and starts the clock.
	FCareerCourseRun Run;
	Run.Begin(OneMark(CareerCourse::MakeGate(A, B)), FVector2D(10, 0), 0.0f);
	float T = Drive(Run, FVector2D(10, 0), FVector2D(-10, 0), 20, 0.0f);
	TestEqual(TEXT("Upwind through a downwind gate passes nothing"), Run.GetMarksPassed(), 0);
	T = Drive(Run, FVector2D(-10, 0), FVector2D(10, 0), 20, T);
	TestEqual(TEXT("Downwind through it then passes it"), Run.GetMarksPassed(), 1);
	TestTrue(TEXT("and finishes the one-gate course"), Run.IsFinished());

	FCareerCourseRun Upwind;
	Upwind.Begin(OneMark(CareerCourse::MakeGate(B, A)), FVector2D(-10, 0), 0.0f);
	T = Drive(Upwind, FVector2D(-10, 0), FVector2D(10, 0), 20, 0.0f);
	TestEqual(TEXT("Downwind through an upwind gate passes nothing"), Upwind.GetMarksPassed(), 0);
	Drive(Upwind, FVector2D(10, 0), FVector2D(-10, 0), 20, T);
	TestEqual(TEXT("Upwind through it passes it"), Upwind.GetMarksPassed(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseRoundingBothSides, "KiteSurf.Career.CourseBuoyRoundingBothSides", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseRoundingBothSides::RunTest(const FString& Parameters)
{
	const FVector2D Buoy(-100.0f, 0.0f);
	for (const ECareerRoundingSide Side : { ECareerRoundingSide::Left, ECareerRoundingSide::Right })
	{
		const bool bLeft = Side == ECareerRoundingSide::Left;
		const TCHAR* Name = bLeft ? TEXT("left") : TEXT("right");
		FCareerCourseMark Mark;
		Mark.Kind = ECareerMarkKind::Rounding;
		Mark.A = Buoy;
		Mark.Side = Side;

		// The sense that keeps the buoy on that side, checked from the track itself: the cross product of
		// the heading and the line to the buoy is positive with the buoy on the right (Unreal's Y is right of X).
		const float Sense = bLeft ? -1.0f : 1.0f;
		{
			const FVector2D P0 = Buoy + 20.0f * FVector2D(FMath::Cos(0.0f), FMath::Sin(0.0f));
			const float A1 = FMath::DegreesToRadians(Sense * 5.0f);
			const FVector2D P1 = Buoy + 20.0f * FVector2D(FMath::Cos(A1), FMath::Sin(A1));
			const float Cross = FVector2D::CrossProduct(P1 - P0, Buoy - P0);
			TestTrue(FString::Printf(TEXT("The %s-rounding track keeps the buoy on the rider's %s"), Name, Name), bLeft ? Cross < 0.0f : Cross > 0.0f);
		}

		FCareerCourseRun Right;
		Right.Begin(OneMark(Mark), FVector2D(0, 0), 0.0f);
		float T = Drive(Right, FVector2D(0, 0), Buoy + FVector2D(20, 0), 40, 0.0f);
		T = Circle(Right, Buoy, 20.0f, 0.0f, Sense * 200.0f, T);
		TestEqual(FString::Printf(TEXT("%s: 200 deg round the buoy is not a rounding yet"), Name), Right.GetMarksPassed(), 0);
		Circle(Right, Buoy, 20.0f, Sense * 200.0f, Sense * 120.0f, T);
		TestEqual(FString::Printf(TEXT("%s: 320 deg round it on the stated side rounds it"), Name), Right.GetMarksPassed(), 1);

		FCareerCourseRun Wrong;
		Wrong.Begin(OneMark(Mark), FVector2D(0, 0), 0.0f);
		T = Drive(Wrong, FVector2D(0, 0), Buoy + FVector2D(20, 0), 40, 0.0f);
		Circle(Wrong, Buoy, 20.0f, 0.0f, -Sense * 360.0f, T);
		TestEqual(FString::Printf(TEXT("%s: a full turn the other way round does not round it"), Name), Wrong.GetMarksPassed(), 0);

		FCareerCourseRun Past;
		Past.Begin(OneMark(Mark), FVector2D(0, Sense * -5.0f), 0.0f);
		Drive(Past, FVector2D(0, Sense * -5.0f), FVector2D(-300, Sense * -5.0f), 300, 0.0f);
		TestEqual(FString::Printf(TEXT("%s: riding straight past 5 m off does not round it"), Name), Past.GetMarksPassed(), 0);

		FCareerCourseRun Far;
		Far.Begin(OneMark(Mark), FVector2D(0, 0), 0.0f);
		T = Drive(Far, FVector2D(0, 0), Buoy + FVector2D(100, 0), 10, 0.0f);
		Circle(Far, Buoy, 100.0f, 0.0f, Sense * 360.0f, T);
		TestEqual(FString::Printf(TEXT("%s: circling 100 m out, beyond the rounding radius, does not round it"), Name), Far.GetMarksPassed(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseJumpOver, "KiteSurf.Career.CourseJumpOverPredicate", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseJumpOver::RunTest(const FString& Parameters)
{
	// A pier 40 m long across the wind.
	const FVector2D A(0.0f, -20.0f);
	const FVector2D B(0.0f, 20.0f);
	TestTrue(TEXT("Take off upwind of it, land downwind: over"), CareerCourse::JumpsOver(FVector2D(-10, 0), FVector2D(15, 3), A, B));
	TestTrue(TEXT("The other way: over"), CareerCourse::JumpsOver(FVector2D(15, 3), FVector2D(-10, 0), A, B));
	TestFalse(TEXT("Both on the same side: not over"), CareerCourse::JumpsOver(FVector2D(-30, 0), FVector2D(-5, 0), A, B));
	TestFalse(TEXT("Round its end (30 m along): not over"), CareerCourse::JumpsOver(FVector2D(-10, 30), FVector2D(15, 30), A, B));
	TestFalse(TEXT("Landing on it: not over"), CareerCourse::JumpsOver(FVector2D(-10, 0), FVector2D(0, 0), A, B));

	FCareerCourseDef Course;
	Course.Id = TEXT("Test.Pier");
	FCareerCourseObstacle& Pier = Course.Obstacles.AddDefaulted_GetRef();
	Pier.Id = TEXT("Pier");
	Pier.A = A;
	Pier.B = B;
	FCareerCourseRun Run;
	Run.Begin(Course, FVector2D(-50, 0), 0.0f);
	Run.AddLandedJump(FVector2D(-10, 0), FVector2D(15, 3));
	Run.AddLandedJump(FVector2D(-30, 0), FVector2D(-5, 0));
	TestEqual(TEXT("The run counts the one jump over"), Run.GetJumpsOver(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseTime, "KiteSurf.Career.CourseTimeRunsFromTheFirstGate", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseTime::RunTest(const FString& Parameters)
{
	FCareerCourseDef Course;
	Course.Id = TEXT("Test.TwoGates");
	Course.Marks.Add(CareerCourse::MakeGate(FVector2D(50, 10), FVector2D(50, -10)));
	Course.Marks.Add(CareerCourse::MakeGate(FVector2D(150, 10), FVector2D(150, -10)));
	FCareerCourseRun Run;
	Run.Begin(Course, FVector2D(0, 0), 100.0f);
	// 10 m/s downwind: the first gate at 5 s, the second at 15 s.
	for (int32 I = 1; I <= 100; ++I)
	{
		if (I == 20)
		{
			TestEqual(TEXT("At 4 s no gate is passed and the course clock has not started"), Run.GetCourseSeconds(), 0.0f);
		}
		if (I == 100)
		{
			break;
		}
		Run.AddPosition(FVector2D(I * 2.0f, 0.0f), 100.0f + I * 0.2f);
		if (I == 40)
		{
			TestEqual(TEXT("At 8 s the first gate is passed"), Run.GetMarksPassed(), 1);
			TestNearlyEqual(TEXT("and the clock has run 3 s since it (s)"), Run.GetCourseSeconds(), 3.0f, 0.21f);
		}
	}
	TestTrue(TEXT("Both gates passed"), Run.IsFinished());
	TestNearlyEqual(TEXT("Course time: from the first gate to the last (s)"), Run.GetCourseSeconds(), 10.0f, 0.21f);

	// The goal tracker reads it: a CourseTime goal is met at or under its target, CourseMarks counts gates.
	FCareerSessionDef Session;
	Session.Id = TEXT("Test.Session");
	Session.Goals.Add(CourseGoal(TEXT("Test.Gates2"), ECareerGoalType::CourseMarks, 2.0f));
	Session.Goals.Add(CourseGoal(TEXT("Test.Under12"), ECareerGoalType::CourseTime, 12.0f));
	Session.Goals.Add(CourseGoal(TEXT("Test.Under8"), ECareerGoalType::CourseTime, 8.0f));
	FCareerData Data;
	FLessonTelemetry Telemetry;
	FCareerGoalTracker Tracker;
	Tracker.Begin(Session, Telemetry, Data);
	FCareerCourseRun Empty;
	Empty.Begin(Course, FVector2D(0, 0), 0.0f);
	Tracker.SetCourse(Empty);
	TestFalse(TEXT("An unfinished course meets no time goal"), Tracker.IsMet(TEXT("Test.Under12")));
	Tracker.SetCourse(Run);
	TestTrue(TEXT("Two gates passed meets Gates 2"), Tracker.IsMet(TEXT("Test.Gates2")));
	TestTrue(TEXT("10 s meets Under 12 s"), Tracker.IsMet(TEXT("Test.Under12")));
	TestFalse(TEXT("10 s does not meet Under 8 s"), Tracker.IsMet(TEXT("Test.Under8")));

	// The ferry: its time over its route, and where it is.
	FCareerCourseDef Ferry;
	Ferry.FerryRoute = { FVector2D(0, 0), FVector2D(300, 0), FVector2D(300, 400) };
	Ferry.FerrySpeedMS = 5.0f;
	FCareerCourseRun FerryRun;
	FerryRun.Begin(Ferry, FVector2D(0, 0), 10.0f);
	TestNearlyEqual(TEXT("The ferry's time is its route over its speed (s)"), FerryRun.GetFerrySeconds(), 140.0f, 0.01f);
	TestNearlyEqual(TEXT("80 s after the start it has gone 400 m"), FerryRun.GetFerryDistanceM(90.0f), 400.0f, 0.01f);
	TestTrue(TEXT("which is 100 m up the second leg"), CareerCourse::PointAlongRoute(Ferry.FerryRoute, 400.0f).Equals(FVector2D(300, 100), 0.01f));
	TestTrue(TEXT("and it stops at the end"), CareerCourse::PointAlongRoute(Ferry.FerryRoute, 5000.0f).Equals(FVector2D(300, 400), 0.01f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseShoreRules, "KiteSurf.Career.CourseShoreRulesEndTheRun", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseShoreRules::RunTest(const FString& Parameters)
{
	FCareerCourseDef Course;
	Course.Id = TEXT("Test.Shore");
	Course.bDriftLine = true;
	Course.DriftLineDownwindM = 60.0f;
	Course.bAgroundEndsRun = true;

	FCareerCourseRun Run;
	Run.Begin(Course, FVector2D(0, 0), 0.0f);
	Drive(Run, FVector2D(0, 0), FVector2D(59, 40), 30, 0.0f);
	TestEqual(TEXT("Downwind but short of the flags: no fault"), Run.GetFault(), ECareerCourseFault::None);
	Drive(Run, FVector2D(59, 40), FVector2D(61, 40), 2, 3.0f);
	TestEqual(TEXT("Over the drift line: the drift line fault"), Run.GetFault(), ECareerCourseFault::DriftLine);
	TestFalse(TEXT("and the course run is over"), Run.IsActive());
	TestFalse(TEXT("with a fault line"), CareerCourse::FaultLine(ECareerCourseFault::DriftLine).IsEmpty());

	FCareerCourseRun Sand;
	Sand.Begin(Course, FVector2D(0, 0), 0.0f);
	Sand.NotifyAground();
	TestEqual(TEXT("Running aground: the sand fault"), Sand.GetFault(), ECareerCourseFault::Aground);

	Course.bAgroundEndsRun = false;
	FCareerCourseRun Lenient;
	Lenient.Begin(Course, FVector2D(0, 0), 0.0f);
	Lenient.NotifyAground();
	TestEqual(TEXT("A course without the shore rule rides on after the sand"), Lenient.GetFault(), ECareerCourseFault::None);
	return true;
}

// docs/story.md CR7 acceptance: the drift line ends a run with its fault line, on a pawn through the session director.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseDriftLineEndsRun, "KiteSurf.Career.CourseDriftLineEndsRunWithFaultLine", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseDriftLineEndsRun::RunTest(const FString& Parameters)
{
	// The session is the test's own, so the career subsystem logs that it is not in the catalogue.
	AddExpectedMessage(TEXT("in the catalogue; ignored"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0, false);
	FCourseFixture Fx;
	const FCareerStopDef* ShackBay = CareerCatalog::Get().FindStop(CareerCatalog::ShackBay);
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid()) || !TestNotNull(TEXT("Shack Bay"), ShackBay))
	{
		return false;
	}
	// Shack Bay's Round Bob course with the flags pulled in to 25 m, ridden downwind: the run is over at the flags.
	FCareerStopDef Stop = *ShackBay;
	Stop.Courses[0].DriftLineDownwindM = 25.0f;
	FCareerSessionDef Session;
	Session.Id = TEXT("Test.RoundBob");
	Session.Title = FText::FromString(TEXT("Round Bob"));
	Session.BatterySeconds = 150.0f;
	Session.Course = Stop.Courses[0].Id;
	Session.Goals.Add(CourseGoal(TEXT("Test.RoundBob.Marks"), ECareerGoalType::CourseMarks, 3.0f));
	Session.Goals.Add(CourseGoal(TEXT("Test.RoundBob.Speed"), ECareerGoalType::PeakSpeed, 60.0f));
	Session.Goals.Add(CourseGoal(TEXT("Test.RoundBob.Upwind"), ECareerGoalType::UpwindNet, 500.0f));
	if (!TestTrue(TEXT("The session starts"), Fx.Start(Stop, Session)))
	{
		return false;
	}
	ACareerSessionDirector* Director = Fx.Director;
	TestTrue(TEXT("The session is on a course"), Director->HasCourse());
	const ACareerCourseActor* Actor = Director->GetCourseActor();
	if (TestNotNull(TEXT("The course is drawn"), Actor))
	{
		TestEqual(TEXT("Two buoys for the start gate, Bob, two for the finish"), Actor->GetNumBuoys(), 5);
		TestTrue(TEXT("and a row of beach flags"), Actor->GetNumFlags() >= 10);
	}
	TestEqual(TEXT("The status line shows the marks"), Director->GetCourseLine(), FString(TEXT("MARK 0/3")));

	FDownwinder Rider;
	float Seconds = 0.0f;
	for (; Seconds < 60.0f && Director->IsRunActive(); Seconds += CourseFrameSeconds)
	{
		Rider.Step(Fx.Pawn, CourseFrameSeconds);
		Fx.Frame();
	}
	const FVector2D At = Director->GetCourseRun().GetLastPosition();
	AddInfo(FString::Printf(TEXT("Run ended after %.1f s at %.1f m downwind, %.1f m across"), Seconds, At.X, At.Y));
	TestEqual(TEXT("The run is over"), Director->GetPhase(), ECareerSessionPhase::Finished);
	TestEqual(TEXT("by the drift line"), Director->GetCourseRun().GetFault(), ECareerCourseFault::DriftLine);
	TestTrue(TEXT("at the flags (m downwind)"), At.X >= 25.0f && At.X < 30.0f);
	const FString Fault = CareerCourse::FaultLine(ECareerCourseFault::DriftLine);
	TestEqual(TEXT("The director has the fault line"), Director->GetFaultLine(), Fault);
	TestEqual(TEXT("and it is the notice"), Director->GetNotice(), Fault);
	TestTrue(FString::Printf(TEXT("The status line says the run is over: '%s'"), *Director->GetStatusLine()),
		Director->GetStatusLine().StartsWith(TEXT("RUN OVER")) && Director->GetStatusLine().Contains(Fault));
	TestTrue(TEXT("long before the battery would have died"), Director->GetBestThree().GetElapsed() < 60.0f && Director->GetBestThree().IsFinished());
	return true;
}

// docs/story.md CR7 acceptance: a scripted downwind ride passes six gates under -nullrhi.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseSixGates, "KiteSurf.Career.CourseScriptedDownwinderPassesSixGates", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseSixGates::RunTest(const FString& Parameters)
{
	// The session is the test's own, so the career subsystem logs that it is not in the catalogue.
	AddExpectedMessage(TEXT("in the catalogue; ignored"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0, false);
	FCourseFixture Fx;
	const FCareerStopDef* Tradewind = CareerCatalog::Get().FindStop(CareerCatalog::TradewindChannel);
	if (!TestTrue(TEXT("Fixture"), Fx.IsValid()) || !TestNotNull(TEXT("Tradewind Channel"), Tradewind))
	{
		return false;
	}
	const FCareerCourseDef* Course = Tradewind->FindCourse(Tradewind->Challenge.Course);
	if (!TestNotNull(TEXT("The ferry challenge names a course of the stop"), Course))
	{
		return false;
	}
	TestEqual(TEXT("Six gates"), Course->NumGates(), 6);
	TestTrue(TEXT("and a ferry"), Course->HasFerry());

	FCareerSessionDef Session;
	Session.Id = TEXT("Test.Downwinder");
	Session.Title = FText::FromString(TEXT("Downwinder"));
	Session.BatterySeconds = 150.0f;
	Session.Course = Course->Id;
	Session.Goals.Add(CourseGoal(TEXT("Test.Downwinder.Gates"), ECareerGoalType::CourseMarks, 6.0f));
	Session.Goals.Add(CourseGoal(TEXT("Test.Downwinder.Time"), ECareerGoalType::CourseTime, 600.0f));
	Session.Goals.Add(CourseGoal(TEXT("Test.Downwinder.Speed"), ECareerGoalType::PeakSpeed, 60.0f));
	if (!TestTrue(TEXT("The session starts"), Fx.Start(*Tradewind, Session)))
	{
		return false;
	}
	ACareerSessionDirector* Director = Fx.Director;
	const ACareerCourseActor* Actor = Director->GetCourseActor();
	if (!TestNotNull(TEXT("The course is drawn"), Actor))
	{
		return false;
	}
	TestEqual(TEXT("Two buoys a gate"), Actor->GetNumBuoys(), 12);
	const FVector Gate1 = Actor->GetMarkBuoyLocation(0, 0);
	TestTrue(TEXT("placed from the data, laid from the rider's start and the wind"),
		Gate1.Equals(CareerCourse::ToWorld(Course->Marks[0].A, Director->GetCourseOrigin(), Director->GetCourseDownwind()), 1.0f));
	const FVector FerryStart = Actor->GetFerryLocation();

	// The course lies on the deep downwind line (CR9): 30 deg below the beam.
	FDownwinder Rider;
	Rider.BelowBeamDeg = 30.0f;
	FString Track;
	float Seconds = 0.0f;
	float NextLog = 0.0f;
	for (; Seconds < 140.0f && !Director->GetCourseRun().IsFinished() && Director->IsRunActive(); Seconds += CourseFrameSeconds)
	{
		Rider.Step(Fx.Pawn, CourseFrameSeconds);
		Fx.Frame();
		if (Seconds >= NextLog)
		{
			const FVector2D P = Director->GetCourseRun().GetLastPosition();
			Track += FString::Printf(TEXT("[%.0fs %.0f,%.0f %s] "), Seconds, P.X, P.Y, *Director->GetCourseLine());
			NextLog += 5.0f;
		}
	}
	AddInfo(FString::Printf(TEXT("Track (s, m downwind, m across): %s"), *Track));
	const FCareerCourseRun& Run = Director->GetCourseRun();
	TestEqual(TEXT("The scripted downwind ride passes all six gates"), Run.GetGatesPassed(), 6);
	TestEqual(TEXT("without a fault"), Run.GetFault(), ECareerCourseFault::None);
	TestTrue(TEXT("The course has a time"), Run.IsFinished() && Run.GetCourseSeconds() > 10.0f);
	AddInfo(FString::Printf(TEXT("Course time %.1f s; the ferry's %.1f s"), Run.GetCourseSeconds(), Run.GetFerrySeconds()));
	// The goal tracker meets them (the subsystem banks only catalogue goals, and this session is the test's own).
	TestTrue(TEXT("The gates goal is met"), Director->GetTracker().IsMet(TEXT("Test.Downwinder.Gates")));
	TestTrue(TEXT("and the time goal"), Director->GetTracker().IsMet(TEXT("Test.Downwinder.Time")));
	TestTrue(TEXT("The status line shows the course time"), Director->GetStatusLine().Contains(TEXT("COURSE ")));
	TestTrue(TEXT("The ferry has moved down the course"), FVector::Dist2D(Actor->GetFerryLocation(), FerryStart) > KiteUnits::MToCm(50.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCourseData, "KiteSurf.Career.CourseDataIsSound", CareerCourseTest::Flags)

bool FKiteSurfCareerCourseData::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	TestEqual(TEXT("The catalogue validates, courses included"), CareerCatalog::Validate(Data).Num(), 0);
	const FCareerStopDef* ShackBay = Data.FindStop(CareerCatalog::ShackBay);
	const FCareerCourseDef* RoundBob = ShackBay ? ShackBay->FindCourse(ShackBay->Challenge.Course) : nullptr;
	if (TestNotNull(TEXT("Round Bob is a course of Shack Bay's challenge"), RoundBob))
	{
		TestTrue(TEXT("with Bob, a named buoy to round"), RoundBob->Marks.ContainsByPredicate([](const FCareerCourseMark& M) { return M.Kind == ECareerMarkKind::Rounding && M.bNamedBuoy; }));
		TestTrue(TEXT("the drift line and the shore rule"), RoundBob->bDriftLine && RoundBob->bAgroundEndsRun);
	}
	// A broken reference is caught.
	FCareerData Broken = Data;
	Broken.Stops[0].Challenge.Course = TEXT("NoSuchCourse");
	TestTrue(TEXT("A challenge naming a missing course is a problem"), CareerCatalog::Validate(Broken).Num() > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
