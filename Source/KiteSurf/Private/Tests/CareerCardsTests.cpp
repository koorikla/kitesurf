#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "BoardMovementComponent.h"
#include "Career/CareerCards.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerHUD.h"
#include "Career/CareerRules.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "KiteRiderPawn.h"
#include "KiteSurfHUD.h"
#include "KiteSurfUnits.h"
#include "UI/KiteSurfCareerMapWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfJumpGuide.h"
#include "UI/KiteSurfSaveGame.h"
#include "UI/KiteSurfShackWidget.h"
#include "UI/KiteSurfTouchInput.h"
#include "WindComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// Characters, cards, postcards and stamps (docs/story.md CR5): the line table's data, the queue's rules (one
// at a time, never in the air, nothing repeats, also across a save round trip), what offers a card, the
// postcards and the album, the Storm Pass, and where the card goes on a phone and a tablet. Nothing here
// writes the player's save: the subsystems' disk writes are off.

// Named, not anonymous, so a unity build cannot merge these with another file's helpers.
namespace CareerCardsTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	UCareerSubsystem* MakeCareer()
	{
		UCareerSubsystem* Career = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
		Career->SetWriteToDisk(false);
		Career->SetTravelEnabled(false);
		return Career;
	}

	/** Ticks the queue on the water until a card is on screen; null when none comes within Seconds. */
	const FCareerCard* WaitForCard(UCareerSubsystem* Career, float Seconds = 3.0f)
	{
		for (float T = 0.0f; T < Seconds; T += 0.05f)
		{
			if (const FCareerCard* Card = Career->TickCards(0.05f, true))
			{
				return Card;
			}
		}
		return nullptr;
	}

	/** Lets the card on screen run out. */
	void LetCardGo(UCareerSubsystem* Career)
	{
		for (int32 I = 0; I < 400 && !Career->GetCardQueue().GetShowing().IsNone(); ++I)
		{
			Career->TickCards(0.05f, true);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCardsData, "KiteSurf.Career.CardsDataEveryCardHasALineAndAPortrait", CareerCardsTest::Flags)

bool FKiteSurfCareerCardsData::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	const TArray<FCareerCard>& Cards = CareerCards::Cards();
	TestTrue(FString::Printf(TEXT("About 120 lines (%d)"), Cards.Num()), Cards.Num() >= 110 && Cards.Num() <= 140);

	// Every character has a name and a portrait texture.
	TSet<FName> CharacterIds;
	for (const FCareerCharacter& Who : CareerCards::Characters())
	{
		const FString Name = Who.Id.ToString();
		TestFalse(Name + TEXT(": the character's id is used once"), CharacterIds.Contains(Who.Id));
		CharacterIds.Add(Who.Id);
		TestFalse(Name + TEXT(": has a name"), Who.Name.IsEmpty());
		TestTrue(Name + TEXT(": the portrait's package exists (") + Who.PortraitPath() + TEXT(")"), FPackageName::DoesPackageExist(Who.PortraitPath()));
		const UTexture2D* Portrait = LoadObject<UTexture2D>(nullptr, *Who.PortraitPath());
		if (TestNotNull(*(Name + TEXT(": the portrait loads as a texture")), Portrait))
		{
			TestTrue(Name + TEXT(": the portrait is square"), Portrait->GetImportedSize().X == Portrait->GetImportedSize().Y && Portrait->GetImportedSize().X >= 128);
		}
	}

	TSet<FName> Ids;
	TSet<ECareerCardTrigger> Triggers;
	for (const FCareerCard& Card : Cards)
	{
		const FString Name = Card.Id.ToString();
		TestFalse(Name + TEXT(": has an id"), Card.Id.IsNone());
		TestFalse(Name + TEXT(": the id is used once"), Ids.Contains(Card.Id));
		Ids.Add(Card.Id);
		Triggers.Add(Card.Trigger);
		const FString Line = Card.Line.ToString();
		TestTrue(Name + TEXT(": has a line"), Line.Len() > 0);
		TestTrue(FString::Printf(TEXT("%s: at most %d characters (%d)"), *Name, CareerCards::MaxLineLength, Line.Len()), Line.Len() <= CareerCards::MaxLineLength);
		TestFalse(Name + TEXT(": one line"), Line.Contains(TEXT("\n")));
		TestTrue(Name + TEXT(": said by somebody with a portrait"), CharacterIds.Contains(Card.Character));
		TestTrue(Name + TEXT(": Buzz and the Rookie have no lines"), Card.Character != CareerCards::Buzz && Card.Character != CareerCards::Rookie);
		TestTrue(Name + TEXT(": found by its id"), CareerCards::FindCard(Card.Id) == &Card);
		// A context names something the career has.
		if (!Card.Context.IsNone())
		{
			const bool bKnown = Card.Trigger == ECareerCardTrigger::Tier ? Data.FindTier(Card.Context) != nullptr
				: (Card.Trigger == ECareerCardTrigger::SessionStart
					// A session's, or a stop's signature challenge run as one (CR9).
					? Data.FindSession(Card.Context) != nullptr
						|| Data.Stops.ContainsByPredicate([&Card](const FCareerStopDef& S) { return CareerCatalog::ChallengeSessionId(S) == Card.Context; })
					: Data.FindStop(Card.Context) != nullptr);
			TestTrue(Name + TEXT(": its context is in the catalogue (") + Card.Context.ToString() + TEXT(")"), bKnown);
		}
	}
	TestEqual(TEXT("Every trigger has a card"), Triggers.Num(), static_cast<int32>(ECareerCardTrigger::FinaleWon) + 1);

	// Every stop is greeted, stamped and has Brock's word on his record; every tier above the first has Pip's.
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		const FString Name = Stop.Id.ToString();
		TestNotNull(*(Name + TEXT(": an arrival card")), CareerCards::NextCard(ECareerCardTrigger::StopArrive, Stop.Id, TConstArrayView<FName>()));
		const FCareerCard* StampCard = CareerCards::NextCard(ECareerCardTrigger::Stamp, Stop.Id, TConstArrayView<FName>());
		TestTrue(Name + TEXT(": a stamp card of its own"), StampCard && StampCard->Context == Stop.Id);
		const FCareerCard* Record = CareerCards::NextCard(ECareerCardTrigger::RecordBeaten, Stop.Id, TConstArrayView<FName>());
		TestTrue(Name + TEXT(": Brock's card for his record"), Record && Record->Character == CareerCards::Brock);
		for (const FCareerSessionDef& Session : Stop.Sessions)
		{
			TestNotNull(*(Session.Id.ToString() + TEXT(": a session card")), CareerCards::NextCard(ECareerCardTrigger::SessionStart, Session.Id, TConstArrayView<FName>()));
		}
	}
	for (int32 I = 1; I < Data.Tiers.Num(); ++I)
	{
		const FCareerCard* Card = CareerCards::NextCard(ECareerCardTrigger::Tier, Data.Tiers[I].Id, TConstArrayView<FName>());
		TestTrue(Data.Tiers[I].Id.ToString() + TEXT(": Pip's card"), Card && Card->Character == CareerCards::Pip && Card->Context == Data.Tiers[I].Id);
	}
	TestNull(TEXT("The first tier is nothing to announce"), CareerCards::NextCard(ECareerCardTrigger::Tier, Data.Tiers[0].Id, TConstArrayView<FName>()));

	// Postcards: the bet and one per stop after the first, each with a picture and two short lines.
	TSet<FName> PostcardIds;
	for (const FCareerPostcard& Postcard : CareerCards::Postcards())
	{
		const FString Name = Postcard.Id.ToString();
		TestFalse(Name + TEXT(": the postcard's id is used once"), PostcardIds.Contains(Postcard.Id));
		PostcardIds.Add(Postcard.Id);
		TestTrue(Name + TEXT(": two lines of at most 80 characters"), !Postcard.Note1.IsEmpty() && !Postcard.Note2.IsEmpty()
			&& Postcard.Note1.ToString().Len() <= CareerCards::MaxLineLength && Postcard.Note2.ToString().Len() <= CareerCards::MaxLineLength);
		TestNotNull(*(Name + TEXT(": its picture's stop is in the catalogue")), Data.FindStop(Postcard.PictureStop));
		TestTrue(Name + TEXT(": sent from a stop of the catalogue, or there from the start"), Postcard.StopId.IsNone() || Data.FindStop(Postcard.StopId) != nullptr);
		TestTrue(Name + TEXT(": the picture's package exists (") + Postcard.PicturePath() + TEXT(")"), FPackageName::DoesPackageExist(Postcard.PicturePath()));
		TestNotNull(*(Name + TEXT(": the picture loads as a texture")), LoadObject<UTexture2D>(nullptr, *Postcard.PicturePath()));
	}
	for (int32 I = 1; I < Data.Stops.Num(); ++I)
	{
		const FName StopId = Data.Stops[I].Id;
		TestTrue(StopId.ToString() + TEXT(": has a postcard"), CareerCards::Postcards().ContainsByPredicate([StopId](const FCareerPostcard& P) { return P.StopId == StopId; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCardsQueue, "KiteSurf.Career.CardsQueueOneAtATimeAndNeverInTheAir", CareerCardsTest::Flags)

bool FKiteSurfCareerCardsQueue::RunTest(const FString& Parameters)
{
	const TArray<FCareerCard>& Cards = CareerCards::Cards();
	if (!TestTrue(TEXT("Cards to queue"), Cards.Num() >= 4))
	{
		return false;
	}
	const FName A = Cards[0].Id;
	const FName B = Cards[1].Id;
	const FName C = Cards[2].Id;
	const FName D = Cards[3].Id;
	const TArray<FName> NoneSeen;
	const float Dt = 1.0f / 60.0f;

	FCareerCardQueue Queue;
	TestEqual(TEXT("An empty queue shows nothing"), Queue.Tick(Dt, true), FName());
	TestFalse(TEXT("No id, no card"), Queue.Enqueue(NAME_None, NoneSeen));
	TestTrue(TEXT("A waits"), Queue.Enqueue(A, NoneSeen));
	TestFalse(TEXT("A is not queued twice"), Queue.Enqueue(A, NoneSeen));
	TestTrue(TEXT("B waits"), Queue.Enqueue(B, NoneSeen));
	TestFalse(TEXT("At most two wait: C is turned down"), Queue.Enqueue(C, NoneSeen));
	TestEqual(TEXT("Two waiting"), Queue.GetWaiting().Num(), FCareerCardQueue::MaxWaiting);

	// In the air nothing comes on screen, however long the jump.
	for (int32 I = 0; I < 600; ++I)
	{
		TestEqual(TEXT("In the air: nothing shown"), Queue.Tick(Dt, false), FName());
	}
	TestTrue(TEXT("In the air: nothing on screen"), Queue.GetShowing().IsNone());
	TestEqual(TEXT("and both still wait"), Queue.GetWaiting().Num(), 2);

	// On the water the first comes, alone.
	TestEqual(TEXT("On the water A comes on screen"), Queue.Tick(Dt, true), A);
	TestEqual(TEXT("A is the card on screen"), Queue.GetShowing(), A);
	TestFalse(TEXT("The card on screen is not queued again"), Queue.Enqueue(A, NoneSeen));
	TestEqual(TEXT("B waits its turn"), Queue.GetWaiting().Num(), 1);

	// The rider takes off half a second in: the card is off at once, and comes back after the landing.
	for (int32 I = 0; I < 30; ++I)
	{
		Queue.Tick(Dt, true);
	}
	Queue.Tick(Dt, false);
	TestTrue(TEXT("Take-off: the card is off the screen in that step"), Queue.GetShowing().IsNone());
	for (int32 I = 0; I < 200; ++I)
	{
		Queue.Tick(Dt, false);
		TestTrue(TEXT("Nothing on screen for the whole jump"), Queue.GetShowing().IsNone());
	}
	FName Back;
	for (int32 I = 0; I < 120 && Back.IsNone(); ++I)
	{
		Back = Queue.Tick(Dt, true);
	}
	TestEqual(TEXT("A had no time to be read: it comes back after the landing, before B"), Back, A);

	// It stays its time, then B after a gap; never two at once.
	const float Life = Queue.GetLife();
	TestTrue(FString::Printf(TEXT("A card stays at least three seconds (%.2f)"), Life), Life >= FCareerCardQueue::ShowSeconds);
	TestTrue(TEXT("A long line stays longer than a short one"), FCareerCardQueue::Duration(80) > FCareerCardQueue::Duration(20));
	float Shown = 0.0f;
	while (Queue.GetShowing() == A && Shown < 20.0f)
	{
		Queue.Tick(Dt, true);
		Shown += Dt;
	}
	TestTrue(FString::Printf(TEXT("A went after its time (%.2f s of %.2f)"), Shown, Life), FMath::IsNearlyEqual(Shown, Life, 0.1f));
	TestTrue(TEXT("A gap before the next"), Queue.GetShowing().IsNone());
	FName Next;
	float Gap = 0.0f;
	while (Next.IsNone() && Gap < 5.0f)
	{
		Next = Queue.Tick(Dt, true);
		Gap += Dt;
	}
	TestEqual(TEXT("Then B"), Next, B);
	TestTrue(FString::Printf(TEXT("after a pause (%.2f s)"), Gap), Gap >= FCareerCardQueue::GapSeconds - 0.05f);
	TestEqual(TEXT("Nothing waits behind it"), Queue.GetWaiting().Num(), 0);

	// A card read for a while is not brought back by a jump; a tap takes one off.
	for (int32 I = 0; I < 120; ++I)
	{
		Queue.Tick(Dt, true);
	}
	Queue.Tick(Dt, false);
	TestTrue(TEXT("B, read for two seconds, is gone at take-off"), Queue.GetShowing().IsNone() && Queue.GetWaiting().Num() == 0);
	Queue.Enqueue(C, NoneSeen);
	for (int32 I = 0; I < 120 && Queue.GetShowing().IsNone(); ++I)
	{
		Queue.Tick(Dt, true);
	}
	TestEqual(TEXT("C shows"), Queue.GetShowing(), C);
	Queue.Dismiss();
	TestTrue(TEXT("A tap puts it away"), Queue.GetShowing().IsNone());

	// A seen card is never queued.
	const TArray<FName> Seen = { D };
	TestFalse(TEXT("A seen card is turned down"), Queue.Enqueue(D, Seen));
	TestEqual(TEXT("PopWaiting on an empty queue"), Queue.PopWaiting(), FName());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCardsNoRepeat, "KiteSurf.Career.CardsSeenCardDoesNotRepeatAcrossASave", CareerCardsTest::Flags)

bool FKiteSurfCareerCardsNoRepeat::RunTest(const FString& Parameters)
{
	using namespace CareerCardsTest;
	using namespace CareerCatalog;
	UCareerSubsystem* Career = MakeCareer();

	// The stop's own lines come first, in the table's order, then the ones written for anywhere.
	const FCareerCard* First = CareerCards::NextCard(ECareerCardTrigger::GoalWarmUp, MirrorLagoon, Career->GetSave().SeenCards);
	if (!TestTrue(TEXT("Mirror Lagoon's warm-up line is Coco's"), First && First->Character == CareerCards::Coco && First->Context == MirrorLagoon))
	{
		return false;
	}
	TestTrue(TEXT("Offered"), Career->OfferCard(ECareerCardTrigger::GoalWarmUp, MirrorLagoon));
	TestFalse(TEXT("Not seen while it waits"), Career->IsCardSeen(First->Id));
	TestTrue(TEXT("It comes on screen on the water"), WaitForCard(Career) == First);
	TestTrue(TEXT("and is seen from then on"), Career->IsCardSeen(First->Id));
	LetCardGo(Career);
	TestFalse(TEXT("A seen card cannot be queued again"), Career->QueueCard(First->Id));

	// The same trigger again says something else.
	TestTrue(TEXT("The trigger has more to say"), Career->OfferCard(ECareerCardTrigger::GoalWarmUp, MirrorLagoon));
	const FCareerCard* Second = WaitForCard(Career);
	TestTrue(TEXT("A different card, one for anywhere"), Second && Second != First && Second->Context.IsNone());
	LetCardGo(Career);

	// The save round trip: what was seen stays seen in a new game.
	UKiteSurfSaveGame* SaveGame = NewObject<UKiteSurfSaveGame>();
	Career->WriteToSaveGame(*SaveGame);
	TestTrue(TEXT("The save holds both"), Second && SaveGame->Career.SeenCards.Contains(First->Id) && SaveGame->Career.SeenCards.Contains(Second->Id));
	UCareerSubsystem* Loaded = MakeCareer();
	Loaded->LoadFromSaveGame(*SaveGame);
	TestTrue(TEXT("Loaded: still seen"), Loaded->IsCardSeen(First->Id));
	TestFalse(TEXT("Loaded: the seen card cannot be queued"), Loaded->QueueCard(First->Id));
	TSet<FName> Played = { First->Id };
	if (Second)
	{
		Played.Add(Second->Id);
	}
	// Play the trigger out: every card once, none twice, then silence.
	for (int32 I = 0; I < 20 && Loaded->OfferCard(ECareerCardTrigger::GoalWarmUp, MirrorLagoon); ++I)
	{
		const FCareerCard* Card = WaitForCard(Loaded);
		if (!TestNotNull(TEXT("An offered card shows"), Card))
		{
			break;
		}
		TestFalse(Card->Id.ToString() + TEXT(": not played before"), Played.Contains(Card->Id));
		Played.Add(Card->Id);
		LetCardGo(Loaded);
	}
	TestFalse(TEXT("When every line has been said the trigger says nothing"), Loaded->OfferCard(ECareerCardTrigger::GoalWarmUp, MirrorLagoon));
	TestNull(TEXT("and nothing is on screen"), WaitForCard(Loaded, 2.0f));
	TestTrue(FString::Printf(TEXT("Mirror Lagoon's warm-up had its own line and the general ones (%d)"), Played.Num()), Played.Num() >= 3);

	// The console's card <id> shows a seen card again, for looking at it.
	TestTrue(TEXT("QueueCardAgain takes a seen card"), Loaded->QueueCardAgain(First->Id));
	TestTrue(TEXT("and it shows"), WaitForCard(Loaded) == First);

	// A reset of the progress forgets what was seen.
	Loaded->ResetProgress();
	TestFalse(TEXT("After a reset the card is new again"), Loaded->IsCardSeen(First->Id));
	TestTrue(TEXT("and nothing is left on screen"), Loaded->GetCardQueue().GetShowing().IsNone());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCardsTriggers, "KiteSurf.Career.CardsOfferedBySessionsGoalsAndResults", CareerCardsTest::Flags)

bool FKiteSurfCareerCardsTriggers::RunTest(const FString& Parameters)
{
	using namespace CareerCardsTest;
	using namespace CareerCatalog;
	const FCareerData& Data = CareerCatalog::Get();
	const FCareerStopDef* Stop = Data.FindStop(MirrorLagoon);
	if (!TestTrue(TEXT("Mirror Lagoon with sessions"), Stop && Stop->Sessions.Num() > 0 && Stop->Sessions[0].Goals.Num() > 0))
	{
		return false;
	}
	UCareerSubsystem* Career = MakeCareer();

	// The first session ever: the season's card, then the stop's welcome (two wait; the session's own is turned down).
	Career->NotifySessionStarted(Stop->Id, Stop->Sessions[0].Id);
	const FCareerCard* Season = WaitForCard(Career);
	TestTrue(TEXT("The season opens with Mags"), Season && Season->Trigger == ECareerCardTrigger::SeasonStart && Season->Character == CareerCards::Mags);
	LetCardGo(Career);
	const FCareerCard* Arrive = WaitForCard(Career);
	TestTrue(TEXT("then the crew lead's welcome"), Arrive && Arrive->Trigger == ECareerCardTrigger::StopArrive && Arrive->Character == CareerCards::Coco);
	LetCardGo(Career);
	TestNull(TEXT("and no third"), WaitForCard(Career, 2.0f));

	// The next start: the season is not opened twice; the session's own line comes.
	Career->NotifySessionStarted(Stop->Id, Stop->Sessions[0].Id);
	TArray<ECareerCardTrigger> Got;
	for (int32 I = 0; I < 2; ++I)
	{
		if (const FCareerCard* Card = WaitForCard(Career))
		{
			Got.Add(Card->Trigger);
			TestTrue(TEXT("Nothing already said"), Card != Season && Card != Arrive);
			LetCardGo(Career);
		}
	}
	TestTrue(TEXT("The second start: the stop again, and the session's line"), Got.Num() == 2 && Got[0] == ECareerCardTrigger::StopArrive && Got[1] == ECareerCardTrigger::SessionStart);

	// A goal banked: its tier's card for the stop.
	const FCareerGoal& Goal = Stop->Sessions[0].Goals[0];
	TestTrue(TEXT("The goal banks"), Career->BankGoal(Goal.Id));
	const FCareerCard* GoalCard = WaitForCard(Career);
	TestTrue(TEXT("and the stop's lead says so"), GoalCard && GoalCard->Trigger == CareerCards::GoalTrigger(Goal.Tier) && GoalCard->Context == Stop->Id);
	LetCardGo(Career);
	TestFalse(TEXT("Banking it again says nothing"), Career->BankGoal(Goal.Id));
	TestNull(TEXT("(no card)"), WaitForCard(Career, 2.0f));

	// A crash is the least of things: said only when nothing else waits.
	Career->NotifyCrash(Stop->Id);
	const FCareerCard* CrashCard = WaitForCard(Career);
	TestTrue(TEXT("A crash has its line"), CrashCard && CrashCard->Trigger == ECareerCardTrigger::Crash);
	Career->NotifyCrash(Stop->Id);
	TestEqual(TEXT("A second crash while one is on screen queues nothing"), Career->GetCardQueue().GetWaiting().Num(), 0);
	LetCardGo(Career);

	// The results card's line: what still waits first, else the stop's word on the run; each once.
	TestEqual(TEXT("A new best or two goals is a great run"), CareerCards::ResultTrigger(2, false), ECareerCardTrigger::ResultGreat);
	TestEqual(TEXT("so is a new best alone"), CareerCards::ResultTrigger(0, true), ECareerCardTrigger::ResultGreat);
	TestEqual(TEXT("One goal is a good run"), CareerCards::ResultTrigger(1, false), ECareerCardTrigger::ResultGood);
	TestEqual(TEXT("Nothing banked is a quiet one"), CareerCards::ResultTrigger(0, false), ECareerCardTrigger::ResultQuiet);
	TestTrue(TEXT("A session's brief suits the water, not the results"), !CareerCards::SuitsResults(ECareerCardTrigger::SessionStart) && !CareerCards::SuitsResults(ECareerCardTrigger::StopArrive)
		&& !CareerCards::SuitsResults(ECareerCardTrigger::Crash) && CareerCards::SuitsResults(ECareerCardTrigger::Tier) && CareerCards::SuitsResults(ECareerCardTrigger::GoalSick));
	TestTrue(TEXT("A welcome waits"), Career->OfferCard(ECareerCardTrigger::StopArrive, Stop->Id));
	TestTrue(TEXT("A tier card waits behind it"), Career->OfferCard(ECareerCardTrigger::Tier, FName(TEXT("LocalHero"))));
	const FCareerCard* Waiting = Career->TakeResultsCard(Stop->Id, 0, false);
	TestTrue(TEXT("The results line is the news that waited, not the welcome"), Waiting && Waiting->Trigger == ECareerCardTrigger::Tier && Career->IsCardSeen(Waiting->Id));
	TestEqual(TEXT("The welcome still waits for the water"), Career->GetCardQueue().GetWaiting().Num(), 1);
	Career->ClearCards();
	const FCareerCard* Quiet = Career->TakeResultsCard(Stop->Id, 0, false);
	TestTrue(TEXT("A quiet run: Coco's word"), Quiet && Quiet->Trigger == ECareerCardTrigger::ResultQuiet && Quiet->Character == CareerCards::Coco);
	const FCareerCard* Quiet2 = Career->TakeResultsCard(Stop->Id, 0, false);
	TestTrue(TEXT("The next quiet run says something else"), Quiet2 && Quiet2 != Quiet && Quiet2->Trigger == ECareerCardTrigger::ResultQuiet);
	const FCareerCard* Great = Career->TakeResultsCard(Stop->Id, 2, true);
	TestTrue(TEXT("A great run has its own"), Great && Great->Trigger == ECareerCardTrigger::ResultGreat);
	TestEqual(TEXT("One line of text for the card"), CareerCards::OneLine(*Quiet), FString::Printf(TEXT("COCO  ·  %s"), *Quiet->Line.ToString()));
	int32 Lines = 2;
	while (Lines < 40 && Career->TakeResultsCard(Stop->Id, 0, false))
	{
		++Lines;
	}
	TestTrue(FString::Printf(TEXT("The quiet lines run out and are not said twice (%d)"), Lines), Lines >= 3 && Lines < 40);

	// The fifth goal at the stop: the road's card for the stop it opens, when there is one to open.
	UCareerSubsystem* Road = MakeCareer();
	TArray<FName> GoalIds;
	for (const FCareerSessionDef& Session : Stop->Sessions)
	{
		for (const FCareerGoal& G : Session.Goals)
		{
			GoalIds.Add(G.Id);
		}
	}
	if (TestTrue(TEXT("Mirror Lagoon has five goals"), GoalIds.Num() >= Data.GoalsToOpenNext))
	{
		for (int32 I = 0; I < Data.GoalsToOpenNext; ++I)
		{
			Road->ClearCards();
			Road->BankGoal(GoalIds[I]);
		}
		const int32 At = Data.Stops.IndexOfByPredicate([Stop](const FCareerStopDef& S) { return S.Id == Stop->Id; });
		const FCareerStopDef* NextStop = nullptr;
		for (int32 I = At + 1; I < Data.Stops.Num() && !NextStop; ++I)
		{
			NextStop = Data.Stops[I].IsPlayable() ? &Data.Stops[I] : nullptr;
		}
		const FCareerCard* RoadCard = CareerCards::FindCard(Road->GetCardQueue().GetWaiting().Num() > 0 ? Road->GetCardQueue().GetWaiting()[0] : NAME_None);
		if (NextStop)
		{
			TestTrue(TEXT("The fifth goal: the road's card first"), RoadCard && RoadCard->Trigger == ECareerCardTrigger::RoadOpen);
		}
		else
		{
			TestTrue(TEXT("No stop to open yet: no road card"), !RoadCard || RoadCard->Trigger != ECareerCardTrigger::RoadOpen);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerPostcards, "KiteSurf.Career.PostcardsArriveOnceAndFillTheAlbum", CareerCardsTest::Flags)

bool FKiteSurfCareerPostcards::RunTest(const FString& Parameters)
{
	using namespace CareerCardsTest;
	using namespace CareerCatalog;
	const FCareerData& Data = CareerCatalog::Get();
	UCareerSubsystem* Career = MakeCareer();
	const int32 Total = CareerCards::Postcards().Num();

	// A new save: the bet is in the post, the album is empty.
	const FCareerPostcard* Bet = Career->GetArrivalPostcard();
	if (!TestTrue(TEXT("The first postcard is the bet"), Bet && Bet->Id == CareerCards::BetPostcard))
	{
		return false;
	}
	TestEqual(TEXT("An empty album"), CareerCards::AlbumText(Career->GetSave(), Data).ToString(), FString::Printf(TEXT("POSTCARDS 0 / %d"), Total));
	for (const FCareerAlbumEntry& Entry : CareerCards::BuildAlbum(Career->GetSave(), Data))
	{
		TestFalse(TEXT("Nothing kept yet"), Entry.bInAlbum);
	}
	TestTrue(TEXT("Shown: it goes in the album"), Career->MarkPostcardSeen(Bet->Id));
	TestFalse(TEXT("Once"), Career->MarkPostcardSeen(Bet->Id));
	TestFalse(TEXT("An unknown postcard is not kept"), Career->MarkPostcardSeen(TEXT("NoSuchPostcard")));
	TestEqual(TEXT("One kept"), CareerCards::AlbumText(Career->GetSave(), Data).ToString(), FString::Printf(TEXT("POSTCARDS 1 / %d"), Total));

	// A stop's postcard is sent when the stop is open, and only for a stop on the road.
	for (const FCareerPostcard& Postcard : CareerCards::Postcards())
	{
		if (Postcard.StopId.IsNone())
		{
			continue;
		}
		const FCareerStopDef* Stop = Data.FindStop(Postcard.StopId);
		const bool bOpen = Stop && Stop->IsPlayable() && Career->IsStopOpen(Stop->Id);
		TestEqual(Postcard.Id.ToString() + TEXT(": in the post exactly when its stop is open"), CareerCards::IsPostcardEarned(Career->GetSave(), Postcard, Data), bOpen);
	}
	const FCareerPostcard* Lagoon = CareerCards::FindPostcard(MirrorLagoon);
	// Shack Bay is home (the bet is its postcard); Mirror Lagoon's arrives once five goals there open it.
	TestTrue(TEXT("A new save: Mirror Lagoon is locked, its postcard not in the post"), Lagoon && !CareerCards::IsPostcardEarned(Career->GetSave(), *Lagoon, Data));
	int32 Banked = 0;
	for (const FCareerSessionDef& Session : Data.FindStop(ShackBay)->Sessions)
	{
		for (const FCareerGoal& Goal : Session.Goals)
		{
			if (Banked < Data.GoalsToOpenNext && Career->BankGoal(Goal.Id))
			{
				++Banked;
			}
		}
	}
	if (TestTrue(TEXT("Five goals at Shack Bay open Mirror Lagoon: its postcard is next"), Lagoon && Career->GetArrivalPostcard() == Lagoon))
	{
		Career->MarkPostcardSeen(Lagoon->Id);
	}
	const FCareerPostcard* Storm = CareerCards::FindPostcard(Stormbreak);
	TestTrue(TEXT("Stormbreak's is not in the post: the finale is locked"), Storm && !CareerCards::IsPostcardEarned(Career->GetSave(), *Storm, Data));
	const FCareerPostcard* After = Career->GetArrivalPostcard();
	TestTrue(TEXT("Nothing more arrives than what is open"), !After || CareerCards::IsPostcardEarned(Career->GetSave(), *After, Data));

	// The save round trip: the album keeps its cards and they do not arrive again.
	UKiteSurfSaveGame* SaveGame = NewObject<UKiteSurfSaveGame>();
	Career->WriteToSaveGame(*SaveGame);
	UCareerSubsystem* Loaded = MakeCareer();
	Loaded->LoadFromSaveGame(*SaveGame);
	const TArray<FCareerAlbumEntry> Album = CareerCards::BuildAlbum(Loaded->GetSave(), Data);
	TestEqual(TEXT("A place for every postcard"), Album.Num(), Total);
	for (const FCareerAlbumEntry& Entry : Album)
	{
		const bool bExpected = Entry.Postcard->Id == CareerCards::BetPostcard || Entry.Postcard->Id == MirrorLagoon;
		TestEqual(Entry.Postcard->Id.ToString() + TEXT(": kept after loading exactly if it was shown"), Entry.bInAlbum, bExpected);
	}
	const FCareerPostcard* Again = Loaded->GetArrivalPostcard();
	TestTrue(TEXT("Loaded: neither arrives again"), !Again || (Again->Id != CareerCards::BetPostcard && Again->Id != MirrorLagoon));

	// The Storm Pass: a slot per stop but the finale, stamped from the save.
	TArray<FCareerPassSlot> Pass = CareerCards::BuildPass(Loaded->GetSave(), Data);
	TestEqual(TEXT("A slot per stop that gives a stamp"), Pass.Num(), Data.Stops.Num() - 1);
	int32 OnRoad = 0;
	for (const FCareerPassSlot& Slot : Pass)
	{
		TestFalse(Slot.StopId.ToString() + TEXT(": no stamp on a new save"), Slot.bStamped);
		TestEqual(Slot.StopId.ToString() + TEXT(": a two-letter mark"), Slot.Short.Len(), 2);
		TestTrue(Slot.StopId.ToString() + TEXT(": not the finale"), Slot.StopId != Stormbreak);
		OnRoad += Slot.bOnRoad ? 1 : 0;
	}
	TestEqual(TEXT("The slots on the road are the road's stamps"), OnRoad, CareerMap::StampsOnRoad(Data));
	TestEqual(TEXT("The pass's line"), CareerCards::PassText(Loaded->GetSave(), Data).ToString(), FString::Printf(TEXT("STORM PASS 0 / %d"), OnRoad));
	FCareerSave Stamped = Loaded->GetSave();
	Stamped.FindOrAddStop(MirrorLagoon).bStamp = true;
	Pass = CareerCards::BuildPass(Stamped, Data);
	const FCareerPassSlot* LagoonSlot = Pass.FindByPredicate([](const FCareerPassSlot& S) { return S.StopId == CareerCatalog::MirrorLagoon; });
	TestTrue(TEXT("Mirror Lagoon's slot is stamped, marked ML"), LagoonSlot && LagoonSlot->bStamped && LagoonSlot->Short == TEXT("ML"));
	TestEqual(TEXT("and the line counts it"), CareerCards::PassText(Stamped, Data).ToString(), FString::Printf(TEXT("STORM PASS 1 / %d"), OnRoad));
	const TArray<FCareerAlbumEntry> StampedAlbum = CareerCards::BuildAlbum(Stamped, Data);
	const FCareerAlbumEntry* LagoonEntry = StampedAlbum.FindByPredicate([](const FCareerAlbumEntry& E) { return E.Postcard->Id == CareerCatalog::MirrorLagoon; });
	TestTrue(TEXT("Its postcard carries the stamp"), LagoonEntry && LagoonEntry->bStamp);

	// The map shows the postcard that arrived, once; the shack's POSTCARDS opens the album.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World))
	{
		return false;
	}
	if (GEngine)
	{
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	}
	ON_SCOPE_EXIT
	{
		if (GEngine)
		{
			GEngine->DestroyWorldContext(World);
		}
		World->DestroyWorld(false);
	};
	UCareerSubsystem* Fresh = MakeCareer();
	UKiteSurfCareerMapWidget* Map = CreateWidget<UKiteSurfCareerMapWidget>(World, UKiteSurfCareerMapWidget::StaticClass());
	UKiteSurfCareerMapWidget* MapAgain = CreateWidget<UKiteSurfCareerMapWidget>(World, UKiteSurfCareerMapWidget::StaticClass());
	UKiteSurfShackWidget* Shack = CreateWidget<UKiteSurfShackWidget>(World, UKiteSurfShackWidget::StaticClass());
	if (!TestTrue(TEXT("The map and the shack"), Map && MapAgain && Shack))
	{
		return false;
	}
	Map->SetCareerSubsystem(Fresh);
	Map->Refresh();
	TestEqual(TEXT("The map opens with the bet's postcard over it"), Map->GetArrivalPostcardId(), CareerCards::BetPostcard);
	Map->Refresh();
	TestEqual(TEXT("It stays until it is put away"), Map->GetArrivalPostcardId(), CareerCards::BetPostcard);
	TestFalse(TEXT("Not in the album while it is up"), Fresh->GetSave().SeenPostcards.Contains(CareerCards::BetPostcard));
	Map->DismissPostcard();
	TestTrue(TEXT("Dismissed: off the map"), Map->GetArrivalPostcardId().IsNone());
	TestTrue(TEXT("and in the album"), Fresh->GetSave().SeenPostcards.Contains(CareerCards::BetPostcard));
	Map->Refresh();
	TestTrue(TEXT("One postcard per opening: the next waits for the next"), Map->GetArrivalPostcardId().IsNone());
	// Shack Bay, home, has the bet for its postcard; Mirror Lagoon's waits for five goals there.
	int32 ShackBanked = 0;
	for (const FCareerSessionDef& Session : CareerCatalog::Get().FindStop(CareerCatalog::ShackBay)->Sessions)
	{
		for (const FCareerGoal& Goal : Session.Goals)
		{
			if (ShackBanked < CareerCatalog::Get().GoalsToOpenNext && Fresh->BankGoal(Goal.Id))
			{
				++ShackBanked;
			}
		}
	}
	MapAgain->SetCareerSubsystem(Fresh);
	MapAgain->Refresh();
	TestEqual(TEXT("The next opening shows Mirror Lagoon's"), MapAgain->GetArrivalPostcardId(), CareerCatalog::MirrorLagoon);

	Shack->SetCareerSubsystem(Fresh);
	const TArray<FString> Names = Shack->GetMenuItemNames();
	TestTrue(TEXT("The shack: TIPS, GEAR, POSTCARDS, BACK"), Names.Num() == 4 && Names[0] == TEXT("TIPS") && Names[1] == TEXT("GEAR") && Names[2] == TEXT("POSTCARDS") && Names[3] == TEXT("BACK"));
	TestEqual(TEXT("The album's count"), Shack->GetAlbumText().ToString(), FString::Printf(TEXT("POSTCARDS 1 / %d"), Total));
	Shack->GetNavigator().Select(2);
	Shack->GetNavigator().HandleKey(EKeys::Enter);
	TestTrue(TEXT("POSTCARDS opens the album"), Shack->IsAlbumOpen());
	TestTrue(TEXT("whose only item is BACK"), Shack->GetMenuItemNames().Num() == 1 && Shack->GetMenuItemNames()[0] == TEXT("BACK"));
	Shack->Close();
	TestFalse(TEXT("BACK on the album comes back to the hub"), Shack->IsAlbumOpen());
	TestEqual(TEXT("with its four items"), Shack->GetMenuItemNames().Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCardsOnTheHUD, "KiteSurf.Career.CardsOnTheHUDNeverInTheAir", CareerCardsTest::Flags)

bool FKiteSurfCareerCardsOnTheHUD::RunTest(const FString& Parameters)
{
	using namespace CareerCardsTest;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World))
	{
		return false;
	}
	if (GEngine)
	{
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	}
	ON_SCOPE_EXIT
	{
		if (GEngine)
		{
			GEngine->DestroyWorldContext(World);
		}
		World->DestroyWorld(false);
	};
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AKiteSurfHUD* HUD = World->SpawnActor<AKiteSurfHUD>();
	AKiteRiderPawn* Rider = World->SpawnActor<AKiteRiderPawn>();
	UCareerSubsystem* Career = MakeCareer();
	const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::MirrorLagoon);
	if (!TestTrue(TEXT("Controller, HUD, rider, career and Mirror Lagoon"), PC && HUD && Rider && Career && Stop && Stop->Sessions.Num() >= 1))
	{
		return false;
	}
	PC->SetPlayerState(World->SpawnActor<APlayerState>());
	HUD->PlayerOwner = PC;
	PC->MyHUD = HUD;
	PC->Possess(Rider);
	Rider->bInterpolateRendering = false;
	if (UWindComponent* Wind = Rider->GetWind())
	{
		Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(20.0f), 0.0f, 0.0f);
		Wind->GustStrength = 0.0f;
		Wind->DirectionDriftDeg = 0.0f;
	}
	FCareerSessionDef Session = Stop->Sessions[0];
	Session.BatterySeconds = 9.0f;

	HUD->UpdateCareerLayer(0.016f);
	TestFalse(TEXT("Free ride: no character card"), HUD->GetCharacterCardView().bVisible);

	ACareerSessionDirector* Director = ACareerSessionDirector::StartInWorld(World, *Stop, Session, Rider, Career);
	UBoardMovementComponent* Board = Rider->GetBoardMovement();
	if (!TestTrue(TEXT("The session starts"), Director && Board))
	{
		return false;
	}
	const float Dt = 1.0f / 60.0f;
	// The rider is held in the air for the first second and a half: the season's card waits for the water.
	bool bShownInTheAir = false;
	for (int32 I = 0; I < 90; ++I)
	{
		Board->SetBoardState(EBoardState::Airborne);
		HUD->UpdateCareerLayer(Dt);
		bShownInTheAir = bShownInTheAir || HUD->GetCharacterCardView().bVisible;
	}
	TestFalse(TEXT("In the air no card comes on screen"), bShownInTheAir);
	TestTrue(TEXT("It waits"), Career->GetCardQueue().GetWaiting().Num() > 0);

	// Down: the card comes, with its name, its line and a portrait to draw.
	Board->SetBoardState(EBoardState::Planing);
	for (int32 I = 0; I < 30 && !HUD->GetCharacterCardView().bVisible; ++I)
	{
		HUD->UpdateCareerLayer(Dt);
	}
	const FCareerCharacterCardView Shown = HUD->GetCharacterCardView();
	if (TestTrue(TEXT("On the water the card comes on screen"), Shown.bVisible))
	{
		const FCareerCard* Card = CareerCards::FindCard(Shown.CardId);
		TestTrue(TEXT("It is the season's first card, Mags's"), Card && Card->Trigger == ECareerCardTrigger::SeasonStart && Shown.Name == TEXT("Mags"));
		TestTrue(TEXT("with its line"), Card && Shown.Line == Card->Line.ToString() && Shown.Line.Len() <= CareerCards::MaxLineLength);
		TestTrue(TEXT("and it is marked seen"), Career->IsCardSeen(Shown.CardId));
	}
	// A take-off: gone in the same frame, and nothing shows for the whole flight.
	Board->SetBoardState(EBoardState::Airborne);
	HUD->UpdateCareerLayer(Dt);
	TestFalse(TEXT("Take-off: the card is gone at once"), HUD->GetCharacterCardView().bVisible);
	for (int32 I = 0; I < 240; ++I)
	{
		HUD->UpdateCareerLayer(Dt);
		bShownInTheAir = bShownInTheAir || HUD->GetCharacterCardView().bVisible;
	}
	TestFalse(TEXT("Nothing shows during the flight"), bShownInTheAir);

	// The run to its end on the water: never more than one card, and each card once.
	Board->SetBoardState(EBoardState::Planing);
	TArray<FName> Order;
	for (int32 I = 0; I < 30 * 60 && Director->GetPhase() != ECareerSessionPhase::Finished; ++I)
	{
		Rider->Tick(Dt);
		Director->UpdateSession(Dt);
		HUD->UpdateCareerLayer(Dt);
		const FCareerCharacterCardView& View = HUD->GetCharacterCardView();
		if (View.bVisible)
		{
			TestFalse(TEXT("A card on screen while the board is in the air"), Board->GetBoardState() == EBoardState::Airborne);
			if (Order.Num() == 0 || Order.Last() != View.CardId)
			{
				Order.Add(View.CardId);
			}
		}
	}
	TSet<FName> Unique(Order);
	TestEqual(FString::Printf(TEXT("No card came twice (%d shown)"), Order.Num()), Unique.Num(), Order.Num());
	TestTrue(TEXT("The season's card came back after the jump and the stop's welcome followed"), Order.Num() >= 2);

	// The battery is dead: the results card has the screen and carries one character line; no card beside it.
	if (TestEqual(TEXT("The battery dies"), Director->GetPhase(), ECareerSessionPhase::Finished))
	{
		Board->SetBoardState(EBoardState::Planing);
		HUD->UpdateCareerLayer(Dt);
		HUD->UpdateCareerLayer(Dt);
		const FCareerHUDView& View = HUD->GetCareerView();
		TestTrue(TEXT("The results card is up"), View.bCard);
		TestFalse(TEXT("No character card beside it"), HUD->GetCharacterCardView().bVisible);
		TestFalse(TEXT("It carries a character's line"), View.CardCharacterLine.IsEmpty());
		TestFalse(TEXT("with a name"), View.CardCharacterName.IsEmpty());
		TestTrue(TEXT("of at most 80 characters"), View.CardCharacterLine.Len() <= CareerCards::MaxLineLength);
		TestTrue(TEXT("among the card's lines"), View.CardLines().Contains(View.CardCharacterLine));
		const FString Line = View.CardCharacterLine;
		for (int32 I = 0; I < 60; ++I)
		{
			HUD->UpdateCareerLayer(Dt);
		}
		TestEqual(TEXT("The line stays the same while the card is up"), HUD->GetCareerView().CardCharacterLine, Line);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCardsLayout, "KiteSurf.Career.CardsKeepClearOnPhoneAndTablet", CareerCardsTest::Flags)

bool FKiteSurfCareerCardsLayout::RunTest(const FString& Parameters)
{
	// As AKiteSurfHUD lays a frame out (KiteSurf.HUD.JumpGuide.ClearOfTouchControls): the Canvas inside the
	// platform's safe zone, the touch controls' boxes in Reserved.
	struct FCase { const TCHAR* Name; FVector2D View; FVector4f Insets; float UnitsPerMm; float PixelsPerUnit; bool bTouch; };
	const FCase Cases[] = {
		{ TEXT("iPhone 17 Pro, 2622x1206"), FVector2D(874.0, 402.0), FVector4f(59.0f, 0.0f, 59.0f, 21.0f), KiteTouch::UnitsPerMm(460.0f, 3.0f), 3.0f, true },
		{ TEXT("iPad Pro 13, 2752x2064"), FVector2D(1376.0, 1032.0), FVector4f(0.0f, 24.0f, 0.0f, 20.0f), KiteTouch::UnitsPerMm(264.0f, 2.0f), 2.0f, true },
		{ TEXT("desktop, 1920x1080"), FVector2D(1920.0, 1080.0), FVector4f(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, 1.0f, false },
	};
	// The session's row at the top, to keep clear of.
	FCareerHUDInput RowInput;
	RowInput.Phase = ECareerSessionPhase::Running;
	RowInput.BatteryLeft = 100.0f;
	RowInput.BatterySeconds = 150.0f;
	RowInput.Goals.SetNum(4);
	const FCareerHUDView RowView = CareerHUD::BuildView(RowInput);

	for (const FCase& Case : Cases)
	{
		const float P = Case.PixelsPerUnit;
		const FVector4f& In = Case.Insets;
		const FMargin SafePx(In.X * P, In.Y * P, In.Z * P, In.W * P);
		const FVector2D Canvas = Case.View * P - FVector2D(SafePx.Left + SafePx.Right, SafePx.Top + SafePx.Bottom);
		FKiteHUDLayout Layout = FKiteHUDLayout::Compute(Canvas, SafePx, Case.bTouch);
		if (Case.bTouch)
		{
			FKiteTouchModel Touch;
			Touch.SetLayout(KiteTouch::ComputeLayout(Case.View, In, Case.UnitsPerMm, KiteTouch::HUDCanvasToView(Layout.Safe.Min, Canvas, Case.View, In, P)));
			TArray<FBox2D> KeepOut;
			for (const FBox2D& Box : KiteTouch::GaugeKeepOutBoxes(Touch))
			{
				KeepOut.Add(FBox2D(KiteTouch::ViewToHUDCanvas(Box.Min, Canvas, Case.View, In, P), KiteTouch::ViewToHUDCanvas(Box.Max, Canvas, Case.View, In, P)));
			}
			Layout = FKiteHUDLayout::Compute(Canvas, SafePx, true, 1.0f, KeepOut);
			Layout.Reserved = KeepOut;
			for (const FBox2D& Box : KiteTouch::ReservedBoxes(Touch))
			{
				Layout.Reserved.Add(FBox2D(KiteTouch::ViewToHUDCanvas(Box.Min, Canvas, Case.View, In, P), KiteTouch::ViewToHUDCanvas(Box.Max, Canvas, Case.View, In, P)));
			}
		}
		const FString Name(Case.Name);
		const FCareerRowGeometry Row = CareerHUD::ComputeRow(RowView, Layout);
		// The jump guide's pill at its largest (KiteSurf.HUD.JumpGuide.ClearOfTouchControls' measure).
		const FBox2D Guide = KiteJumpGuide::Place(Layout, KiteJumpGuide::ContentSize(Layout, FVector2D(Layout.Px(26.0f * 13.0f), Layout.Px(26.0f))));
		// The trick card and the jump readout: the centre stack, from under the row down (AKiteSurfHUD::DrawCentreStack's band).
		const float StackTop = (Row.IsValid() ? static_cast<float>(Row.Box.Max.Y) : Layout.TopY) + Layout.Px(10.0f);
		const FBox2D TrickCard(FVector2D(0.0, StackTop), FVector2D(Canvas.X, StackTop + Layout.Px(220.0f)));

		// Every card of the table.
		float Narrowest = 1e9f;
		float Smallest = 1e9f;
		float Largest = 0.0f;
		float Leftmost = 1e9f;
		for (const FCareerCard& Card : CareerCards::Cards())
		{
			const FCareerCharacterCardView View = CareerHUD::BuildCharacterCard(&Card, 1.0f, 4.0f);
			{
				const FCareerCharacterCardGeometry G = CareerHUD::ComputeCharacterCard(View, Layout);
				const FString Where = Name + TEXT(", ") + Card.Id.ToString();
				if (!TestTrue(Where + TEXT(": the card is laid out"), G.IsValid()))
				{
					continue;
				}
				const FBox2D& Box = G.Box;
				TestTrue(Where + TEXT(": inside the safe area"), Box.Min.X >= Layout.Safe.Min.X - 0.5 && Box.Max.X <= Layout.Safe.Max.X + 0.5 && Box.Min.Y >= Layout.Safe.Min.Y && Box.Max.Y <= Layout.Safe.Max.Y + 0.5);
				TestFalse(Where + TEXT(": clear of the touch controls"), Layout.OverlapsReserved(Box));
				TestFalse(Where + TEXT(": clear of the battery row"), Row.IsValid() && Row.Box.Intersect(Box));
				TestFalse(Where + TEXT(": clear of the trick card's place"), TrickCard.Intersect(Box) && TrickCard.Overlap(Box).GetArea() > 1.0);
				TestFalse(Where + TEXT(": clear of the jump guide's pill"), Guide.Intersect(Box) && Guide.Overlap(Box).GetArea() > 1.0);
				TestTrue(Where + TEXT(": left of the rider's column"), Box.Max.X <= 0.5 * Canvas.X - Layout.Px(CareerHUD::CharacterCardRiderGap) + 0.5);
				TestTrue(Where + TEXT(": above the jump guide's row"), Box.Max.Y <= Guide.Min.Y + 0.5);
				for (const FBox2D& Gauge : Layout.GetGaugeBoxes())
				{
					TestFalse(Where + TEXT(": clear of the gauges"), Gauge.Intersect(Box) && Gauge.Overlap(Box).GetArea() > 1.0);
				}
				TestTrue(Where + TEXT(": below the middle of the screen"), Box.Min.Y > 0.5 * Canvas.Y);
				// A phone lifts its small type (FKiteHUDLayout::TypeLift) and may wrap to a third row rather than shrink.
				const int32 MaxRows = Layout.TypeLift > 0.0f ? 3 : 2;
				TestTrue(Where + FString::Printf(TEXT(": small (%.0f x %.0f px)"), Box.GetSize().X, Box.GetSize().Y), Box.GetSize().X <= 0.5 * Canvas.X && Box.GetSize().Y <= (MaxRows == 3 ? 0.17 : 0.14) * Canvas.Y);
				TestTrue(Where + FString::Printf(TEXT(": one to %d rows"), MaxRows), G.Rows.Num() >= 1 && G.Rows.Num() <= MaxRows);
				TestEqual(Where + TEXT(": the rows are the whole line"), FString::Join(G.Rows, TEXT(" ")), View.Line);
				for (const FString& RowText : G.Rows)
				{
					const float RowW = static_cast<float>(KiteHUDDraw::TextSize(RowText, G.RowSize, EKiteHUDFont::Regular).X);
					TestTrue(Where + TEXT(": the row fits in the card"), G.NameAt.X + RowW <= Box.Max.X + 0.5);
				}
				TestTrue(Where + TEXT(": the portrait is inside the card"), G.PortraitCentre.X - G.PortraitRadius >= Box.Min.X && G.PortraitCentre.Y - G.PortraitRadius >= Box.Min.Y - 0.5
					&& G.PortraitCentre.Y + G.PortraitRadius <= Box.Max.Y + 0.5 && G.PortraitCentre.X + G.PortraitRadius < G.NameAt.X);
				Narrowest = FMath::Min(Narrowest, static_cast<float>(Box.GetSize().X));
				Leftmost = FMath::Min(Leftmost, static_cast<float>(Box.Min.X));
				Smallest = FMath::Min(Smallest, G.RowSize);
				Largest = FMath::Max(Largest, G.RowSize);
			}
		}
		// Readable: lines are drawn at the HUD's body size; the longest may shrink to fit two rows, but never
		// below the captions around it (the size every line had before 2026-12-07).
		TestTrue(Name + FString::Printf(TEXT(": the smallest line is readable (%.1f px at scale %.2f)"), Smallest, Layout.Scale),
			Smallest >= FMath::RoundToFloat(Layout.Type(KiteHUDType::Caption)) - 1.0f);
		TestTrue(Name + FString::Printf(TEXT(": most lines are at body size (largest %.1f px)"), Largest), Largest >= FMath::RoundToFloat(Layout.Type(KiteHUDType::Body)) - 0.5f);
		if (Case.bTouch)
		{
			TestTrue(Name + FString::Printf(TEXT(": the smallest line is at least %.1f pt (%.1f)"), KiteHUDType::PhoneMinCaptionPt, Smallest / P), Smallest / P >= KiteHUDType::PhoneMinCaptionPt - 0.35f);
		}
		AddInfo(FString::Printf(TEXT("%s: canvas %.0fx%.0f, scale %.2f, smallest line %.1f px, narrowest card %.0f px, leftmost edge %.0f, guide top %.0f, alert bottom %.0f, trick card to %.0f"),
			*Name, Canvas.X, Canvas.Y, Layout.Scale, Smallest, Narrowest, Leftmost, Guide.Min.Y, Layout.AlertBottomY, TrickCard.Max.Y));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
