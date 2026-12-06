#include "Career/CareerRules.h"
#include "KiteGear.h"
#include "School/LessonCatalog.h"
#include "School/LessonProgress.h"

// --- FCareerSave ---

FCareerStopRecord& FCareerSave::FindOrAddStop(FName StopId)
{
	if (FCareerStopRecord* Found = Stops.FindByPredicate([StopId](const FCareerStopRecord& S) { return S.StopId == StopId; }))
	{
		return *Found;
	}
	FCareerStopRecord& Added = Stops.AddDefaulted_GetRef();
	Added.StopId = StopId;
	return Added;
}

namespace
{
	/** Keeps the first of each name and drops None. */
	void CareerMakeUnique(TArray<FName>& Names)
	{
		TArray<FName> Kept;
		for (const FName& Name : Names)
		{
			if (!Name.IsNone())
			{
				Kept.AddUnique(Name);
			}
		}
		Names = MoveTemp(Kept);
	}

	/** Keeps the first record of each id and drops records without one. */
	template <typename RecordType, typename IdOf>
	void CareerKeepFirstOfEach(TArray<RecordType>& Records, IdOf&& GetId)
	{
		TSet<FName> Seen;
		TArray<RecordType> Kept;
		for (RecordType& Record : Records)
		{
			const FName Id = GetId(Record);
			if (!Id.IsNone() && !Seen.Contains(Id))
			{
				Seen.Add(Id);
				Kept.Add(MoveTemp(Record));
			}
		}
		Records = MoveTemp(Kept);
	}

	float CareerFiniteOrZero(float Value)
	{
		return FMath::IsFinite(Value) ? Value : 0.0f;
	}
}

void FCareerSave::Sanitize()
{
	Version = FMath::Max(Version, 0);
	CareerKeepFirstOfEach(Stops, [](const FCareerStopRecord& S) { return S.StopId; });
	for (FCareerStopRecord& Stop : Stops)
	{
		CareerMakeUnique(Stop.BankedGoals);
		CareerKeepFirstOfEach(Stop.Sessions, [](const FCareerSessionRecord& S) { return S.SessionId; });
		for (FCareerSessionRecord& Session : Stop.Sessions)
		{
			Session.BestScore = FMath::Max(CareerFiniteOrZero(Session.BestScore), 0.0f);
			Session.Attempts = FMath::Max(Session.Attempts, 0);
		}
		if (!FMath::IsFinite(Stop.ChallengeBest))
		{
			Stop.ChallengeBest = 0.0f;
			Stop.bHasChallengeBest = false;
		}
	}
	CareerKeepFirstOfEach(Finale.Heats, [](const FCareerHeatRecord& H) { return H.HeatId; });
	for (FCareerHeatRecord& Heat : Finale.Heats)
	{
		Heat.BestTotal = FMath::Max(CareerFiniteOrZero(Heat.BestTotal), 0.0f);
	}
	CareerMakeUnique(SeenCards);
	CareerMakeUnique(SeenPostcards);
	CareerKeepFirstOfEach(TipOffers, [](const FCareerTipOffer& T) { return T.LessonId; });
	for (FCareerTipOffer& Offer : TipOffers)
	{
		Offer.Declined = FMath::Max(Offer.Declined, 0);
	}
}

// --- Reading a save ---

namespace
{
	/** A value beats a mark: above it, or under it for times. */
	bool CareerBeats(float Value, float Mark, bool bLowerIsBetter)
	{
		return bLowerIsBetter ? Value < Mark : Value > Mark;
	}

	/** The stop's goals that are banked, each once: the goal and nothing the data does not have. */
	template <typename Fn>
	void ForEachBankedGoal(const FCareerSave& Save, const FCareerStopDef& Stop, Fn&& Visit)
	{
		const FCareerStopRecord* Record = Save.FindStop(Stop.Id);
		if (!Record)
		{
			return;
		}
		for (const FCareerSessionDef& Session : Stop.Sessions)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Record->BankedGoals.Contains(Goal.Id))
				{
					Visit(Goal);
				}
			}
		}
	}

	bool SameLoadoutGear(const FCareerLoadout& A, const FCareerLoadout& B)
	{
		return A.Kite == B.Kite && A.Board == B.Board && FMath::IsNearlyEqual(A.KiteSizeM2, B.KiteSizeM2, 0.05f);
	}
}

bool CareerRules::IsGoalBanked(const FCareerSave& Save, FName GoalId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = nullptr;
	if (!Data.FindGoal(GoalId, &Stop))
	{
		return false;
	}
	const FCareerStopRecord* Record = Save.FindStop(Stop->Id);
	return Record && Record->BankedGoals.Contains(GoalId);
}

int32 CareerRules::GoalsBanked(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	int32 Num = 0;
	if (const FCareerStopDef* Stop = Data.FindStop(StopId))
	{
		ForEachBankedGoal(Save, *Stop, [&Num](const FCareerGoal&) { ++Num; });
	}
	return Num;
}

int32 CareerRules::Stamps(const FCareerSave& Save, const FCareerData& Data)
{
	int32 Num = 0;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		const FCareerStopRecord* Record = Save.FindStop(Stop.Id);
		Num += Record && Record->bStamp ? 1 : 0;
	}
	return Num;
}

TArray<FName> CareerRules::Road(const FCareerData& Data)
{
	TArray<FName> Result;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		if (Stop.IsPlayable())
		{
			Result.Add(Stop.Id);
		}
	}
	return Result;
}

int32 CareerRules::StampsForFinale(const FCareerData& Data)
{
	int32 Others = 0;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		Others += Stop.IsPlayable() && !Stop.bFinale ? 1 : 0;
	}
	return FMath::Max(Others - 1, 1);
}

bool CareerRules::IsStopOpen(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop || !Stop->IsPlayable())
	{
		return false;
	}
	const FCareerStopRecord* Record = Save.FindStop(StopId);
	if (Record && Record->bVisited)
	{
		return true; // nothing ever locks again
	}
	if (Stop->bFinale)
	{
		return Stamps(Save, Data) >= StampsForFinale(Data);
	}
	const FCareerStopDef* Before = nullptr;
	for (const FCareerStopDef& Other : Data.Stops)
	{
		if (&Other == Stop)
		{
			break;
		}
		if (Other.IsPlayable() && !Other.bFinale)
		{
			Before = &Other;
		}
	}
	return !Before || GoalsBanked(Save, Before->Id, Data) >= Data.GoalsToOpenNext;
}

bool CareerRules::IsChallengeOpen(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop || !Stop->Challenge.IsSet() || !IsStopOpen(Save, StopId, Data))
	{
		return false;
	}
	// The finale is its own challenge: open with the stop.
	return Stop->bFinale || GoalsBanked(Save, StopId, Data) >= Data.GoalsToOpenNext;
}

FName CareerRules::ContinueStop(const FCareerSave& Save, const FCareerData& Data)
{
	if (IsStopOpen(Save, Save.LastStop, Data))
	{
		return Save.LastStop;
	}
	FName Furthest;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		if (!Stop.bFinale && IsStopOpen(Save, Stop.Id, Data))
		{
			Furthest = Stop.Id;
		}
	}
	return Furthest;
}

FName CareerRules::NextSession(const FCareerSave& Save, FName StopId, FName SessionId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop)
	{
		return NAME_None;
	}
	const int32 Num = Stop->Sessions.Num();
	const int32 Current = Stop->Sessions.IndexOfByPredicate([SessionId](const FCareerSessionDef& S) { return S.Id == SessionId; });
	for (int32 Step = 1; Step < Num; ++Step)
	{
		const FCareerSessionDef& Candidate = Stop->Sessions[(FMath::Max(Current, 0) + Step) % Num];
		if (Candidate.Id == SessionId)
		{
			continue;
		}
		for (const FCareerGoal& Goal : Candidate.Goals)
		{
			if (!IsGoalBanked(Save, Goal.Id, Data))
			{
				return Candidate.Id;
			}
		}
	}
	return NAME_None;
}

float CareerRules::Completion(const FCareerSave& Save, const FCareerData& Data)
{
	int32 Total = 0;
	int32 Done = 0;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		if (!Stop.IsPlayable())
		{
			continue;
		}
		const FCareerStopRecord* Record = Save.FindStop(Stop.Id);
		Total += Stop.NumGoals();
		Done += GoalsBanked(Save, Stop.Id, Data);
		if (Stop.bFinale)
		{
			++Total;
			Done += Save.Finale.bCrown ? 1 : 0;
		}
		else if (Stop.Challenge.IsSet())
		{
			++Total;
			Done += Record && Record->bStamp ? 1 : 0;
		}
	}
	return Total > 0 ? static_cast<float>(Done) / Total : 0.0f;
}

int32 CareerRules::TipsPassed(const FLessonProgressBook& Lessons)
{
	int32 Num = 0;
	for (const FLessonDef& Lesson : LessonCatalog::GetAll())
	{
		Num += Lessons.GetStars(Lesson.Id) > 0 ? 1 : 0;
	}
	return Num;
}

int32 CareerRules::Followers(const FCareerSave& Save, const FCareerData& Data, int32 InTipsPassed)
{
	const FCareerPayouts& Pay = Data.Payouts;
	int32 Total = 0;
	double ScorePoints = 0.0;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		const FCareerStopRecord* Record = Save.FindStop(Stop.Id);
		if (!Record)
		{
			continue;
		}
		ForEachBankedGoal(Save, Stop, [&Total, &Pay](const FCareerGoal& Goal) { Total += Pay.ForTier(Goal.Tier); });
		for (const FCareerSessionDef& Session : Stop.Sessions)
		{
			if (const FCareerSessionRecord* Run = Record->FindSession(Session.Id))
			{
				ScorePoints += FMath::Max(CareerFiniteOrZero(Run->BestScore), 0.0f);
			}
		}
		Total += Record->bStamp ? Pay.Stamp : 0;
		Total += Record->bRivalBeaten ? Pay.RivalRecord : 0;
		Total += Record->bRematchBeaten ? Pay.RivalRecord : 0;
	}
	Total += FMath::FloorToInt32(ScorePoints * Pay.PerSessionScorePoint + 1.e-3);
	Total += FMath::Max(InTipsPassed, 0) * Pay.TipPassed;
	return Total;
}

const FCareerTier* CareerRules::TierFor(int32 InFollowers, const FCareerData& Data)
{
	const FCareerTier* Best = nullptr;
	for (const FCareerTier& Tier : Data.Tiers)
	{
		if (!Best || (Tier.Followers <= InFollowers && Tier.Followers >= Best->Followers))
		{
			Best = &Tier;
		}
	}
	return Best;
}

const FCareerTier* CareerRules::NextTier(int32 InFollowers, const FCareerData& Data)
{
	const FCareerTier* Next = nullptr;
	for (const FCareerTier& Tier : Data.Tiers)
	{
		if (Tier.Followers > InFollowers && (!Next || Tier.Followers < Next->Followers))
		{
			Next = &Tier;
		}
	}
	return Next;
}

// --- Unlocks ---

bool CareerRules::HasEverything(const FCareerSave& Save)
{
	return Save.bUnlockAll || Save.bGrandfathered;
}

bool CareerRules::IsGranted(const FCareerUnlock& Unlock, const FCareerSave& Save, const FCareerData& Data, int32 InTipsPassed)
{
	if (HasEverything(Save))
	{
		return true;
	}
	switch (Unlock.Source)
	{
	case ECareerUnlockSource::Start:
		return true;
	case ECareerUnlockSource::Stamp:
	{
		const FCareerStopRecord* Record = Data.FindStop(Unlock.SourceId) ? Save.FindStop(Unlock.SourceId) : nullptr;
		return Record && Record->bStamp;
	}
	case ECareerUnlockSource::Visit:
	{
		const FCareerStopRecord* Record = Data.FindStop(Unlock.SourceId) ? Save.FindStop(Unlock.SourceId) : nullptr;
		return Record && Record->bVisited;
	}
	case ECareerUnlockSource::Tier:
	{
		const FCareerTier* Tier = Data.FindTier(Unlock.SourceId);
		return Tier && Followers(Save, Data, InTipsPassed) >= Tier->Followers;
	}
	case ECareerUnlockSource::Crown:
		return Save.Finale.bCrown;
	default:
		return false;
	}
}

TArray<FName> CareerRules::GrantedUnlocks(const FCareerSave& Save, const FCareerData& Data, int32 InTipsPassed)
{
	TArray<FName> Result;
	for (const FCareerUnlock& Unlock : Data.Unlocks)
	{
		if (IsGranted(Unlock, Save, Data, InTipsPassed))
		{
			Result.Add(Unlock.Id);
		}
	}
	return Result;
}

namespace
{
	/** Some granted unlock of the kind matches. Gear never comes from a tier, so the tips passed do not matter here. */
	template <typename Fn>
	bool AnyCareerUnlockGranted(const FCareerSave& Save, const FCareerData& Data, ECareerUnlockKind Kind, Fn&& Matches)
	{
		if (CareerRules::HasEverything(Save))
		{
			return true;
		}
		for (const FCareerUnlock& Unlock : Data.Unlocks)
		{
			if (Unlock.Kind == Kind && Matches(Unlock) && CareerRules::IsGranted(Unlock, Save, Data))
			{
				return true;
			}
		}
		return false;
	}
}

bool CareerRules::IsKiteModelUnlocked(const FCareerSave& Save, EKiteModel Model, const FCareerData& Data)
{
	return AnyCareerUnlockGranted(Save, Data, ECareerUnlockKind::KiteModel, [Model](const FCareerUnlock& U) { return U.KiteModel == Model; });
}

bool CareerRules::IsKiteSizeUnlocked(const FCareerSave& Save, float SizeM2, const FCareerData& Data)
{
	return AnyCareerUnlockGranted(Save, Data, ECareerUnlockKind::KiteSize,
		[SizeM2](const FCareerUnlock& U) { return SizeM2 >= U.MinSizeM2 - 0.05f && SizeM2 <= U.MaxSizeM2 + 0.05f; });
}

bool CareerRules::IsBoardUnlocked(const FCareerSave& Save, EBoardSize Board, const FCareerData& Data)
{
	return AnyCareerUnlockGranted(Save, Data, ECareerUnlockKind::Board, [Board](const FCareerUnlock& U) { return U.Board == Board; });
}

bool CareerRules::IsRiderUnlocked(const FCareerSave& Save, ERiderCharacter Rider, const FCareerData& Data)
{
	return AnyCareerUnlockGranted(Save, Data, ECareerUnlockKind::Rider, [Rider](const FCareerUnlock& U) { return U.Rider == Rider; });
}

bool CareerRules::IsFreeRideMapUnlocked(const FCareerSave& Save, FName Map, const FCareerData& Data)
{
	return AnyCareerUnlockGranted(Save, Data, ECareerUnlockKind::FreeRideMap, [Map](const FCareerUnlock& U) { return U.Map == Map; });
}

FCareerWindRange CareerRules::WindRange(const FCareerSave& Save, const FCareerData& Data)
{
	FCareerWindRange Range;
	if (HasEverything(Save))
	{
		Range.MinKnots = KiteGear::MinWindKnots;
		Range.MaxKnots = KiteGear::MaxWindKnots;
		return Range;
	}
	bool bAny = false;
	for (const FCareerUnlock& Unlock : Data.Unlocks)
	{
		if (Unlock.Kind == ECareerUnlockKind::WindRange && IsGranted(Unlock, Save, Data))
		{
			Range.MinKnots = bAny ? FMath::Min(Range.MinKnots, Unlock.MinWindKnots) : Unlock.MinWindKnots;
			Range.MaxKnots = bAny ? FMath::Max(Range.MaxKnots, Unlock.MaxWindKnots) : Unlock.MaxWindKnots;
			bAny = true;
		}
	}
	return Range;
}

const FCareerUnlock* CareerRules::FindKiteModelUnlock(EKiteModel Model, const FCareerData& Data)
{
	return Data.Unlocks.FindByPredicate([Model](const FCareerUnlock& U) { return U.Kind == ECareerUnlockKind::KiteModel && U.KiteModel == Model; });
}

const FCareerUnlock* CareerRules::FindBoardUnlock(EBoardSize Board, const FCareerData& Data)
{
	return Data.Unlocks.FindByPredicate([Board](const FCareerUnlock& U) { return U.Kind == ECareerUnlockKind::Board && U.Board == Board; });
}

bool CareerRules::IsLoadoutUsableAtStop(const FCareerSave& Save, const FCareerLoadout& Loadout, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (Stop && SameLoadoutGear(Stop->Loadout, Loadout))
	{
		return true; // Mags's loaner
	}
	return IsKiteModelUnlocked(Save, Loadout.Kite, Data) && IsKiteSizeUnlocked(Save, Loadout.KiteSizeM2, Data) && IsBoardUnlocked(Save, Loadout.Board, Data);
}

// --- Changing a save ---

bool CareerRules::BankGoal(FCareerSave& Save, FName GoalId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = nullptr;
	if (!Data.FindGoal(GoalId, &Stop))
	{
		return false;
	}
	FCareerStopRecord& Record = Save.FindOrAddStop(Stop->Id);
	if (Record.BankedGoals.Contains(GoalId))
	{
		return false;
	}
	Record.BankedGoals.Add(GoalId);
	Save.Version = FCareerSave::CurrentVersion;
	return true;
}

bool CareerRules::RecordRun(FCareerSave& Save, FName SessionId, float Score, const FCareerData& Data)
{
	const FCareerStopDef* Stop = nullptr;
	if (!Data.FindSession(SessionId, &Stop))
	{
		return false;
	}
	FCareerStopRecord& Record = Save.FindOrAddStop(Stop->Id);
	Record.bVisited = true;
	FCareerSessionRecord* Run = Record.Sessions.FindByPredicate([SessionId](const FCareerSessionRecord& S) { return S.SessionId == SessionId; });
	if (!Run)
	{
		Run = &Record.Sessions.AddDefaulted_GetRef();
		Run->SessionId = SessionId;
	}
	++Run->Attempts;
	const float Clean = FMath::Max(CareerFiniteOrZero(Score), 0.0f);
	const bool bRaised = Clean > Run->BestScore;
	if (bRaised)
	{
		Run->BestScore = Clean;
	}
	Save.LastStop = Stop->Id;
	Save.LastSession = SessionId;
	Save.Version = FCareerSave::CurrentVersion;
	return bRaised;
}

bool CareerRules::VisitStop(FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	if (!Data.FindStop(StopId))
	{
		return false;
	}
	Save.FindOrAddStop(StopId).bVisited = true;
	Save.LastStop = StopId;
	Save.Version = FCareerSave::CurrentVersion;
	return true;
}

bool CareerRules::RecordChallenge(FCareerSave& Save, FName StopId, float Value, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop || !Stop->Challenge.IsSet() || !FMath::IsFinite(Value))
	{
		return false;
	}
	const FCareerChallengeDef& Challenge = Stop->Challenge;
	FCareerStopRecord& Record = Save.FindOrAddStop(StopId);
	bool bChanged = false;
	if (!Record.bHasChallengeBest || CareerBeats(Value, Record.ChallengeBest, Challenge.bLowerIsBetter))
	{
		Record.bHasChallengeBest = true;
		Record.ChallengeBest = Value;
		bChanged = true;
	}
	// The stamp's mark is reached; the rival's record has to be beaten.
	const bool bReached = Challenge.bLowerIsBetter ? Value <= Challenge.Target : Value >= Challenge.Target;
	if (bReached && !Record.bStamp)
	{
		Record.bStamp = true;
		bChanged = true;
	}
	if (const FCareerRivalRecord* Rival = Data.FindStopRecord(StopId))
	{
		if (!Record.bRivalBeaten && CareerBeats(Value, Rival->Value, Rival->bLowerIsBetter))
		{
			Record.bRivalBeaten = true;
			bChanged = true;
		}
		if (!Record.bRematchBeaten && Save.Finale.bCrown && Rival->RematchValue != 0.0f && CareerBeats(Value, Rival->RematchValue, Rival->bLowerIsBetter))
		{
			Record.bRematchBeaten = true;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		Save.Version = FCareerSave::CurrentVersion;
	}
	return bChanged;
}
