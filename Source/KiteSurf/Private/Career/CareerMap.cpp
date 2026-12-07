#include "Career/CareerMap.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerRules.h"
#include "KiteGear.h"

#define LOCTEXT_NAMESPACE "KiteSurfCareerMap"

namespace CareerMapPrivate
{
	/** The road stop before Stop that is not the finale; null for the first. */
	const FCareerStopDef* StopBefore(const FCareerStopDef& Stop, const FCareerData& Data)
	{
		const FCareerStopDef* Before = nullptr;
		for (const FCareerStopDef& Other : Data.Stops)
		{
			if (&Other == &Stop)
			{
				break;
			}
			if (Other.IsPlayable() && !Other.bFinale)
			{
				Before = &Other;
			}
		}
		return Before;
	}

	bool HasGoalToBank(const FCareerSave& Save, const FCareerSessionDef& Session, const FCareerData& Data)
	{
		return CareerMap::SessionGoalsBanked(Save, Session, Data) < Session.Goals.Num();
	}
}

ECareerStopState CareerMap::StopState(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop)
	{
		return ECareerStopState::ComingSoon;
	}
	if (!Stop->IsPlayable())
	{
		// The finale is on the map from the start, locked, counting down in stamps; with the stamps
		// in and its contest not built yet, it is coming soon like any other stop without content.
		return Stop->bFinale && CareerRules::Stamps(Save, Data) < CareerRules::StampsForFinale(Data) ? ECareerStopState::Locked : ECareerStopState::ComingSoon;
	}
	return CareerRules::IsStopOpen(Save, StopId, Data) ? ECareerStopState::Open : ECareerStopState::Locked;
}

TArray<FCareerMapNode> CareerMap::BuildNodes(const FCareerSave& Save, const FCareerData& Data)
{
	TArray<FCareerMapNode> Nodes;
	const FName Current = CareerRules::ContinueStop(Save, Data);
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		FCareerMapNode& Node = Nodes.AddDefaulted_GetRef();
		Node.StopId = Stop.Id;
		Node.Title = Stop.Title;
		Node.Number = Nodes.Num();
		Node.State = StopState(Save, Stop.Id, Data);
		Node.bCurrent = Stop.Id == Current && Node.State == ECareerStopState::Open;
		const FCareerStopRecord* Record = Save.FindStop(Stop.Id);
		Node.bStamp = Record && Record->bStamp;
		Node.bCrown = Record && Record->bRivalBeaten;
		Node.GoalsBanked = CareerRules::GoalsBanked(Save, Stop.Id, Data);
		Node.GoalsTotal = Stop.NumGoals();
	}
	return Nodes;
}

FText CareerMap::NodeStatus(const FCareerMapNode& Node)
{
	switch (Node.State)
	{
	case ECareerStopState::ComingSoon:
		return LOCTEXT("ComingSoon", "COMING SOON");
	case ECareerStopState::Locked:
		return LOCTEXT("Locked", "LOCKED");
	default:
		break;
	}
	if (Node.GoalsTotal <= 0)
	{
		return Node.bStamp ? LOCTEXT("Stamped", "Stamped") : LOCTEXT("Open", "OPEN");
	}
	return FText::FromString(FString::Printf(TEXT("%s%d / %d goals"), Node.bStamp ? TEXT("Stamped  ·  ") : TEXT(""), Node.GoalsBanked, Node.GoalsTotal));
}

FText CareerMap::StopStatus(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop)
	{
		return FText::GetEmpty();
	}
	switch (StopState(Save, StopId, Data))
	{
	case ECareerStopState::ComingSoon:
		return LOCTEXT("StopComingSoon", "Coming soon: this stop is not on the road yet");
	case ECareerStopState::Locked:
	{
		if (Stop->bFinale)
		{
			const int32 ToGo = FMath::Max(CareerRules::StampsForFinale(Data) - CareerRules::Stamps(Save, Data), 1);
			return FText::FromString(FString::Printf(TEXT("Locked: %d %s to go"), ToGo, ToGo == 1 ? TEXT("stamp") : TEXT("stamps")));
		}
		if (const FCareerStopDef* Before = CareerMapPrivate::StopBefore(*Stop, Data))
		{
			return FText::FromString(FString::Printf(TEXT("Locked: bank %d goals at %s (%d / %d)"), Data.GoalsToOpenNext, *Before->Title.ToString(),
				FMath::Min(CareerRules::GoalsBanked(Save, Before->Id, Data), Data.GoalsToOpenNext), Data.GoalsToOpenNext));
		}
		return LOCTEXT("StopLocked", "Locked");
	}
	default:
		break;
	}
	if (Stop->Sessions.Num() == 0)
	{
		return LOCTEXT("StopNoSessions", "Open: the contest is coming soon");
	}
	const int32 Banked = CareerRules::GoalsBanked(Save, StopId, Data);
	if (Banked >= Data.GoalsToOpenNext)
	{
		return FText::FromString(FString::Printf(TEXT("%d of %d goals banked"), Banked, Stop->NumGoals()));
	}
	return FText::FromString(FString::Printf(TEXT("%d goals open the next stop and the stamp: %d / %d"), Data.GoalsToOpenNext, Banked, Data.GoalsToOpenNext));
}

FText CareerMap::ChallengeStatus(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop || !Stop->Challenge.IsSet())
	{
		return FText::GetEmpty();
	}
	const FCareerStopRecord* Record = Save.FindStop(StopId);
	const TCHAR* State = TEXT("locked");
	if (Record && Record->bStamp)
	{
		State = TEXT("stamped");
	}
	else if (CareerRules::IsChallengeOpen(Save, StopId, Data))
	{
		// The director runs course races (CR9); the others wait for theirs (CR9, CR10).
		State = CareerCatalog::CanRunChallenge(*Stop) ? TEXT("open") : TEXT("open, coming soon");
	}
	FString Line = FString::Printf(TEXT("STAMP  ·  %s: %s"), *Stop->Challenge.Title.ToString(), State);
	if (Record && Record->bHasChallengeBest && Stop->Challenge.Type == ECareerChallengeType::CourseTime)
	{
		Line += FString::Printf(TEXT("  ·  best %d:%02d"), FMath::FloorToInt(Record->ChallengeBest / 60.0f), FMath::FloorToInt(FMath::Fmod(Record->ChallengeBest, 60.0f)));
	}
	return FText::FromString(Line);
}

int32 CareerMap::SessionGoalsBanked(const FCareerSave& Save, const FCareerSessionDef& Session, const FCareerData& Data)
{
	int32 Num = 0;
	for (const FCareerGoal& Goal : Session.Goals)
	{
		Num += CareerRules::IsGoalBanked(Save, Goal.Id, Data) ? 1 : 0;
	}
	return Num;
}

FName CareerMap::ContinueSession(const FCareerSave& Save, FName StopId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(StopId);
	if (!Stop || Stop->Sessions.Num() == 0)
	{
		return NAME_None;
	}
	const FCareerSessionDef* Last = Save.LastStop == StopId
		? Stop->Sessions.FindByPredicate([&Save](const FCareerSessionDef& S) { return S.Id == Save.LastSession; }) : nullptr;
	if (Last && CareerMapPrivate::HasGoalToBank(Save, *Last, Data))
	{
		return Last->Id;
	}
	for (const FCareerSessionDef& Session : Stop->Sessions)
	{
		if (CareerMapPrivate::HasGoalToBank(Save, Session, Data))
		{
			return Session.Id;
		}
	}
	return Last ? Last->Id : Stop->Sessions[0].Id;
}

bool CareerMap::CanStartSession(const FCareerSave& Save, FName StopId, FName SessionId, const FCareerData& Data)
{
	const FCareerStopDef* Stop = nullptr;
	const FCareerSessionDef* Session = Data.FindSession(SessionId, &Stop);
	return Session && Stop && Stop->Id == StopId && Session->Goals.Num() > 0 && CareerRules::IsStopOpen(Save, StopId, Data);
}

bool CareerMap::HasStarted(const FCareerSave& Save)
{
	for (const FCareerStopRecord& Stop : Save.Stops)
	{
		if (Stop.bVisited || Stop.BankedGoals.Num() > 0 || Stop.Sessions.Num() > 0)
		{
			return true;
		}
	}
	return false;
}

int32 CareerMap::StampsOnRoad(const FCareerData& Data)
{
	int32 Num = 0;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		Num += Stop.IsPlayable() && !Stop.bFinale && Stop.Challenge.IsSet() ? 1 : 0;
	}
	return Num;
}

FText CareerMap::MainMenuLine(const FCareerSave& Save, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(CareerRules::ContinueStop(Save, Data));
	if (!HasStarted(Save) || !Stop)
	{
		return LOCTEXT("StartSeason", "Career: start the season");
	}
	return FText::FromString(FString::Printf(TEXT("Career: %s  ·  %d / %d stamps"), *Stop->Title.ToString(), CareerRules::Stamps(Save, Data), StampsOnRoad(Data)));
}

FText CareerMap::LoadoutText(const FCareerLoadout& Loadout)
{
	FString KiteName = KiteGear::GetDisplayName(Loadout.Kite);
	int32 Space = INDEX_NONE;
	if (KiteName.FindChar(TEXT(' '), Space))
	{
		KiteName.LeftInline(Space); // "LOOP (3 STRUT)" -> "LOOP"
	}
	return FText::FromString(FString::Printf(TEXT("%.0f kn  ·  %.0f m %s  ·  %s"), Loadout.WindKnots, Loadout.KiteSizeM2, *KiteName,
		*FString(KiteGear::GetDisplayName(Loadout.Board)).ToLower()));
}

#undef LOCTEXT_NAMESPACE
