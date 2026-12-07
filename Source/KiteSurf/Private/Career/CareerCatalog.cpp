#include "Career/CareerCatalog.h"
#include "KiteSurfUnits.h"
#include "School/LessonCatalog.h"
#include "School/LessonEvaluator.h"

#define LOCTEXT_NAMESPACE "CareerCatalog"

// --- FCareerData ---

const FCareerStopDef* FCareerData::FindStop(FName StopId) const
{
	return Stops.FindByPredicate([StopId](const FCareerStopDef& S) { return S.Id == StopId; });
}

const FCareerSessionDef* FCareerData::FindSession(FName SessionId, const FCareerStopDef** OutStop) const
{
	for (const FCareerStopDef& Stop : Stops)
	{
		for (const FCareerSessionDef& Session : Stop.Sessions)
		{
			if (Session.Id == SessionId)
			{
				if (OutStop)
				{
					*OutStop = &Stop;
				}
				return &Session;
			}
		}
	}
	return nullptr;
}

const FCareerGoal* FCareerData::FindGoal(FName GoalId, const FCareerStopDef** OutStop, const FCareerSessionDef** OutSession) const
{
	if (GoalId.IsNone())
	{
		return nullptr;
	}
	for (const FCareerStopDef& Stop : Stops)
	{
		for (const FCareerSessionDef& Session : Stop.Sessions)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Goal.Id == GoalId)
				{
					if (OutStop)
					{
						*OutStop = &Stop;
					}
					if (OutSession)
					{
						*OutSession = &Session;
					}
					return &Goal;
				}
			}
		}
	}
	return nullptr;
}

const FCareerRivalRecord* FCareerData::FindRivalRecord(FName RecordId) const
{
	return RecordId.IsNone() ? nullptr : RivalRecords.FindByPredicate([RecordId](const FCareerRivalRecord& R) { return R.Id == RecordId; });
}

const FCareerRivalRecord* FCareerData::FindStopRecord(FName StopId) const
{
	return RivalRecords.FindByPredicate([StopId](const FCareerRivalRecord& R) { return R.StopId == StopId && R.IsStopRecord(); });
}

const FCareerTier* FCareerData::FindTier(FName TierId) const
{
	return Tiers.FindByPredicate([TierId](const FCareerTier& T) { return T.Id == TierId; });
}

// --- Builders ---

FCareerGoal CareerGoals::Objective(FName Id, const FText& Title, ECareerTier Tier, const FLessonObjective& InObjective)
{
	FCareerGoal G;
	G.Id = Id;
	G.Title = Title;
	G.Tier = Tier;
	G.Type = ECareerGoalType::Objective;
	G.Objective = InObjective;
	return G;
}

FCareerGoal CareerGoals::Jump(FName Id, const FText& Title, ECareerTier Tier, ELessonMetric Metric, float Min, int32 Count)
{
	FLessonObjective O;
	O.Metric = Metric;
	O.Min = Min;
	O.Count = Count;
	return Objective(Id, Title, Tier, O);
}

FCareerGoal CareerGoals::Trick(FName Id, const FText& Title, ECareerTier Tier, const FString& Text)
{
	FLessonObjective O;
	O.Metric = ELessonMetric::TrickNameContains;
	O.Text = Text;
	O.Min = 1.0f;
	return Objective(Id, Title, Tier, O);
}

FCareerGoal CareerGoals::Aggregate(FName Id, const FText& Title, ECareerTier Tier, ECareerGoalType Type, float Target)
{
	FCareerGoal G;
	G.Id = Id;
	G.Title = Title;
	G.Tier = Tier;
	G.Type = Type;
	G.Target = Target;
	return G;
}

FCareerGoal CareerGoals::JumpAggregate(FName Id, const FText& Title, ECareerTier Tier, ECareerGoalType Type, ELessonMetric Metric, float Target, float MinPerJump)
{
	FCareerGoal G = Aggregate(Id, Title, Tier, Type, Target);
	G.Objective.Metric = Metric;
	G.Objective.Min = MinPerJump;
	return G;
}

FCareerGoal CareerGoals::BeatRival(FName Id, const FText& Title, FName RivalRecordId)
{
	FCareerGoal G = Aggregate(Id, Title, ECareerTier::Sick, ECareerGoalType::SessionScore, 0.0f);
	G.RivalRecord = RivalRecordId;
	return G;
}

// --- The catalogue ---

namespace CareerCatalogPrivate
{
	using EM = ELessonMetric;
	using ET = ECareerTier;
	using EG = ECareerGoalType;

	/**
	 * Mirror Lagoon's scores, all estimates until the stop is tuned on its reference ride (CR9):
	 * the club's jam score is the reference jam, Brock's records 125 % of it and his rematch 150 %.
	 */
	constexpr float ClubJamScore = 60.0f;
	constexpr float BrockJamScore = 75.0f;
	constexpr float BrockJamRematchScore = 90.0f;

	/**
	 * Tradewind Channel's thresholds (CR9), set on the reference rides of
	 * KiteSurf.Career.RideTradewindChannel at 25 kn on the 7 m Loop (physics of 2026-12-07).
	 */
	// The reference jump (pop as the kite climbs through 50 deg) is 4.8 to 5.0 m high, 3.4 s in the air
	// and 22 to 23 m long; the ride peaks at 17.8 kn and holds 17.2 kn on the deep downwind line.
	constexpr float TradewindSpeedKnots = 16.0f;
	constexpr float TradewindWarmUpJumpM = 4.0f;
	constexpr float TradewindAirtimeS = 3.0f;
	constexpr float TradewindFlyM = 25.0f;
	constexpr float TradewindSolidJumpM = 4.5f;
	constexpr float TradewindSickJumpM = 6.0f;
	/** Brock's TC3 clip: 125 % of the reference ride's best three (10.7 with board-offs). */
	constexpr float BrockTradewindClip = 13.4f;
	/**
	 * The ferry's time over the six gates (s): its route (about 487 m) at FerrySpeedMS, so the stamp is
	 * the ferry beaten; the reference race takes 45 s. Brock's record is 125 % of its pace.
	 */
	constexpr float TradewindFerrySpeedMS = 8.5f;
	constexpr float FerrySeconds = 57.0f;
	constexpr float BrockFerrySeconds = 36.0f;

	/**
	 * Shack Bay's thresholds (CR9), set on the reference rides of KiteSurf.Career.RideShackBay at
	 * 18 kn on the 10 m Boost, ridden on L_FlatWater until L_BeachBay exists (physics of 2026-12-07).
	 */
	constexpr float ShackRideM = 300.0f;
	constexpr float ShackPopM = 0.3f;
	constexpr float ShackSB1JumpM = 2.0f;
	constexpr float ShackHoldKnots = 15.0f;
	constexpr float ShackHoldSeconds = 10.0f;
	constexpr float ShackTurnSpeedKept = 0.7f;
	constexpr float ShackSB2JumpM = 3.0f;
	constexpr float ShackUpwindWarmUpM = 30.0f;
	constexpr float ShackUpwindSolidM = 60.0f;
	constexpr float ShackSB3JumpM = 3.5f;
	constexpr float ShackUpwindSickM = 100.0f;
	/** Brock's SB2 clip: 125 % of the reference ride's best three (11.0). */
	constexpr float BrockShackClip = 13.8f;
	/** Round Bob: the stamp is inside the battery (the reference race takes 128.5 s); Brock's record is 125 % of its pace. */
	constexpr float RoundBobSeconds = 150.0f;
	constexpr float BrockRoundBobSeconds = 103.0f;

	/** Tradewind Channel's downwinder (CR7): six gates along the broad reach the default tack runs on. */
	constexpr int32 TradewindGateCount = 6;
	constexpr float TradewindGateWidthM = 50.0f;
	constexpr float TradewindFirstGateM = 60.0f;
	constexpr float TradewindGateSpacingM = 80.0f;
	/**
	 * The reach in the course frame (downwind, across): 30 deg below a beam reach, the deep downwind
	 * line a player holds with the kite low since riding downwind keeps planing (KiteSurf.Feel.
	 * DownwindKeepsPlaning); the reference race holds it at 17.2 kn (CR9).
	 */
	FVector2D TradewindReach() { return FVector2D(0.5f, 0.866f); }
	FVector2D TradewindGateCentre(int32 Index)
	{
		return TradewindReach().GetSafeNormal() * (TradewindFirstGateM + Index * TradewindGateSpacingM);
	}

	FCareerStopDef Stop(FName Id, const FText& Title, const TCHAR* Map, bool bMapExists, float WindKnots, EKiteModel Kite, float KiteSizeM2,
		EBoardSize Board, const FText& Crew, const FText& Lead)
	{
		FCareerStopDef S;
		S.Id = Id;
		S.Title = Title;
		S.Map = Map;
		S.bMapExists = bMapExists;
		S.Loadout.WindKnots = WindKnots;
		S.Loadout.Kite = Kite;
		S.Loadout.KiteSizeM2 = KiteSizeM2;
		S.Loadout.Board = Board;
		S.Crew = Crew;
		S.Lead = Lead;
		return S;
	}

	FCareerChallengeDef Challenge(FName Id, const FText& Title, const FText& Description, ECareerChallengeType Type, float Target, bool bLowerIsBetter = false)
	{
		FCareerChallengeDef C;
		C.Id = Id;
		C.Title = Title;
		C.Description = Description;
		C.Type = Type;
		C.Target = Target;
		C.bLowerIsBetter = bLowerIsBetter;
		return C;
	}

	FCareerSessionDef Session(FName Id, const FText& Title, TArray<FCareerGoal> Goals, float BatterySeconds = 150.0f)
	{
		FCareerSessionDef S;
		S.Id = Id;
		S.Title = Title;
		S.BatterySeconds = BatterySeconds;
		S.Goals = MoveTemp(Goals);
		return S;
	}

	FCareerRivalRecord Record(FName Id, FName StopId, FName SessionId, float Value, float RematchValue, bool bLowerIsBetter, const FText& Unit)
	{
		FCareerRivalRecord R;
		R.Id = Id;
		R.StopId = StopId;
		R.SessionId = SessionId;
		R.Value = Value;
		R.RematchValue = RematchValue;
		R.bLowerIsBetter = bLowerIsBetter;
		R.Unit = Unit;
		return R;
	}

	FCareerUnlock Unlock(FName Id, const FText& Title, ECareerUnlockKind Kind, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U;
		U.Id = Id;
		U.Title = Title;
		U.Kind = Kind;
		U.Source = Source;
		U.SourceId = SourceId;
		return U;
	}

	FCareerUnlock KiteModelUnlock(FName Id, const FText& Title, EKiteModel Model, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U = Unlock(Id, Title, ECareerUnlockKind::KiteModel, Source, SourceId);
		U.KiteModel = Model;
		return U;
	}

	FCareerUnlock KiteSizeUnlock(FName Id, const FText& Title, float MinM2, float MaxM2, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U = Unlock(Id, Title, ECareerUnlockKind::KiteSize, Source, SourceId);
		U.MinSizeM2 = MinM2;
		U.MaxSizeM2 = MaxM2;
		return U;
	}

	FCareerUnlock BoardUnlock(FName Id, const FText& Title, EBoardSize Board, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U = Unlock(Id, Title, ECareerUnlockKind::Board, Source, SourceId);
		U.Board = Board;
		return U;
	}

	FCareerUnlock RiderUnlock(FName Id, const FText& Title, ERiderCharacter Rider, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U = Unlock(Id, Title, ECareerUnlockKind::Rider, Source, SourceId);
		U.Rider = Rider;
		return U;
	}

	FCareerUnlock MapUnlock(FName Id, const FText& Title, FName Map, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U = Unlock(Id, Title, ECareerUnlockKind::FreeRideMap, Source, SourceId);
		U.Map = Map;
		return U;
	}

	FCareerUnlock WindUnlock(FName Id, const FText& Title, float MinKnots, float MaxKnots, ECareerUnlockSource Source, FName SourceId = NAME_None)
	{
		FCareerUnlock U = Unlock(Id, Title, ECareerUnlockKind::WindRange, Source, SourceId);
		U.MinWindKnots = MinKnots;
		U.MaxWindKnots = MaxKnots;
		return U;
	}

	FCareerTier Tier(FName Id, const FText& Title, int32 Followers)
	{
		FCareerTier T;
		T.Id = Id;
		T.Title = Title;
		T.Followers = Followers;
		return T;
	}

	/** Mirror Lagoon's three sessions (docs/story.md section 3, "Session lists"). Values are estimates against the feel targets. */
	TArray<FCareerSessionDef> MirrorLagoonSessions()
	{
		// Session 2's jump transition: lesson B5's objective, a jump that comes down going the other way.
		FLessonObjective Transition;
		Transition.Metric = EM::HeadingChange;
		Transition.Min = 120.0f;

		TArray<FCareerSessionDef> Sessions;
		Sessions.Add(Session(TEXT("ML1"), LOCTEXT("ML1", "Something with a grab"), {
			CareerGoals::Jump(TEXT("ML1.Jump3"), LOCTEXT("ML1.Jump3", "Jump 3 m"), ET::WarmUp, EM::JumpHeight, 3.0f),
			CareerGoals::Jump(TEXT("ML1.AnyGrab"), LOCTEXT("ML1.AnyGrab", "Any grab"), ET::WarmUp, EM::GrabHoldSeconds, 0.3f),
			CareerGoals::Jump(TEXT("ML1.GrabHold"), LOCTEXT("ML1.GrabHold", "Hold a grab 1.5 s"), ET::Solid, EM::GrabHoldSeconds, 1.5f),
			CareerGoals::Aggregate(TEXT("ML1.ThreeGrabs"), LOCTEXT("ML1.ThreeGrabs", "Three different grabs in one battery"), ET::Sick, EG::DistinctGrabs, 3.0f) }));
		Sessions.Add(Session(TEXT("ML2"), LOCTEXT("ML2", "Upside down"), {
			CareerGoals::Trick(TEXT("ML2.BackRoll"), LOCTEXT("ML2.BackRoll", "Back roll"), ET::WarmUp, TEXT("back roll")),
			CareerGoals::Trick(TEXT("ML2.FrontRoll"), LOCTEXT("ML2.FrontRoll", "Front roll"), ET::Solid, TEXT("front roll")),
			CareerGoals::Objective(TEXT("ML2.Transition"), LOCTEXT("ML2.Transition", "Jump transition"), ET::Solid, Transition),
			CareerGoals::Trick(TEXT("ML2.DoubleBackRoll"), LOCTEXT("ML2.DoubleBackRoll", "Double back roll"), ET::Sick, TEXT("double back roll")) }));
		Sessions.Add(Session(TEXT("ML3"), LOCTEXT("ML3", "Coco's list"), {
			CareerGoals::Aggregate(TEXT("ML3.ThreeTricks"), LOCTEXT("ML3.ThreeTricks", "Three different tricks"), ET::WarmUp, EG::DistinctTricks, 3.0f),
			CareerGoals::Aggregate(TEXT("ML3.LineOfThree"), LOCTEXT("ML3.LineOfThree", "A line of three"), ET::Solid, EG::LineLength, 3.0f),
			CareerGoals::BeatRival(TEXT("ML3.BeatBrock"), LOCTEXT("ML3.BeatBrock", "Beat Brock's clip"), TEXT("Brock.ML3")),
			CareerGoals::Aggregate(TEXT("ML3.ClubScore"), LOCTEXT("ML3.ClubScore", "Best three over the club's score"), ET::Sick, EG::SessionScore, ClubJamScore) }));
		return Sessions;
	}

	/**
	 * Tradewind Channel's three sessions (docs/story.md section 3, "Session lists"), tuned on the
	 * reference rides of KiteSurf.Career.RideTradewindChannel (25 kn, the 7 m Loop; see the constants
	 * above for the measured values).
	 */
	TArray<FCareerSessionDef> TradewindSessions()
	{
		TArray<FCareerSessionDef> Sessions;
		Sessions.Add(Session(TEXT("TC1"), LOCTEXT("TC1", "Open water"), {
			CareerGoals::Aggregate(TEXT("TC1.Speed"), FText::Format(LOCTEXT("TC1.Speed", "Hit {0} kn"), FText::AsNumber(TradewindSpeedKnots)), ET::WarmUp, EG::PeakSpeed, TradewindSpeedKnots),
			CareerGoals::Jump(TEXT("TC1.Jump"), FText::Format(LOCTEXT("TC1.Jump", "Jump {0} m"), FText::AsNumber(TradewindWarmUpJumpM)), ET::WarmUp, EM::JumpHeight, TradewindWarmUpJumpM),
			CareerGoals::Jump(TEXT("TC1.Airtime"), FText::Format(LOCTEXT("TC1.Airtime", "{0} s in the air"), FText::AsNumber(TradewindAirtimeS)), ET::Solid, EM::Airtime, TradewindAirtimeS),
			CareerGoals::Jump(TEXT("TC1.Fly"), FText::Format(LOCTEXT("TC1.Fly", "Fly {0} m in one jump"), FText::AsNumber(TradewindFlyM)), ET::Sick, EM::JumpDistance, TradewindFlyM) }));
		Sessions.Add(Session(TEXT("TC2"), LOCTEXT("TC2", "Swell"), {
			CareerGoals::Aggregate(TEXT("TC2.Downloops"), LOCTEXT("TC2.Downloops", "Three downloops on the water"), ET::WarmUp, EG::WaterLoops, 3.0f),
			CareerGoals::Jump(TEXT("TC2.Jump"), FText::Format(LOCTEXT("TC2.Jump", "Jump off a swell: {0} m"), FText::AsNumber(TradewindSolidJumpM)), ET::Solid, EM::JumpHeight, TradewindSolidJumpM),
			CareerGoals::Aggregate(TEXT("TC2.LineOfFour"), LOCTEXT("TC2.LineOfFour", "A line of four"), ET::Sick, EG::LineLength, 4.0f) }));
		FCareerSessionDef Chase = Session(TEXT("TC3"), LOCTEXT("TC3", "Chase the ferry"), {
			CareerGoals::Aggregate(TEXT("TC3.Gates"), LOCTEXT("TC3.Gates", "Pass three gates"), ET::WarmUp, EG::CourseMarks, 3.0f),
			CareerGoals::Trick(TEXT("TC3.BoardOff"), LOCTEXT("TC3.BoardOff", "Board-off"), ET::Solid, TEXT("board-off")),
			CareerGoals::BeatRival(TEXT("TC3.BeatBrock"), LOCTEXT("TC3.BeatBrock", "Beat Brock's clip"), TEXT("Brock.TC3")),
			CareerGoals::Jump(TEXT("TC3.Jump"), FText::Format(LOCTEXT("TC3.Jump", "Jump {0} m"), FText::AsNumber(TradewindSickJumpM)), ET::Sick, EM::JumpHeight, TradewindSickJumpM) });
		Chase.Course = TEXT("TradewindChannel.Ferry");
		Sessions.Add(Chase);
		return Sessions;
	}

	/**
	 * Shack Bay's three sessions (docs/story.md section 3, "Session lists"), tuned on the reference
	 * rides of KiteSurf.Career.RideShackBay (18 kn, the 10 m Boost; the constants above).
	 */
	TArray<FCareerSessionDef> ShackBaySessions()
	{
		auto Metres = [](float M) { return FText::AsNumber(M); };
		// Pop once: a jump popped off the water with the board.
		FLessonObjective Pop;
		Pop.Metric = EM::JumpHeight;
		Pop.Min = ShackPopM;
		Pop.Conditions.Add(LessonRules::Condition(LessonRules::Jump(EM::Popped), 1.0f, 1.0f));
		// Three clean landings in a row: lesson B3's grade, a crash or a sketchy landing starts the count again.
		FLessonObjective Clean;
		Clean.Metric = EM::LandingGrade;
		Clean.Min = 0.0f;
		Clean.Max = static_cast<float>(static_cast<int32>(ELandingGrade::Clean));
		Clean.Count = 3;
		Clean.bInARow = true;
		// Hold 15 kn for 10 s: lesson A3's held speed.
		FLessonObjective Hold;
		Hold.Metric = EM::SpeedHeld;
		Hold.Min = KiteUnits::KnotsToCmS(ShackHoldKnots) / KiteUnits::CmPerM;
		Hold.WindowSeconds = ShackHoldSeconds;
		// Three turns without sinking: lesson A5's, the speed kept through each turn and no fall.
		FLessonObjective Turns;
		Turns.Metric = EM::TransitionSpeedKept;
		Turns.Min = ShackTurnSpeedKept;
		Turns.Count = 3;
		Turns.Conditions.Add(LessonRules::Condition(LessonRules::Channel(ELessonChannel::Fallen, ELessonAnchor::Event, ELessonReduce::Max,
			-LessonEval::TransitionSettleSeconds, LessonEval::TransitionSettleSeconds), 0.0f, 0.0f));

		TArray<FCareerSessionDef> Sessions;
		Sessions.Add(Session(TEXT("SB1"), LOCTEXT("SB1", "First clip"), {
			CareerGoals::Aggregate(TEXT("SB1.Ride"), FText::Format(LOCTEXT("SB1.Ride", "Ride {0} m without a crash"), Metres(ShackRideM)), ET::WarmUp, EG::RideDistance, ShackRideM),
			CareerGoals::Objective(TEXT("SB1.Pop"), LOCTEXT("SB1.Pop", "Pop once"), ET::WarmUp, Pop),
			CareerGoals::Jump(TEXT("SB1.Jump"), FText::Format(LOCTEXT("SB1.Jump", "Jump {0} m"), Metres(ShackSB1JumpM)), ET::Solid, EM::JumpHeight, ShackSB1JumpM),
			CareerGoals::Objective(TEXT("SB1.CleanLandings"), LOCTEXT("SB1.CleanLandings", "Three clean landings in a row"), ET::Sick, Clean) }));
		Sessions.Add(Session(TEXT("SB2"), LOCTEXT("SB2", "Buzz learns to fly"), {
			CareerGoals::Objective(TEXT("SB2.HoldSpeed"), FText::Format(LOCTEXT("SB2.HoldSpeed", "Hold {0} kn for {1} s"), FText::AsNumber(ShackHoldKnots), FText::AsNumber(ShackHoldSeconds)), ET::WarmUp, Hold),
			CareerGoals::Objective(TEXT("SB2.Turns"), LOCTEXT("SB2.Turns", "Three turns without sinking"), ET::WarmUp, Turns),
			CareerGoals::Jump(TEXT("SB2.Jump"), FText::Format(LOCTEXT("SB2.Jump", "Jump {0} m"), Metres(ShackSB2JumpM)), ET::Solid, EM::JumpHeight, ShackSB2JumpM),
			CareerGoals::BeatRival(TEXT("SB2.BeatBrock"), LOCTEXT("SB2.BeatBrock", "Beat Brock's clip"), TEXT("Brock.SB2")) }));
		Sessions.Add(Session(TEXT("SB3"), LOCTEXT("SB3", "Hold your ground"), {
			CareerGoals::Aggregate(TEXT("SB3.Upwind"), FText::Format(LOCTEXT("SB3.Upwind", "Gain {0} m upwind"), Metres(ShackUpwindWarmUpM)), ET::WarmUp, EG::UpwindNet, ShackUpwindWarmUpM),
			CareerGoals::Aggregate(TEXT("SB3.Upwind2"), FText::Format(LOCTEXT("SB3.Upwind2", "Gain {0} m upwind"), Metres(ShackUpwindSolidM)), ET::Solid, EG::UpwindNet, ShackUpwindSolidM),
			CareerGoals::Jump(TEXT("SB3.Jump"), FText::Format(LOCTEXT("SB3.Jump", "Jump {0} m"), Metres(ShackSB3JumpM)), ET::Solid, EM::JumpHeight, ShackSB3JumpM),
			CareerGoals::Aggregate(TEXT("SB3.UpwindSick"), FText::Format(LOCTEXT("SB3.UpwindSick", "Gain {0} m upwind"), Metres(ShackUpwindSickM)), ET::Sick, EG::UpwindNet, ShackUpwindSickM) }));
		return Sessions;
	}

	FCareerCourseMark Gate(const FVector2D& A, const FVector2D& B)
	{
		FCareerCourseMark M;
		M.Kind = ECareerMarkKind::Gate;
		M.A = A;
		M.B = B;
		return M;
	}

	/** A gate across the wind at DownwindM, Width wide, centred on CrossM, passed going downwind. */
	FCareerCourseMark DownwindGate(float DownwindM, float CrossM, float Width)
	{
		return Gate(FVector2D(DownwindM, CrossM + 0.5f * Width), FVector2D(DownwindM, CrossM - 0.5f * Width));
	}

	/** The same line passed going upwind. */
	FCareerCourseMark UpwindGate(float DownwindM, float CrossM, float Width)
	{
		return Gate(FVector2D(DownwindM, CrossM - 0.5f * Width), FVector2D(DownwindM, CrossM + 0.5f * Width));
	}

	/**
	 * Shack Bay's Round Bob (docs/story.md section 2): out through the beach line going upwind, round
	 * Bob keeping him on the right, home through the same line; the beach flags 60 m downwind of the
	 * start, and the sand, end the run. On the right (CR9): the start's tack runs to +Y, so the race is
	 * one tack out, across upwind of Bob and one gybe below him. Distances are estimates until L_BeachBay
	 * exists (graphics F).
	 */
	FCareerCourseDef RoundBobCourse()
	{
		FCareerCourseDef C;
		C.Id = TEXT("ShackBay.RoundBob");
		C.Title = LOCTEXT("Course.RoundBob", "Round Bob");
		C.Marks.Add(UpwindGate(-15.0f, 0.0f, 120.0f));
		FCareerCourseMark Bob;
		Bob.Kind = ECareerMarkKind::Rounding;
		Bob.A = FVector2D(-160.0f, 0.0f);
		Bob.Side = ECareerRoundingSide::Right;
		Bob.bNamedBuoy = true;
		C.Marks.Add(Bob);
		C.Marks.Add(DownwindGate(-15.0f, 0.0f, 120.0f));
		C.bDriftLine = true;
		C.DriftLineDownwindM = 60.0f;
		C.DriftLineHalfWidthM = 140.0f;
		C.bAgroundEndsRun = true;
		return C;
	}

	/**
	 * Tradewind Channel's downwinder: six gates on a broad reach on the start's tack (the director
	 * starts every session on the default tack, which runs to +Y), the ferry steaming down the gates'
	 * middle. Laid on the deep downwind line of the reference race (KiteSurf.Career.TradewindFerryChallenge).
	 */
	FCareerCourseDef FerryCourse()
	{
		FCareerCourseDef C;
		C.Id = TEXT("TradewindChannel.Ferry");
		C.Title = LOCTEXT("Course.Ferry", "The ferry race");
		for (int32 I = 0; I < TradewindGateCount; ++I)
		{
			const FVector2D Centre = TradewindGateCentre(I);
			// Square to the reach: the gate's line runs downwind-and-back across the rider's heading.
			const FVector2D Along = TradewindReach().GetSafeNormal();
			const FVector2D Across(Along.Y, -Along.X);
			C.Marks.Add(Gate(Centre - Across * 0.5f * TradewindGateWidthM, Centre + Across * 0.5f * TradewindGateWidthM));
		}
		C.FerryRoute.Add(FVector2D(0.0f, -40.0f));
		for (int32 I = 0; I < TradewindGateCount; ++I)
		{
			C.FerryRoute.Add(TradewindGateCentre(I) + FVector2D(0.0f, -10.0f));
		}
		C.FerrySpeedMS = TradewindFerrySpeedMS;
		C.bAgroundEndsRun = true;
		return C;
	}

	FCareerData Build()
	{
		using namespace CareerCatalog;
		using EK = ECareerUnlockKind;
		using ES = ECareerUnlockSource;
		using ECh = ECareerChallengeType;
		FCareerData D;

		// --- The road (docs/story.md section 2). Winds and sizes are estimates. ---
		{
			FCareerStopDef S = Stop(ShackBay, LOCTEXT("ShackBay", "Shack Bay"), TEXT("L_FlatWater"), true, 18.0f, EKiteModel::Boost, 10.0f, EBoardSize::Medium,
				LOCTEXT("ShackBay.Crew", "The Shack Rats"), LOCTEXT("ShackBay.Lead", "Mags and Tiny"));
			// L_BeachBay (graphics stream F) does not exist yet: the sessions and Round Bob run on the lagoon (docs/story.md section 2).
			S.Sessions = ShackBaySessions();
			S.Challenge = Challenge(TEXT("RoundBob"), LOCTEXT("RoundBob", "Round Bob"),
				LOCTEXT("RoundBob.Desc", "Ride upwind, round the buoy and come back before Buzz's battery dies."), ECh::CourseTime, RoundBobSeconds, true);
			S.Courses.Add(RoundBobCourse());
			S.Challenge.Course = S.Courses.Last().Id;
			D.Stops.Add(S);
		}
		{
			FCareerStopDef S = Stop(MirrorLagoon, LOCTEXT("MirrorLagoon", "Mirror Lagoon"), TEXT("L_FlatWater"), true, 20.0f, EKiteModel::Loop, 9.0f, EBoardSize::Medium,
				LOCTEXT("MirrorLagoon.Crew", "The Golden Hour Club"), LOCTEXT("MirrorLagoon.Lead", "Coco"));
			S.Sessions = MirrorLagoonSessions();
			S.Challenge = Challenge(TEXT("GoldenHourJam"), LOCTEXT("GoldenHourJam", "Golden hour jam"),
				LOCTEXT("GoldenHourJam.Desc", "Beat the club's score with three different tricks."), ECh::BestThree, ClubJamScore);
			S.Challenge.MinDistinctTricks = 3;
			D.Stops.Add(S);
		}
		{
			FCareerStopDef S = Stop(TradewindChannel, LOCTEXT("TradewindChannel", "Tradewind Channel"), TEXT("L_OpenWater"), true, 25.0f, EKiteModel::Loop, 7.0f, EBoardSize::Medium,
				LOCTEXT("TradewindChannel.Crew", "The Ferry Crew"), LOCTEXT("TradewindChannel.Lead", "Captain Odd"));
			S.Sessions = TradewindSessions();
			S.Challenge = Challenge(TEXT("BeatTheFerry"), LOCTEXT("BeatTheFerry", "Beat the ferry"),
				LOCTEXT("BeatTheFerry.Desc", "Race downwind through the buoy gates against the ferry's time."), ECh::CourseTime, FerrySeconds, true);
			S.Courses.Add(FerryCourse());
			S.Challenge.Course = S.Courses.Last().Id;
			D.Stops.Add(S);
		}
		{
			FCareerStopDef S = Stop(PierPoint, LOCTEXT("PierPoint", "Pier Point"), TEXT("L_PierPoint"), false, 30.0f, EKiteModel::Boost, 6.0f, EBoardSize::Medium,
				LOCTEXT("PierPoint.Crew", "Pier Pressure"), LOCTEXT("PierPoint.Lead", "Big Sven"));
			// Sven's fishing-line mark is an estimate.
			S.Challenge = Challenge(TEXT("ClearThePier"), LOCTEXT("ClearThePier", "Clear the pier"),
				LOCTEXT("ClearThePier.Desc", "Take off on one side of the pier, land on the other and beat Sven's mark."), ECh::LongJump, 30.0f);
			D.Stops.Add(S);
		}
		{
			FCareerStopDef S = Stop(LoopReef, LOCTEXT("LoopReef", "Loop Reef"), TEXT("L_LoopReef"), false, 35.0f, EKiteModel::Loop, 5.0f, EBoardSize::Small,
				LOCTEXT("LoopReef.Crew", "The Spin Cycle"), LOCTEXT("LoopReef.Lead", "Lou and Lou"));
			S.Challenge = Challenge(TEXT("FiveIsLunch"), LOCTEXT("FiveIsLunch", "Five is lunch"),
				LOCTEXT("FiveIsLunch.Desc", "Land five kite loops in one battery. Megaloops count double."), ECh::LoopCount, 5.0f);
			D.Stops.Add(S);
		}
		{
			FCareerStopDef S = Stop(Stormbreak, LOCTEXT("Stormbreak", "Stormbreak"), TEXT("L_StormWater"), true, 45.0f, EKiteModel::Loop, 4.0f, EBoardSize::Small,
				LOCTEXT("Stormbreak.Crew", "Everyone, plus three judges"), LOCTEXT("Stormbreak.Lead", "The third judge"));
			S.bFinale = true;
			// The contest is CR10: until its heats are data the challenge has no type, and the stop is not on the road.
			S.Challenge = Challenge(TEXT("KingOfTheStorm"), LOCTEXT("KingOfTheStorm", "King of the Storm"),
				LOCTEXT("KingOfTheStorm.Desc", "Three heats in the Howler. Best three jumps count."), ECh::None, 0.0f);
			D.Stops.Add(S);
		}

		// --- Brock's records (section 3, "Brock's records"): the example values, estimates. ---
		const FText Seconds = LOCTEXT("Unit.Seconds", "s");
		const FText Metres = LOCTEXT("Unit.Metres", "m");
		const FText Points = LOCTEXT("Unit.Points", "pts");
		const FText Loops = LOCTEXT("Unit.Loops", "loops");
		D.RivalRecords.Add(Record(TEXT("Brock.ShackBay"), ShackBay, NAME_None, BrockRoundBobSeconds, 0.0f, true, Seconds));
		D.RivalRecords.Add(Record(TEXT("Brock.SB2"), ShackBay, TEXT("SB2"), BrockShackClip, 0.0f, false, Points));
		D.RivalRecords.Add(Record(TEXT("Brock.MirrorLagoon"), MirrorLagoon, NAME_None, BrockJamScore, BrockJamRematchScore, false, Points));
		D.RivalRecords.Add(Record(TEXT("Brock.ML3"), MirrorLagoon, TEXT("ML3"), BrockJamScore, 0.0f, false, Points));
		D.RivalRecords.Add(Record(TEXT("Brock.TradewindChannel"), TradewindChannel, NAME_None, BrockFerrySeconds, 0.0f, true, Seconds));
		D.RivalRecords.Add(Record(TEXT("Brock.TC3"), TradewindChannel, TEXT("TC3"), BrockTradewindClip, 0.0f, false, Points));
		D.RivalRecords.Add(Record(TEXT("Brock.PierPoint"), PierPoint, NAME_None, 38.0f, 0.0f, false, Metres));
		D.RivalRecords.Add(Record(TEXT("Brock.LoopReef"), LoopReef, NAME_None, 8.0f, 0.0f, false, Loops));
		D.RivalRecords.Add(Record(TEXT("Brock.Stormbreak"), Stormbreak, NAME_None, 22.0f, 0.0f, false, Metres));

		// --- Sponsor tiers (section 5): looks only. ---
		D.Tiers.Add(Tier(TEXT("Nobody"), LOCTEXT("Tier.Nobody", "Nobody yet"), 0));
		D.Tiers.Add(Tier(TEXT("LocalHero"), LOCTEXT("Tier.LocalHero", "Local hero"), 500));
		D.Tiers.Add(Tier(TEXT("FlowRider"), LOCTEXT("Tier.FlowRider", "Gustline flow rider"), 2500));
		D.Tiers.Add(Tier(TEXT("Team"), LOCTEXT("Tier.Team", "Gustline team"), 8000));
		D.Tiers.Add(Tier(TEXT("Pro"), LOCTEXT("Tier.Pro", "Pro"), 20000));
		D.Tiers.Add(Tier(TEXT("Legend"), LOCTEXT("Tier.Legend", "Legend of the chain"), 40000));

		// --- Unlocks (section 5, "Gear"). ---
		// What a new save starts with.
		D.Unlocks.Add(KiteModelUnlock(TEXT("Start.LoopKite"), LOCTEXT("U.LoopKite", "Loop kite"), EKiteModel::Loop, ES::Start));
		D.Unlocks.Add(KiteModelUnlock(TEXT("Start.BoostKite"), LOCTEXT("U.BoostKite", "Boost kite"), EKiteModel::Boost, ES::Start));
		D.Unlocks.Add(KiteSizeUnlock(TEXT("Start.Kites7To12"), LOCTEXT("U.Kites7To12", "7 to 12 m kites"), 7.0f, 12.0f, ES::Start));
		D.Unlocks.Add(BoardUnlock(TEXT("Start.Board138"), LOCTEXT("U.Board138", "138 board"), EBoardSize::Medium, ES::Start));
		D.Unlocks.Add(RiderUnlock(TEXT("Start.Santa"), LOCTEXT("U.Santa", "Santa"), ERiderCharacter::Santa, ES::Start));
		D.Unlocks.Add(RiderUnlock(TEXT("Start.Wetsuit"), LOCTEXT("U.Wetsuit", "Wetsuit rider"), ERiderCharacter::Wetsuit, ES::Start));
		D.Unlocks.Add(MapUnlock(TEXT("Start.OpenWater"), LOCTEXT("U.OpenWater", "Free ride on open water"), TEXT("L_OpenWater"), ES::Start));
		D.Unlocks.Add(MapUnlock(TEXT("Start.FlatWater"), LOCTEXT("U.FlatWater", "Free ride on the lagoon"), TEXT("L_FlatWater"), ES::Start));
		D.Unlocks.Add(WindUnlock(TEXT("Start.Wind12To25"), LOCTEXT("U.Wind12To25", "Free ride wind 12 to 25 kn"), 12.0f, 25.0f, ES::Start));
		// Stamps give gear that changes the ride.
		D.Unlocks.Add(BoardUnlock(TEXT("ShackBay.Board145"), LOCTEXT("U.Board145", "145 board"), EBoardSize::Large, ES::Stamp, ShackBay));
		D.Unlocks.Add(KiteSizeUnlock(TEXT("ShackBay.Kite14"), LOCTEXT("U.Kite14", "14 m kite"), 14.0f, 14.0f, ES::Stamp, ShackBay));
		D.Unlocks.Add(KiteSizeUnlock(TEXT("ShackBay.Kite17"), LOCTEXT("U.Kite17", "17 m kite"), 17.0f, 17.0f, ES::Stamp, ShackBay));
		D.Unlocks.Add(WindUnlock(TEXT("ShackBay.WindFrom8"), LOCTEXT("U.WindFrom8", "Free ride wind down to 8 kn"), 8.0f, 25.0f, ES::Stamp, ShackBay));
		D.Unlocks.Add(KiteModelUnlock(TEXT("MirrorLagoon.FreestyleKite"), LOCTEXT("U.FreestyleKite", "Freestyle kite"), EKiteModel::Freestyle, ES::Stamp, MirrorLagoon));
		D.Unlocks.Add(BoardUnlock(TEXT("MirrorLagoon.Board132"), LOCTEXT("U.Board132", "132 board"), EBoardSize::Small, ES::Stamp, MirrorLagoon));
		D.Unlocks.Add(KiteModelUnlock(TEXT("TradewindChannel.WaveKite"), LOCTEXT("U.WaveKite", "Wave kite"), EKiteModel::Wave, ES::Stamp, TradewindChannel));
		D.Unlocks.Add(KiteSizeUnlock(TEXT("TradewindChannel.Kites5To6"), LOCTEXT("U.Kites5To6", "5 and 6 m kites"), 5.0f, 6.0f, ES::Stamp, TradewindChannel));
		D.Unlocks.Add(WindUnlock(TEXT("TradewindChannel.WindTo35"), LOCTEXT("U.WindTo35", "Free ride wind up to 35 kn"), 12.0f, 35.0f, ES::Stamp, TradewindChannel));
		D.Unlocks.Add(Unlock(TEXT("PierPoint.StormDrysuit"), LOCTEXT("U.StormDrysuit", "Storm drysuit outfit"), EK::Cosmetic, ES::Stamp, PierPoint));
		D.Unlocks.Add(KiteSizeUnlock(TEXT("LoopReef.Kite4"), LOCTEXT("U.Kite4", "4 m kite"), 4.0f, 4.0f, ES::Stamp, LoopReef));
		D.Unlocks.Add(RiderUnlock(TEXT("LoopReef.GL9"), LOCTEXT("U.GL9", "Gustline's GL-9"), ERiderCharacter::Robot, ES::Stamp, LoopReef));
		// King of the Storm: storm free ride.
		D.Unlocks.Add(MapUnlock(TEXT("Crown.StormWater"), LOCTEXT("U.StormWater", "Storm free ride"), TEXT("L_StormWater"), ES::Crown));
		D.Unlocks.Add(WindUnlock(TEXT("Crown.WindTo90"), LOCTEXT("U.WindTo90", "Free ride wind up to 90 kn"), 12.0f, 90.0f, ES::Crown));
		D.Unlocks.Add(KiteSizeUnlock(TEXT("Crown.Kites2To3"), LOCTEXT("U.Kites2To3", "2 and 3 m kites"), 2.0f, 3.0f, ES::Crown));
		D.Unlocks.Add(Unlock(TEXT("Crown.Outfit"), LOCTEXT("U.CrownOutfit", "The crown outfit"), EK::Cosmetic, ES::Crown));
		// Visiting a stop opens its map in free ride at once. The finale's map is the crown's.
		for (const FCareerStopDef& S : D.Stops)
		{
			if (!S.bFinale)
			{
				D.Unlocks.Add(MapUnlock(FName(*FString::Printf(TEXT("Visit.%s"), *S.Id.ToString())),
					FText::Format(LOCTEXT("U.Visit", "Free ride at {0}"), S.Title), S.Map, ES::Visit, S.Id));
			}
		}
		// Tiers give looks; the art arrives with the graphics epic.
		D.Unlocks.Add(Unlock(TEXT("LocalHero.SunriseKite"), LOCTEXT("U.SunriseKite", "Kite colourway: Shack Bay sunrise"), EK::Cosmetic, ES::Tier, TEXT("LocalHero")));
		D.Unlocks.Add(Unlock(TEXT("LocalHero.VanSticker"), LOCTEXT("U.VanSticker", "A sticker on the van"), EK::Cosmetic, ES::Tier, TEXT("LocalHero")));
		D.Unlocks.Add(Unlock(TEXT("FlowRider.Wetsuit"), LOCTEXT("U.GustlineWetsuit", "Gustline wetsuit outfit"), EK::Cosmetic, ES::Tier, TEXT("FlowRider")));
		D.Unlocks.Add(Unlock(TEXT("FlowRider.LimeKite"), LOCTEXT("U.LimeKite", "Kite colourway: Gustline lime"), EK::Cosmetic, ES::Tier, TEXT("FlowRider")));
		D.Unlocks.Add(Unlock(TEXT("Team.BoardGraphics"), LOCTEXT("U.BoardGraphics", "Board graphics set"), EK::Cosmetic, ES::Tier, TEXT("Team")));
		D.Unlocks.Add(Unlock(TEXT("Team.MagentaKite"), LOCTEXT("U.MagentaKite", "Kite colourway: magenta storm"), EK::Cosmetic, ES::Tier, TEXT("Team")));
		D.Unlocks.Add(Unlock(TEXT("Pro.Outfit"), LOCTEXT("U.ProOutfit", "Pro outfit"), EK::Cosmetic, ES::Tier, TEXT("Pro")));
		D.Unlocks.Add(Unlock(TEXT("Pro.GoldBar"), LOCTEXT("U.GoldBar", "Gold bar and lines"), EK::Cosmetic, ES::Tier, TEXT("Pro")));
		D.Unlocks.Add(Unlock(TEXT("Legend.MagsKite"), LOCTEXT("U.MagsKite", "Mags's own 1998 kite colourway"), EK::Cosmetic, ES::Tier, TEXT("Legend")));
		return D;
	}
}

const FCareerData& CareerCatalog::Get()
{
	static const FCareerData Data = CareerCatalogPrivate::Build();
	return Data;
}

FName CareerCatalog::ChallengeSessionId(const FCareerStopDef& Stop)
{
	return FName(*FString::Printf(TEXT("%s.Challenge"), *Stop.Id.ToString()));
}

bool CareerCatalog::CanRunChallenge(const FCareerStopDef& Stop)
{
	// Course races run on the session director today; the jam, the long jump, the loop count and the finale wait for theirs.
	return Stop.Challenge.Type == ECareerChallengeType::CourseTime && Stop.FindCourse(Stop.Challenge.Course) != nullptr;
}

bool CareerCatalog::ChallengeSession(const FCareerStopDef& Stop, FCareerSessionDef& Out)
{
	if (!CanRunChallenge(Stop))
	{
		return false;
	}
	const FCareerChallengeDef& C = Stop.Challenge;
	const FCareerCourseDef* Course = Stop.FindCourse(C.Course);
	Out = FCareerSessionDef();
	Out.Id = ChallengeSessionId(Stop);
	Out.Title = C.Title;
	Out.BatterySeconds = C.BatterySeconds;
	Out.Course = C.Course;
	Out.bChallenge = true;
	// What the race card shows: every mark, inside the stamp's time. Judged by the tracker; nothing is banked.
	FCareerGoal Marks = CareerGoals::Aggregate(FName(*(Out.Id.ToString() + TEXT(".Marks"))),
		FText::Format(LOCTEXT("Challenge.Marks", "Pass all {0} marks"), FText::AsNumber(Course->Marks.Num())), ECareerTier::WarmUp, ECareerGoalType::CourseMarks, float(Course->Marks.Num()));
	FCareerGoal Time = CareerGoals::Aggregate(FName(*(Out.Id.ToString() + TEXT(".Time"))),
		FText::Format(LOCTEXT("Challenge.Time", "Finish inside {0} s"), FText::AsNumber(FMath::RoundToInt(C.Target))), ECareerTier::Solid, ECareerGoalType::CourseTime, C.Target);
	Out.Goals = { Marks, Time };
	return true;
}

TArray<FString> CareerCatalog::Validate(const FCareerData& Data)
{
	TArray<FString> Problems;
	TSet<FName> StopIds, SessionIds, GoalIds, RecordIds, UnlockIds, TierIds;
	auto Unique = [&Problems](TSet<FName>& Seen, FName Id, const TCHAR* What)
	{
		if (Id.IsNone())
		{
			Problems.Add(FString::Printf(TEXT("A %s has no id"), What));
		}
		else if (Seen.Contains(Id))
		{
			Problems.Add(FString::Printf(TEXT("%s id %s is used twice"), What, *Id.ToString()));
		}
		Seen.Add(Id);
	};

	for (const FCareerRivalRecord& R : Data.RivalRecords)
	{
		Unique(RecordIds, R.Id, TEXT("rival record"));
	}
	for (const FCareerTier& T : Data.Tiers)
	{
		Unique(TierIds, T.Id, TEXT("tier"));
	}
	for (int32 I = 0; I < Data.Tiers.Num(); ++I)
	{
		if (I == 0 ? Data.Tiers[I].Followers != 0 : Data.Tiers[I].Followers <= Data.Tiers[I - 1].Followers)
		{
			Problems.Add(FString::Printf(TEXT("Tier %s: tiers start at 0 followers and rise"), *Data.Tiers[I].Id.ToString()));
		}
	}

	for (const FCareerStopDef& Stop : Data.Stops)
	{
		Unique(StopIds, Stop.Id, TEXT("stop"));
		const FString StopName = Stop.Id.ToString();
		if (Stop.Title.IsEmpty() || Stop.Map.IsNone())
		{
			Problems.Add(FString::Printf(TEXT("Stop %s needs a title and a map"), *StopName));
		}
		if (Stop.Loadout.WindKnots < KiteGear::MinWindKnots || Stop.Loadout.WindKnots > KiteGear::MaxWindKnots || Stop.Loadout.KiteSizeM2 <= 0.0f)
		{
			Problems.Add(FString::Printf(TEXT("Stop %s: the loadout's wind or kite size is out of range"), *StopName));
		}
		if (Stop.Challenge.IsSet() && Stop.Challenge.Id.IsNone())
		{
			Problems.Add(FString::Printf(TEXT("Stop %s: the challenge has no id"), *StopName));
		}
		// Courses (CR7): ids unique, marks to pass, gates with two ends, a ferry with a speed.
		TSet<FName> CourseIds;
		for (const FCareerCourseDef& Course : Stop.Courses)
		{
			Unique(CourseIds, Course.Id, TEXT("course"));
			const FString CourseName = Course.Id.ToString();
			if (Course.Marks.Num() == 0 && !Course.bDriftLine && Course.Obstacles.Num() == 0)
			{
				Problems.Add(FString::Printf(TEXT("Course %s has nothing on it"), *CourseName));
			}
			for (const FCareerCourseMark& Mark : Course.Marks)
			{
				if (Mark.Kind == ECareerMarkKind::Gate && FVector2D::Distance(Mark.A, Mark.B) < 5.0f)
				{
					Problems.Add(FString::Printf(TEXT("Course %s: a gate is narrower than 5 m"), *CourseName));
				}
				if (Mark.Kind == ECareerMarkKind::Rounding && (Mark.RoundDegrees <= 180.0f || Mark.RoundRadiusM <= 0.0f))
				{
					Problems.Add(FString::Printf(TEXT("Course %s: a rounding needs more than 180 deg and a radius"), *CourseName));
				}
			}
			if (Course.FerryRoute.Num() == 1 || (Course.FerryRoute.Num() >= 2 && Course.FerrySpeedMS <= 0.0f))
			{
				Problems.Add(FString::Printf(TEXT("Course %s: a ferry needs a route of two points and a speed"), *CourseName));
			}
		}
		if (!Stop.Challenge.Course.IsNone() && !Stop.FindCourse(Stop.Challenge.Course))
		{
			Problems.Add(FString::Printf(TEXT("Stop %s: the challenge names course %s, which the stop does not have"), *StopName, *Stop.Challenge.Course.ToString()));
		}
		for (const FCareerSessionDef& Session : Stop.Sessions)
		{
			Unique(SessionIds, Session.Id, TEXT("session"));
			const FString SessionName = Session.Id.ToString();
			if (!Session.Course.IsNone() && !Stop.FindCourse(Session.Course))
			{
				Problems.Add(FString::Printf(TEXT("Session %s names course %s, which its stop does not have"), *SessionName, *Session.Course.ToString()));
			}
			if (Session.Goals.Num() < 3 || Session.Goals.Num() > 5)
			{
				Problems.Add(FString::Printf(TEXT("Session %s has %d goals; three to five are allowed"), *SessionName, Session.Goals.Num()));
			}
			if (Session.BatterySeconds <= 0.0f || Session.Title.IsEmpty())
			{
				Problems.Add(FString::Printf(TEXT("Session %s needs a title and a battery"), *SessionName));
			}
			for (const FCareerGoal& Goal : Session.Goals)
			{
				Unique(GoalIds, Goal.Id, TEXT("goal"));
				const FString GoalName = Goal.Id.ToString();
				if (Goal.Title.IsEmpty())
				{
					Problems.Add(FString::Printf(TEXT("Goal %s has no title"), *GoalName));
				}
				const bool bNeedsObjective = Goal.Type == ECareerGoalType::Objective || Goal.Type == ECareerGoalType::JumpCount
					|| Goal.Type == ECareerGoalType::JumpSum || Goal.Type == ECareerGoalType::JumpPeak;
				if (bNeedsObjective)
				{
					if (!Goal.Objective.IsSet())
					{
						Problems.Add(FString::Printf(TEXT("Goal %s has no objective metric"), *GoalName));
					}
					else if (Goal.Type != ECareerGoalType::Objective && LessonEval::GetMetricSource(Goal.Objective.Metric) != ELessonMetricSource::Jump)
					{
						Problems.Add(FString::Printf(TEXT("Goal %s: a jump aggregate needs a jump metric"), *GoalName));
					}
					if (Goal.Objective.Metric == ELessonMetric::TrickNameContains && Goal.Objective.Text.IsEmpty())
					{
						Problems.Add(FString::Printf(TEXT("Goal %s names no trick"), *GoalName));
					}
				}
				if (!Goal.RivalRecord.IsNone())
				{
					const FCareerRivalRecord* Record = Data.FindRivalRecord(Goal.RivalRecord);
					if (!Record)
					{
						Problems.Add(FString::Printf(TEXT("Goal %s names rival record %s, which does not exist"), *GoalName, *Goal.RivalRecord.ToString()));
					}
					else if (Record->SessionId != Session.Id)
					{
						Problems.Add(FString::Printf(TEXT("Goal %s names a rival record of another session"), *GoalName));
					}
				}
				else if (Goal.Type != ECareerGoalType::Objective && Goal.Target <= 0.0f)
				{
					Problems.Add(FString::Printf(TEXT("Goal %s has no target"), *GoalName));
				}
			}
		}
	}

	for (const FCareerRivalRecord& R : Data.RivalRecords)
	{
		const FCareerStopDef* Stop = Data.FindStop(R.StopId);
		if (!Stop)
		{
			Problems.Add(FString::Printf(TEXT("Rival record %s names stop %s, which does not exist"), *R.Id.ToString(), *R.StopId.ToString()));
		}
		else if (!R.SessionId.IsNone())
		{
			const FCareerStopDef* SessionStop = nullptr;
			if (!Data.FindSession(R.SessionId, &SessionStop) || SessionStop != Stop)
			{
				Problems.Add(FString::Printf(TEXT("Rival record %s names a session its stop does not have"), *R.Id.ToString()));
			}
		}
		if (R.Value <= 0.0f)
		{
			Problems.Add(FString::Printf(TEXT("Rival record %s has no value"), *R.Id.ToString()));
		}
		if (R.RematchValue != 0.0f && (R.bLowerIsBetter ? R.RematchValue >= R.Value : R.RematchValue <= R.Value))
		{
			Problems.Add(FString::Printf(TEXT("Rival record %s: the rematch record must be the harder one"), *R.Id.ToString()));
		}
	}

	for (const FCareerUnlock& U : Data.Unlocks)
	{
		Unique(UnlockIds, U.Id, TEXT("unlock"));
		const FString Name = U.Id.ToString();
		if (U.Title.IsEmpty())
		{
			Problems.Add(FString::Printf(TEXT("Unlock %s has no title"), *Name));
		}
		if ((U.Source == ECareerUnlockSource::Stamp || U.Source == ECareerUnlockSource::Visit) && !Data.FindStop(U.SourceId))
		{
			Problems.Add(FString::Printf(TEXT("Unlock %s names stop %s, which does not exist"), *Name, *U.SourceId.ToString()));
		}
		if (U.Source == ECareerUnlockSource::Tier && !Data.FindTier(U.SourceId))
		{
			Problems.Add(FString::Printf(TEXT("Unlock %s names tier %s, which does not exist"), *Name, *U.SourceId.ToString()));
		}
		if (U.Kind == ECareerUnlockKind::KiteSize && (U.MinSizeM2 <= 0.0f || U.MaxSizeM2 < U.MinSizeM2))
		{
			Problems.Add(FString::Printf(TEXT("Unlock %s: the kite size range is empty"), *Name));
		}
		if (U.Kind == ECareerUnlockKind::WindRange && (U.MinWindKnots <= 0.0f || U.MaxWindKnots < U.MinWindKnots))
		{
			Problems.Add(FString::Printf(TEXT("Unlock %s: the wind range is empty"), *Name));
		}
		if (U.Kind == ECareerUnlockKind::FreeRideMap && U.Map.IsNone())
		{
			Problems.Add(FString::Printf(TEXT("Unlock %s names no map"), *Name));
		}
	}
	return Problems;
}

#undef LOCTEXT_NAMESPACE
