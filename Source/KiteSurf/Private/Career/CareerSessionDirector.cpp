#include "Career/CareerSessionDirector.h"

#include "BoardMovementComponent.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerCourseActor.h"
#include "Career/CareerSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfGameMode.h"
#include "KiteSurfSpot.h"
#include "KiteSurfUnits.h"
#include "School/LessonDirector.h"
#include "Tricks/FreestyleHeatSubsystem.h"
#include "Tricks/TrickSessionSubsystem.h"
#include "Tricks/TrickTrackerComponent.h"
#include "WindComponent.h"

// Named, not anonymous, so a unity build cannot merge these helpers with another file's.
namespace CareerSessionDirectorPrivate
{
	/** Fixed steps per telemetry sample: 240 Hz / 4 = 60 Hz, as the lesson director samples. */
	constexpr int32 StepsPerSample = 4;

	FString Clock(float SecondsLeft)
	{
		const int32 Whole = FMath::Max(FMath::CeilToInt(SecondsLeft - KINDA_SMALL_NUMBER), 0);
		return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
	}
}

ACareerSessionDirector::ACareerSessionDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// After the pawn, which steps the ride in its own (pre-physics) tick; BeginSession also makes the
	// pawn a prerequisite. Not while paused: the battery stands still with the ride.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	PrimaryActorTick.bTickEvenWhenPaused = false;
	SetCanBeDamaged(false);
}

void ACareerSessionDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateSession(DeltaSeconds);
}

void ACareerSessionDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Destroyed on purpose (ExitToFreeRide, a new session in StartInWorld): give the run up and put
	// the rider's free-ride gear back. A level change or quit takes the rider with it, so only the
	// run is closed.
	if (Phase != ECareerSessionPhase::Idle)
	{
		AbandonRun();
		if (EndPlayReason == EEndPlayReason::Destroyed)
		{
			RestoreSnapshot();
		}
		Phase = ECareerSessionPhase::Idle;
	}
	if (ACareerCourseActor* Actor = CourseActor.Get())
	{
		Actor->Destroy();
	}
	CourseActor.Reset();
	Super::EndPlay(EndPlayReason);
}

bool ACareerSessionDirector::BeginSessionById(FName StopId, FName SessionId, APawn* Pawn)
{
	const FCareerData& Data = CareerCatalog::Get();
	const FCareerStopDef* StopDef = nullptr;
	const FCareerSessionDef* SessionDef = Data.FindSession(SessionId, &StopDef);
	return SessionDef && StopDef && StopDef->Id == StopId && BeginSession(*StopDef, *SessionDef, Pawn);
}

bool ACareerSessionDirector::BeginSession(const FCareerStopDef& InStop, const FCareerSessionDef& InSession, APawn* Pawn)
{
	AKiteRiderPawn* NewRider = Cast<AKiteRiderPawn>(Pawn);
	if (!NewRider || !NewRider->GetBoardMovement() || !NewRider->GetKite() || InSession.Goals.Num() == 0)
	{
		UE_LOG(LogKiteCareer, Warning, TEXT("Session %s: cannot begin (no kite rider, or the session has no goals)"), *InSession.Id.ToString());
		return false;
	}
	// Copies first: the arguments may be this director's own Stop and Session (Retry).
	const FCareerStopDef NewStop = InStop;
	const FCareerSessionDef NewSession = InSession;

	AbandonRun();
	if (Rider.Get() != NewRider)
	{
		RestoreSnapshot();
		Snapshot.bValid = false;
		if (AKiteRiderPawn* OldRider = Rider.Get())
		{
			RemoveTickPrerequisiteActor(OldRider);
		}
	}
	Rider = NewRider;
	if (!Snapshot.bValid)
	{
		TakeSnapshot();
	}
	Stop = NewStop;
	Session = NewSession;

	ApplySetup();
	AddTickPrerequisiteActor(NewRider);
	SetActorTickEnabled(true);
	StartRun();
	return true;
}

void ACareerSessionDirector::TakeSnapshot()
{
	const AKiteRiderPawn* P = Rider.Get();
	if (!P)
	{
		return;
	}
	Snapshot = FFreeRideSnapshot();
	if (const UWindComponent* Wind = P->GetWind())
	{
		Snapshot.BaseWind = Wind->BaseWind;
	}
	if (const UKiteComponent* Kite = P->GetKite())
	{
		Snapshot.KiteModel = Kite->GetKiteModel();
		Snapshot.KiteSizeM2 = Kite->AreaM2;
	}
	if (const UBoardMovementComponent* Board = P->GetBoardMovement())
	{
		Snapshot.BoardSize = Board->GetBoardSize();
	}
	Snapshot.bValid = true;
}

void ACareerSessionDirector::RestoreSnapshot()
{
	AKiteRiderPawn* P = Rider.Get();
	if (!P || !Snapshot.bValid)
	{
		return;
	}
	if (UWindComponent* Wind = P->GetWind())
	{
		Wind->BaseWind = Snapshot.BaseWind;
	}
	if (UKiteComponent* Kite = P->GetKite())
	{
		Kite->SetKiteModel(Snapshot.KiteModel);
		Kite->SetKiteSize(Snapshot.KiteSizeM2);
	}
	if (UBoardMovementComponent* Board = P->GetBoardMovement())
	{
		Board->SetBoardSize(Snapshot.BoardSize);
	}
}

void ACareerSessionDirector::ApplySetup()
{
	AKiteRiderPawn* P = Rider.Get();
	UBoardMovementComponent* Board = P ? P->GetBoardMovement() : nullptr;
	UKiteComponent* Kite = P ? P->GetKite() : nullptr;
	if (!Board || !Kite)
	{
		return;
	}
	// The rider starts riding, at planing speed, on the default tack: no water start (docs/story.md section 3).
	const float StartKnots = FMath::Max(StartSpeedKnots, 0.0f);
	Board->ResetToTack(StartKnots);
	AKiteSurfGameMode::InitializePlayerRide(P, KiteUnits::KnotsToCmS(StartKnots), 1.0f);

	const FCareerLoadout& Loadout = Stop.Loadout;
	if (UWindComponent* Wind = P->GetWind())
	{
		const FVector Direction = Wind->BaseWind.IsNearlyZero() ? FVector::ForwardVector : Wind->BaseWind.GetSafeNormal();
		Wind->BaseWind = Direction * KiteUnits::KnotsToCmS(Loadout.WindKnots);
	}
	Kite->SetKiteModel(Loadout.Kite);
	Kite->SetKiteSize(Loadout.KiteSizeM2 > 0.0f ? Loadout.KiteSizeM2 : UKiteComponent::RecommendKiteSizeM2(Loadout.WindKnots));
	Board->SetBoardSize(Loadout.Board);
}

void ACareerSessionDirector::StartRun()
{
	const AKiteRiderPawn* P = Rider.Get();
	const UKiteComponent* Kite = P ? P->GetKite() : nullptr;
	if (!Kite)
	{
		return;
	}
	Telemetry.Reset();
	NextSampleTime = -UE_BIG_NUMBER;
	const UTrickTrackerComponent* Tricks = P->GetTrickTracker();
	SeenJumpRecords = Tricks ? Tricks->GetJumpRecordCount() : 0;
	SeenLoopRecords = Kite->GetLoopRecordCount();
	CompletedLoops = 0;
	BankedThisRun.Reset();

	LastClockSeconds = BoardTime();
	BestThree.Start(FMath::Max(Session.BatterySeconds, 1.0f), LastClockSeconds);
	Phase = ECareerSessionPhase::Running;
	SampleTelemetry();
	Tracker.Begin(Session, Telemetry);
	FaultLine.Reset();
	ChallengeLine.Reset();
	bChallengeWon = false;
	BeginCourse();
	Tracker.TakeNewlyMet();

	++RunSerial;
	bNewBest = false;
	FollowersAtStart = 0;
	PreviousBest = 0.0f;
	bHadPreviousBest = false;
	if (UCareerSubsystem* Career = GetCareer())
	{
		Career->VisitStop(Stop.Id);
		// What the results card measures the run against (CR3).
		FollowersAtStart = Career->GetFollowers();
		const FCareerStopRecord* StopRecord = Career->GetSave().FindStop(Stop.Id);
		const FCareerSessionRecord* Run = StopRecord ? StopRecord->FindSession(Session.Id) : nullptr;
		PreviousBest = Run ? Run->BestScore : 0.0f;
		bHadPreviousBest = Run && Run->BestScore > 0.0f;
		Career->NotifySessionStarted(Stop.Id, Session.Id);
	}
	UE_LOG(LogKiteCareer, Display, TEXT("Session %s at %s: begin. Battery %.0f s, wind %.0f kn, kite %s %.0f m2, board %s, %d of %d goals banked"),
		*Session.Id.ToString(), *Stop.Id.ToString(), BestThree.GetDuration(), Stop.Loadout.WindKnots,
		*UEnum::GetValueAsString(Kite->GetKiteModel()), Kite->AreaM2,
		*UEnum::GetValueAsString(P->GetBoardMovement()->GetBoardSize()), GetGoalsBanked(), Session.Goals.Num());
	PostNotice(FString::Printf(TEXT("%s: %s"), *Stop.Title.ToString(), *Session.Title.ToString()));
}

float ACareerSessionDirector::BoardTime() const
{
	const AKiteRiderPawn* P = Rider.Get();
	const UBoardMovementComponent* Board = P ? P->GetBoardMovement() : nullptr;
	return Board ? Board->GetSimTimeSeconds() : LastClockSeconds;
}

bool ACareerSessionDirector::SampleTelemetry()
{
	const AKiteRiderPawn* P = Rider.Get();
	if (!P || !P->GetKite() || !P->GetBoardMovement())
	{
		return false;
	}
	const float Step = FMath::Max(P->SimStepSeconds, KINDA_SMALL_NUMBER);
	const float Interval = CareerSessionDirectorPrivate::StepsPerSample * Step;
	const float Now = BoardTime();
	if (Now < NextSampleTime - 1.5f * Step)
	{
		return false;
	}
	if (!Telemetry.Add(ALessonDirector::SampleRider(P, CompletedLoops)))
	{
		return false;
	}
	NextSampleTime = FMath::Max(NextSampleTime + Interval, Now + 0.5f * Interval);
	return true;
}

void ACareerSessionDirector::FeedLoops()
{
	const AKiteRiderPawn* P = Rider.Get();
	const UKiteComponent* Kite = P ? P->GetKite() : nullptr;
	if (!Kite)
	{
		return;
	}
	const int32 Total = Kite->GetLoopRecordCount();
	if (Total < SeenLoopRecords)
	{
		SeenLoopRecords = Total;
	}
	if (Total == SeenLoopRecords)
	{
		return;
	}
	// A loop that ends with the rider on the water and no jump on was flown on the water; loops in
	// the air come to the tracker inside their jump's record.
	const UBoardMovementComponent* Board = P->GetBoardMovement();
	const UTrickTrackerComponent* Tricks = P->GetTrickTracker();
	const bool bOnWater = Board && Board->GetBoardState() != EBoardState::Airborne && !(Tricks && Tricks->IsJumpInProgress());
	const TArray<FKiteLoopRecord>& Records = Kite->GetLoopRecords();
	const int32 NewRecords = FMath::Min(Total - SeenLoopRecords, Records.Num());
	for (int32 I = Records.Num() - NewRecords; I < Records.Num(); ++I)
	{
		CompletedLoops += Records[I].bCompleted ? 1 : 0;
		if (bOnWater)
		{
			Tracker.AddWaterLoop(Records[I]);
		}
	}
	SeenLoopRecords = Total;
}

void ACareerSessionDirector::FeedJumps()
{
	const AKiteRiderPawn* P = Rider.Get();
	const UTrickTrackerComponent* Tricks = P ? P->GetTrickTracker() : nullptr;
	if (!Tricks)
	{
		return;
	}
	// New records since the last update, oldest first. A cleared tracker restarts the count.
	const int32 Count = Tricks->GetJumpRecordCount();
	if (Count < SeenJumpRecords)
	{
		SeenJumpRecords = Count;
	}
	const TArray<FJumpRecord>& Records = Tricks->GetJumpRecords();
	const int32 NewRecords = FMath::Min(Count - SeenJumpRecords, Records.Num());
	for (int32 I = Records.Num() - NewRecords; I < Records.Num(); ++I)
	{
		const FJumpRecord& Record = Records[I];
		// Only jumps of this battery: off the water at or after the start and before the end.
		if (!BestThree.TookOffInWindow(Record))
		{
			continue;
		}
		if (BestThree.AddJump(Record))
		{
			const FJumpRecord& Taken = BestThree.GetJumps().Last();
			UE_LOG(LogKiteCareer, Log, TEXT("Session %s: %s %.1f m, %.1f pts (x%.2f), total %.1f"), *Session.Id.ToString(), *Taken.TrickName,
				KiteUnits::CmToM(Taken.ApexHeightCm), FBestThreeSession::Paid(Taken), Taken.RepeatFactor, BestThree.GetTotal());
		}
		if (bHasCourse && Record.Outcome != EJumpOutcome::Crashed)
		{
			CourseRun.AddLandedJump(CareerCourse::ToCourse(Record.TakeoffLocation, CourseOrigin, CourseDownwind),
				CareerCourse::ToCourse(Record.LandingLocation, CourseOrigin, CourseDownwind));
		}
		Tracker.AddJump(Record, Telemetry);
		if (Record.Grade == ELandingGrade::Crash)
		{
			if (UCareerSubsystem* Career = GetCareer())
			{
				Career->NotifyCrash(Stop.Id);
			}
		}
	}
	SeenJumpRecords = Count;
}

void ACareerSessionDirector::BankNewlyMet()
{
	const TArray<FName> Met = Tracker.TakeNewlyMet();
	if (Met.Num() == 0)
	{
		return;
	}
	if (Session.bChallenge)
	{
		// A challenge's goals are its race card: met, never banked (they are not the catalogue's).
		for (const FName GoalId : Met)
		{
			UE_LOG(LogKiteCareer, Display, TEXT("Challenge %s: %s met at %.1f s"), *Session.Id.ToString(), *GoalId.ToString(), BestThree.GetElapsed());
		}
		return;
	}
	UCareerSubsystem* Career = GetCareer();
	for (const FName GoalId : Met)
	{
		const FCareerGoal* Goal = Session.Goals.FindByPredicate([GoalId](const FCareerGoal& G) { return G.Id == GoalId; });
		const bool bBanked = Career && Career->BankGoal(GoalId);
		UE_LOG(LogKiteCareer, Display, TEXT("Session %s: goal %s met at %.1f s%s"), *Session.Id.ToString(), *GoalId.ToString(), BestThree.GetElapsed(),
			bBanked ? TEXT(", banked") : (Career ? TEXT(" (banked before)") : TEXT(" (no career to bank it in)")));
		if (bBanked)
		{
			BankedThisRun.Add(GoalId);
			if (Goal)
			{
				PostNotice(FString::Printf(TEXT("%s: %s"), *TierLabel(Goal->Tier), *Goal->Title.ToString()));
			}
		}
	}
}

void ACareerSessionDirector::UpdateSession(float DeltaSeconds)
{
	if (Phase == ECareerSessionPhase::Idle)
	{
		return;
	}
	if (!Rider.IsValid())
	{
		UE_LOG(LogKiteCareer, Warning, TEXT("Session %s: the rider is gone; session ended"), *Session.Id.ToString());
		AbandonRun();
		Phase = ECareerSessionPhase::Idle;
		return;
	}
	const UWorld* World = GetWorld();
	if (World && World->IsPaused())
	{
		return;
	}
	// The battery is the board's simulation time: a frame in which the ride did not step moves nothing.
	const float Clock = BoardTime();
	const float Delta = FMath::Max(Clock - LastClockSeconds, 0.0f);
	LastClockSeconds = Clock;

	if (Phase == ECareerSessionPhase::Finished)
	{
		BestThree.Tick(Delta);
		return;
	}

	const bool bNewSample = SampleTelemetry();
	FeedLoops();
	FeedJumps();
	const UTrickTrackerComponent* Tricks = Rider->GetTrickTracker();
	const FJumpRecord* JumpInAir = (Tricks && Tricks->IsJumpInProgress()) ? &Tricks->GetLiveJump() : nullptr;
	BestThree.Tick(Delta, JumpInAir);
	Tracker.SetSessionScore(BestThree.GetTotal());
	if (bNewSample)
	{
		Tracker.Update(Telemetry);
	}
	const bool bFault = UpdateCourse();
	BankNewlyMet();

	if (bFault)
	{
		EndRunOnFault();
	}
	else if (Session.bChallenge && bHasCourse && CourseRun.IsFinished())
	{
		FinishChallenge();
	}
	else if (BestThree.IsFinished())
	{
		FinishRun();
	}
	else
	{
		Phase = BestThree.GetPhase() == EBestThreePhase::Overtime ? ECareerSessionPhase::Overtime : ECareerSessionPhase::Running;
	}
}

void ACareerSessionDirector::FinishRun()
{
	const float Total = BestThree.GetTotal();
	Phase = ECareerSessionPhase::Finished;
	bNewBest = false;
	if (Session.bChallenge)
	{
		ChallengeLine = FString::Printf(TEXT("Out of battery. %s: not this time."), *Session.Title.ToString());
		UE_LOG(LogKiteCareer, Display, TEXT("Challenge %s: battery dead before the finish, %s"), *Session.Id.ToString(), *GetCourseLine());
		PostNotice(ChallengeLine);
		return;
	}
	if (UCareerSubsystem* Career = GetCareer())
	{
		bNewBest = Career->RecordRun(Session.Id, Total);
	}
	UE_LOG(LogKiteCareer, Display, TEXT("Session %s: battery dead. Score %.1f%s, %d goal(s) banked this run, %d of %d banked"),
		*Session.Id.ToString(), Total, bNewBest ? TEXT(" (new best)") : TEXT(""), BankedThisRun.Num(), GetGoalsBanked(), Session.Goals.Num());
	PostNotice(FString::Printf(TEXT("BATTERY DEAD: %.1f pts, goals %d/%d"), Total, GetGoalsBanked(), Session.Goals.Num()));
}

void ACareerSessionDirector::BeginCourse()
{
	const AKiteRiderPawn* P = Rider.Get();
	const FCareerCourseDef* Course = Stop.FindCourse(Session.Course);
	bHasCourse = Course && P;
	if (!bHasCourse)
	{
		CourseRun = FCareerCourseRun();
		if (ACareerCourseActor* Actor = CourseActor.Get())
		{
			Actor->Destroy();
		}
		CourseActor.Reset();
		return;
	}
	// Laid from the rider's start and the wind, as the spot lays out its islands.
	CourseOrigin = P->GetActorLocation();
	const UWindComponent* Wind = P->GetWind();
	CourseDownwind = Wind && !Wind->BaseWind.IsNearlyZero() ? Wind->BaseWind.GetSafeNormal2D() : FVector::ForwardVector;
	CourseRun.Begin(*Course, CareerCourse::ToCourse(CourseOrigin, CourseOrigin, CourseDownwind), BoardTime());

	Spot.Reset();
	SeenAgroundCount = 0;
	if (UWorld* World = GetWorld())
	{
		TActorIterator<AKiteSurfSpot> It(World);
		if (It)
		{
			Spot = *It;
			SeenAgroundCount = It->GetAgroundCount();
		}
		ACareerCourseActor* Actor = CourseActor.Get();
		if (!Actor)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Actor = World->SpawnActor<ACareerCourseActor>(ACareerCourseActor::StaticClass(), FTransform(CourseOrigin), Params);
			CourseActor = Actor;
		}
		if (Actor)
		{
			// The water's rest height: the ride's flat water is Z = 0 (the waves move round it).
			Actor->Build(*Course, CourseOrigin, CourseDownwind, 0.0f);
		}
	}
	UE_LOG(LogKiteCareer, Display, TEXT("Session %s: course %s, %d mark(s)%s%s"), *Session.Id.ToString(), *Course->Id.ToString(), Course->Marks.Num(),
		Course->bDriftLine ? *FString::Printf(TEXT(", drift line %.0f m downwind"), Course->DriftLineDownwindM) : TEXT(""),
		Course->HasFerry() ? *FString::Printf(TEXT(", ferry %.0f s"), CourseRun.GetFerrySeconds()) : TEXT(""));
}

bool ACareerSessionDirector::UpdateCourse()
{
	const AKiteRiderPawn* P = Rider.Get();
	if (!bHasCourse || !P || !CourseRun.IsActive())
	{
		return false;
	}
	const int32 MarksBefore = CourseRun.GetMarksPassed();
	const float Now = BoardTime();
	CourseRun.AddPosition(CareerCourse::ToCourse(P->GetActorLocation(), CourseOrigin, CourseDownwind), Now);
	if (const AKiteSurfSpot* S = Spot.Get())
	{
		if (S->GetAgroundCount() > SeenAgroundCount)
		{
			SeenAgroundCount = S->GetAgroundCount();
			CourseRun.NotifyAground();
		}
	}
	Tracker.SetCourse(CourseRun);
	if (ACareerCourseActor* Actor = CourseActor.Get())
	{
		Actor->SetNextMark(CourseRun.GetMarksPassed());
		Actor->SetFerryDistance(CourseRun.GetFerryDistanceM(Now));
	}
	if (CourseRun.GetMarksPassed() > MarksBefore)
	{
		UE_LOG(LogKiteCareer, Display, TEXT("Session %s: %s"), *Session.Id.ToString(), *GetCourseLine());
		if (CourseRun.IsFinished())
		{
			PostNotice(GetCourseLine());
		}
	}
	return CourseRun.GetFault() != ECareerCourseFault::None;
}

void ACareerSessionDirector::EndRunOnFault()
{
	FaultLine = CareerCourse::FaultLine(CourseRun.GetFault());
	const float Total = BestThree.GetTotal();
	BestThree.EndNow();
	Phase = ECareerSessionPhase::Finished;
	bNewBest = false;
	UCareerSubsystem* Career = GetCareer();
	if (Career && !Session.bChallenge)
	{
		bNewBest = Career->RecordRun(Session.Id, Total);
	}
	UE_LOG(LogKiteCareer, Display, TEXT("Session %s: %s Score %.1f, %d goal(s) banked this run"), *Session.Id.ToString(), *FaultLine, Total, BankedThisRun.Num());
	PostNotice(FaultLine);
}

void ACareerSessionDirector::FinishChallenge()
{
	const float Seconds = CourseRun.GetCourseSeconds();
	const FCareerChallengeDef& Challenge = Stop.Challenge;
	bChallengeWon = Challenge.bLowerIsBetter ? Seconds <= Challenge.Target : Seconds >= Challenge.Target;
	BestThree.EndNow();
	Phase = ECareerSessionPhase::Finished;
	bNewBest = false;
	if (UCareerSubsystem* Career = GetCareer())
	{
		bNewBest = Career->RecordChallenge(Stop.Id, Seconds);
	}
	const FString Time = CareerSessionDirectorPrivate::Clock(Seconds);
	const FString Mark = CareerSessionDirectorPrivate::Clock(Challenge.Target);
	ChallengeLine = bChallengeWon
		? FString::Printf(TEXT("STAMP! %s in %s, inside %s."), *Challenge.Title.ToString(), *Time, *Mark)
		: FString::Printf(TEXT("%s, the mark is %s. Go again."), *Time, *Mark);
	UE_LOG(LogKiteCareer, Display, TEXT("Challenge %s at %s: course %.1f s against %.1f s, %s"), *Session.Id.ToString(), *Stop.Id.ToString(), Seconds, Challenge.Target,
		bChallengeWon ? TEXT("won") : TEXT("lost"));
	PostNotice(ChallengeLine);
}

FString ACareerSessionDirector::GetCourseLine() const
{
	if (!HasCourse() || CourseRun.GetNumMarks() == 0)
	{
		return FString();
	}
	if (CourseRun.IsFinished())
	{
		const float T = CourseRun.GetCourseSeconds();
		return FString::Printf(TEXT("COURSE %d:%04.1f"), FMath::FloorToInt(T / 60.0f), FMath::Fmod(T, 60.0f));
	}
	const FCareerCourseDef& Course = CourseRun.GetCourse();
	const int32 Gates = Course.NumGates();
	if (Gates == Course.Marks.Num())
	{
		return FString::Printf(TEXT("GATE %d/%d"), CourseRun.GetGatesPassed(), Gates);
	}
	return FString::Printf(TEXT("MARK %d/%d"), CourseRun.GetMarksPassed(), Course.Marks.Num());
}

void ACareerSessionDirector::AbandonRun()
{
	if (!IsRunActive())
	{
		return;
	}
	// Banked goals were banked the moment they were met: nothing to undo. The run counts as an
	// attempt that scored nothing (a challenge keeps no runs).
	UCareerSubsystem* Career = GetCareer();
	if (Career && !Session.bChallenge)
	{
		Career->RecordRun(Session.Id, 0.0f);
	}
	UE_LOG(LogKiteCareer, Display, TEXT("Session %s: run given up at %.1f s, %d goal(s) banked in it"), *Session.Id.ToString(), BestThree.GetElapsed(), BankedThisRun.Num());
	Phase = ECareerSessionPhase::Finished;
}

bool ACareerSessionDirector::Retry()
{
	if (Phase == ECareerSessionPhase::Idle || !Rider.IsValid())
	{
		return false;
	}
	UE_LOG(LogKiteCareer, Display, TEXT("Session %s: retry"), *Session.Id.ToString());
	return BeginSession(Stop, Session, Rider.Get());
}

bool ACareerSessionDirector::RestartWithBattery(float Seconds)
{
	if (Phase == ECareerSessionPhase::Idle || !Rider.IsValid())
	{
		return false;
	}
	FCareerSessionDef Short = Session;
	Short.BatterySeconds = FMath::Max(Seconds, 1.0f);
	return BeginSession(Stop, Short, Rider.Get());
}

void ACareerSessionDirector::ExitToFreeRide()
{
	if (Phase != ECareerSessionPhase::Idle)
	{
		UE_LOG(LogKiteCareer, Display, TEXT("Session %s: exit to free ride"), *Session.Id.ToString());
		AbandonRun();
		RestoreSnapshot();
		Phase = ECareerSessionPhase::Idle;
	}
	Snapshot.bValid = false;
	Destroy();
}

UCareerSubsystem* ACareerSessionDirector::GetCareer() const
{
	if (CareerOverride)
	{
		return CareerOverride.Get();
	}
	const UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr;
}

int32 ACareerSessionDirector::GetGoalsBanked() const
{
	const UCareerSubsystem* Career = GetCareer();
	int32 Num = 0;
	if (Career && IsSessionOn())
	{
		for (const FCareerGoal& Goal : Session.Goals)
		{
			Num += Career->IsGoalBanked(Goal.Id) ? 1 : 0;
		}
	}
	return Num;
}

FString ACareerSessionDirector::TierLabel(ECareerTier Tier)
{
	switch (Tier)
	{
	case ECareerTier::Solid: return TEXT("SOLID");
	case ECareerTier::Sick:  return TEXT("SICK");
	default:                 return TEXT("WARM-UP");
	}
}

FString ACareerSessionDirector::GetStatusLine() const
{
	if (Phase == ECareerSessionPhase::Idle)
	{
		return FString();
	}
	const FString Goals = FString::Printf(TEXT("goals %d/%d"), GetGoalsBanked(), Session.Goals.Num());
	if (Session.bChallenge)
	{
		if (Phase == ECareerSessionPhase::Finished)
		{
			return BestThree.IsFinished() && BestThree.GetSecondsSinceFinished() < ResultsShowSeconds ? ChallengeLine : FString();
		}
		FString Line = FString::Printf(TEXT("%s  %s  %s"), *Session.Title.ToString().ToUpper(), *CareerSessionDirectorPrivate::Clock(BestThree.GetTimeLeft()), *GetCourseLine());
		if (bHasCourse && CourseRun.GetCourse().HasFerry())
		{
			Line += FString::Printf(TEXT("  FERRY %s"), *CareerSessionDirectorPrivate::Clock(CourseRun.GetFerrySeconds()));
		}
		return Line;
	}
	if (Phase == ECareerSessionPhase::Finished)
	{
		if (!BestThree.IsFinished() || BestThree.GetSecondsSinceFinished() >= ResultsShowSeconds)
		{
			return FString();
		}
		return FaultLine.IsEmpty()
			? FString::Printf(TEXT("BATTERY DEAD  %.1f pts  %s"), BestThree.GetTotal(), *Goals)
			: FString::Printf(TEXT("RUN OVER  %.1f pts  %s  %s"), BestThree.GetTotal(), *Goals, *FaultLine);
	}
	const int32 SessionNumber = Stop.Sessions.IndexOfByPredicate([this](const FCareerSessionDef& S) { return S.Id == Session.Id; }) + 1;
	FString Line = FString::Printf(TEXT("%s %d  %s"), *Stop.Title.ToString().ToUpper(), FMath::Max(SessionNumber, 1), *CareerSessionDirectorPrivate::Clock(BestThree.GetTimeLeft()));
	if (Phase == ECareerSessionPhase::Overtime)
	{
		Line += TEXT("  OVERTIME");
	}
	const FString CourseLine = GetCourseLine();
	if (!CourseLine.IsEmpty())
	{
		Line += TEXT("  ") + CourseLine;
	}
	return Line + FString::Printf(TEXT("  %.1f pts  %s"), BestThree.GetTotal(), *Goals);
}

void ACareerSessionDirector::PostNotice(const FString& Text)
{
	Notice = Text;
	++NoticeSerial;
}

ACareerSessionDirector* ACareerSessionDirector::FindInWorld(const UWorld* World)
{
	if (World)
	{
		for (TActorIterator<ACareerSessionDirector> It(World); It; ++It)
		{
			if (It->IsSessionOn())
			{
				return *It;
			}
		}
	}
	return nullptr;
}

bool ACareerSessionDirector::IsRunActiveInWorld(const UWorld* World)
{
	if (World)
	{
		for (TActorIterator<ACareerSessionDirector> It(World); It; ++It)
		{
			if (It->IsRunActive())
			{
				return true;
			}
		}
	}
	return false;
}

void ACareerSessionDirector::EndAllInWorld(UWorld* World)
{
	if (!World)
	{
		return;
	}
	TArray<ACareerSessionDirector*> Existing;
	for (TActorIterator<ACareerSessionDirector> It(World); It; ++It)
	{
		Existing.Add(*It);
	}
	for (ACareerSessionDirector* Old : Existing)
	{
		Old->ExitToFreeRide();
	}
}

ACareerSessionDirector* ACareerSessionDirector::StartInWorld(UWorld* World, const FCareerStopDef& InStop, const FCareerSessionDef& InSession,
	APawn* Pawn, UCareerSubsystem* Career)
{
	if (!World)
	{
		return nullptr;
	}
	if (!Pawn)
	{
		const APlayerController* PC = World->GetFirstPlayerController();
		Pawn = PC ? PC->GetPawn() : nullptr;
	}
	if (!Cast<AKiteRiderPawn>(Pawn))
	{
		UE_LOG(LogKiteCareer, Warning, TEXT("Session %s: no kite rider in %s to run it on"), *InSession.Id.ToString(), *World->GetName());
		return nullptr;
	}
	// Copies first: the arguments may belong to a director about to be destroyed.
	const FCareerStopDef NewStop = InStop;
	const FCareerSessionDef NewSession = InSession;

	// One mode at a time: whatever else runs here ends first, and puts the rider's gear back.
	EndAllInWorld(World);
	TArray<ALessonDirector*> Lessons;
	for (TActorIterator<ALessonDirector> It(World); It; ++It)
	{
		Lessons.Add(*It);
	}
	for (ALessonDirector* Lesson : Lessons)
	{
		Lesson->ExitToFreeRide();
	}
	if (UTrickSessionSubsystem* Sessions = World->GetSubsystem<UTrickSessionSubsystem>())
	{
		Sessions->CancelSession();
	}
	if (UFreestyleHeatSubsystem* Heats = World->GetSubsystem<UFreestyleHeatSubsystem>())
	{
		if (Heats->IsHeatActive())
		{
			Heats->CancelHeat(TEXT("Freestyle heat cancelled"));
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACareerSessionDirector* Director = World->SpawnActor<ACareerSessionDirector>(Params);
	if (Director)
	{
		Director->SetCareerSubsystem(Career);
		if (!Director->BeginSession(NewStop, NewSession, Pawn))
		{
			Director->Destroy();
			return nullptr;
		}
	}
	return Director;
}
