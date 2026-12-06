#include "Career/CareerGear.h"
#include "Career/CareerRules.h"

FString CareerGear::SourceText(const FCareerUnlock& Unlock, const FCareerData& Data)
{
	const FCareerStopDef* Stop = Data.FindStop(Unlock.SourceId);
	const FString StopName = Stop ? Stop->Title.ToString() : Unlock.SourceId.ToString();
	switch (Unlock.Source)
	{
	case ECareerUnlockSource::Start:
		return TEXT("Start");
	case ECareerUnlockSource::Stamp:
		return FString::Printf(TEXT("%s stamp"), *StopName);
	case ECareerUnlockSource::Visit:
		return FString::Printf(TEXT("Visit %s"), *StopName);
	case ECareerUnlockSource::Tier:
	{
		const FCareerTier* Tier = Data.FindTier(Unlock.SourceId);
		return FString::Printf(TEXT("%s tier"), Tier ? *Tier->Title.ToString() : *Unlock.SourceId.ToString());
	}
	case ECareerUnlockSource::Crown:
		return TEXT("King of the Storm");
	default:
		return FString();
	}
}

FString CareerGear::LockedLine(const FCareerSave& Save, const FCareerData& Data, ECareerUnlockKind Kind, TConstArrayView<FName> OnlyMaps)
{
	if (CareerRules::HasEverything(Save))
	{
		return FString();
	}
	// Grouped by source, in the order the sources first appear.
	TArray<FString> Sources;
	TArray<TArray<FString>> Titles;
	for (const FCareerUnlock& Unlock : Data.Unlocks)
	{
		if (Unlock.Kind != Kind || CareerRules::IsGranted(Unlock, Save, Data))
		{
			continue;
		}
		if (Kind == ECareerUnlockKind::FreeRideMap)
		{
			// A map that some other unlock already grants is not locked.
			if ((OnlyMaps.Num() > 0 && !OnlyMaps.Contains(Unlock.Map)) || CareerRules::IsFreeRideMapUnlocked(Save, Unlock.Map, Data))
			{
				continue;
			}
		}
		const FString Source = SourceText(Unlock, Data);
		int32 Index = Sources.IndexOfByKey(Source);
		if (Index == INDEX_NONE)
		{
			Index = Sources.Add(Source);
			Titles.AddDefaulted();
		}
		Titles[Index].AddUnique(Unlock.Title.ToString());
	}
	TArray<FString> Parts;
	for (int32 Index = 0; Index < Sources.Num(); ++Index)
	{
		Parts.Add(FString::Printf(TEXT("%s: %s"), *FString::Join(Titles[Index], TEXT(", ")), *Sources[Index]));
	}
	return FString::Join(Parts, TEXT("  ·  "));
}

const FCareerUnlock* CareerGear::FindKiteSizeUnlock(float SizeM2, const FCareerData& Data)
{
	return Data.Unlocks.FindByPredicate([SizeM2](const FCareerUnlock& U)
	{
		return U.Kind == ECareerUnlockKind::KiteSize && SizeM2 >= U.MinSizeM2 - 0.05f && SizeM2 <= U.MaxSizeM2 + 0.05f;
	});
}

const FCareerUnlock* CareerGear::FindRiderUnlock(ERiderCharacter Rider, const FCareerData& Data)
{
	return Data.Unlocks.FindByPredicate([Rider](const FCareerUnlock& U) { return U.Kind == ECareerUnlockKind::Rider && U.Rider == Rider; });
}

TArray<FCareerTierCard> CareerGear::TierCards(int32 InFollowers, const FCareerData& Data)
{
	TArray<FCareerTierCard> Cards;
	for (const FCareerTier& Tier : Data.Tiers)
	{
		FCareerTierCard& Card = Cards.AddDefaulted_GetRef();
		Card.Id = Tier.Id;
		Card.Title = Tier.Title;
		Card.Followers = Tier.Followers;
		Card.bReached = InFollowers >= Tier.Followers;
		Card.ToGo = FMath::Max(0, Tier.Followers - InFollowers);
		TArray<FString> Gifts;
		for (const FCareerUnlock& Unlock : Data.Unlocks)
		{
			if (Unlock.Source == ECareerUnlockSource::Tier && Unlock.SourceId == Tier.Id)
			{
				Gifts.Add(Unlock.Title.ToString());
			}
		}
		Card.Gifts = Gifts.Num() > 0 ? FString::Join(Gifts, TEXT(", ")) : FString(TEXT("Mags lends the shack's kit"));
	}
	// Lowest first, whatever order the data has them in; the first not reached is the next.
	Cards.StableSort([](const FCareerTierCard& A, const FCareerTierCard& B) { return A.Followers < B.Followers; });
	if (FCareerTierCard* Next = Cards.FindByPredicate([](const FCareerTierCard& C) { return !C.bReached; }))
	{
		Next->bNext = true;
	}
	return Cards;
}
