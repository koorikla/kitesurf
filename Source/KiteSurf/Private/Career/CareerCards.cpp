#include "Career/CareerCards.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerRules.h"

FString FCareerCharacter::PortraitPath() const
{
	return FString::Printf(TEXT("/Game/Textures/Career/T_Portrait_%s"), *Id.ToString());
}

FString FCareerPostcard::PicturePath() const
{
	return FString::Printf(TEXT("/Game/Textures/Career/T_Postcard_%s"), *PictureStop.ToString());
}

// ---------------------------------------------------------------------------------------------
// The queue
// ---------------------------------------------------------------------------------------------

float FCareerCardQueue::Duration(int32 Characters)
{
	return ShowSeconds + SecondsPerCharacter * static_cast<float>(FMath::Max(Characters - 40, 0));
}

bool FCareerCardQueue::Enqueue(FName CardId, TConstArrayView<FName> Seen)
{
	if (CardId.IsNone() || Seen.Contains(CardId) || Showing == CardId || Waiting.Contains(CardId) || Waiting.Num() >= MaxWaiting)
	{
		return false;
	}
	Waiting.Add(CardId);
	return true;
}

FName FCareerCardQueue::Tick(float Dt, bool bCanShow)
{
	Dt = FMath::Max(Dt, 0.0f);
	if (!Showing.IsNone())
	{
		if (!bCanShow)
		{
			// Off at once. One that had no time to be read goes back to the front, past the queue's limit.
			if (Age < MinReadSeconds)
			{
				Waiting.Insert(Showing, 0);
			}
			Showing = NAME_None;
			Age = 0.0f;
			Gap = GapSeconds;
			return NAME_None;
		}
		Age += Dt;
		if (Age >= Life)
		{
			Showing = NAME_None;
			Age = 0.0f;
			Gap = GapSeconds;
		}
		return NAME_None;
	}
	Gap = FMath::Max(Gap - Dt, 0.0f);
	if (!bCanShow || Gap > 0.0f || Waiting.Num() == 0)
	{
		return NAME_None;
	}
	Showing = Waiting[0];
	Waiting.RemoveAt(0);
	Age = 0.0f;
	const FCareerCard* Card = CareerCards::FindCard(Showing);
	Life = Duration(Card ? Card->Line.ToString().Len() : 0);
	return Showing;
}

void FCareerCardQueue::Dismiss()
{
	if (!Showing.IsNone())
	{
		Showing = NAME_None;
		Age = 0.0f;
		Gap = GapSeconds;
	}
}

FName FCareerCardQueue::PopWaiting()
{
	if (Waiting.Num() == 0)
	{
		return NAME_None;
	}
	const FName First = Waiting[0];
	Waiting.RemoveAt(0);
	return First;
}

bool FCareerCardQueue::RemoveWaiting(FName CardId)
{
	return Waiting.RemoveSingle(CardId) > 0;
}

void FCareerCardQueue::Reset()
{
	*this = FCareerCardQueue();
}

// ---------------------------------------------------------------------------------------------
// The cast and the line table
// ---------------------------------------------------------------------------------------------

namespace CareerCardsPrivate
{
	TArray<FCareerCharacter> BuildCharacters()
	{
		using namespace CareerCards;
		TArray<FCareerCharacter> Out;
		auto Add = [&Out](FName Id, const FText& Name, const FColor& Colour)
		{
			FCareerCharacter& C = Out.AddDefaulted_GetRef();
			C.Id = Id;
			C.Name = Name;
			C.Colour = FLinearColor(Colour);
		};
		// The colours are the ones scripts/editor/make_career_art.py paints the portraits' rings with.
		Add(Mags, NSLOCTEXT("CareerCards", "Name.Mags", "Mags"), FColor(255, 176, 59));
		Add(Tiny, NSLOCTEXT("CareerCards", "Name.Tiny", "Tiny"), FColor(255, 221, 87));
		Add(Brock, NSLOCTEXT("CareerCards", "Name.Brock", "Brock"), FColor(255, 92, 92));
		Add(Dredge, NSLOCTEXT("CareerCards", "Name.Dredge", "Mr Dredge"), FColor(170, 178, 196));
		Add(Pip, NSLOCTEXT("CareerCards", "Name.Pip", "Pip"), FColor(160, 232, 90));
		Add(Buzz, NSLOCTEXT("CareerCards", "Name.Buzz", "Buzz"), FColor(120, 200, 255));
		Add(Coco, NSLOCTEXT("CareerCards", "Name.Coco", "Coco"), FColor(255, 150, 190));
		Add(CaptainOdd, NSLOCTEXT("CareerCards", "Name.CaptainOdd", "Captain Odd"), FColor(90, 170, 230));
		Add(BigSven, NSLOCTEXT("CareerCards", "Name.BigSven", "Big Sven"), FColor(110, 210, 190));
		Add(LouAndLou, NSLOCTEXT("CareerCards", "Name.LouAndLou", "Lou and Lou"), FColor(190, 140, 255));
		Add(ThirdJudge, NSLOCTEXT("CareerCards", "Name.ThirdJudge", "The third judge"), FColor(240, 80, 80));
		Add(Rookie, NSLOCTEXT("CareerCards", "Name.Rookie", "The Rookie"), FColor(64, 224, 208));
		return Out;
	}

#define KS_CARD(IdLiteral, Who, Trig, Ctx, LineLiteral) Add(TEXT(IdLiteral), Who, ECareerCardTrigger::Trig, Ctx, NSLOCTEXT("CareerCards", IdLiteral, LineLiteral))

	TArray<FCareerCard> BuildCards()
	{
		using namespace CareerCards;
		using namespace CareerCatalog;
		TArray<FCareerCard> Out;
		auto Add = [&Out](const TCHAR* Id, FName Who, ECareerCardTrigger Trigger, FName Context, const FText& Line)
		{
			FCareerCard& C = Out.AddDefaulted_GetRef();
			C.Id = Id;
			C.Character = Who;
			C.Trigger = Trigger;
			C.Context = Context;
			C.Line = Line;
		};
		const FName Any = NAME_None;
		const FName ML1(TEXT("ML1"));
		const FName ML2(TEXT("ML2"));
		const FName ML3(TEXT("ML3"));
		const FName TC1(TEXT("TC1"));
		const FName TC2(TEXT("TC2"));
		const FName TC3(TEXT("TC3"));
		const FName TCRace(TEXT("TradewindChannel.Challenge"));
		const FName SB1(TEXT("SB1"));
		const FName SB2(TEXT("SB2"));
		const FName SB3(TEXT("SB3"));
		const FName SBRace(TEXT("ShackBay.Challenge"));

		// --- The season starts. ---
		KS_CARD("Season.Mags", Mags, SeasonStart, Any, "Win the crown, keep the beach. No pressure. Well. Some pressure.");
		KS_CARD("Season.Tiny", Tiny, SeasonStart, Any, "Mags says you're our only hope. I said we should also buy a raffle ticket.");
		KS_CARD("Season.Dredge", Dredge, SeasonStart, Any, "Good luck, Rookie. I've already ordered the valet parking signs.");

		// --- Arriving at a stop: the lead first, then whoever else is about. ---
		KS_CARD("Arrive.ShackBay.Mags", Mags, StopArrive, ShackBay, "Kite low, edge hard, and stop looking at your feet. They'll still be there.");
		KS_CARD("Arrive.ShackBay.Tiny", Tiny, StopArrive, ShackBay, "The buoy's called Bob. Do not hit Bob.");
		KS_CARD("Arrive.ShackBay.Dredge", Dredge, StopArrive, ShackBay, "It's nothing personal. I simply feel this bay would be happier as a car park.");
		KS_CARD("Arrive.MirrorLagoon.Coco", Coco, StopArrive, MirrorLagoon, "Welcome to the Golden Hour Club. The water is flat. Your excuses are gone.");
		KS_CARD("Arrive.MirrorLagoon.Brock", Brock, StopArrive, MirrorLagoon, "Mirror Lagoon. I come here to look at my reflection. It's flawless.");
		KS_CARD("Arrive.MirrorLagoon.Coco2", Coco, StopArrive, MirrorLagoon, "Golden hour lasts all day here. We asked nicely.");
		KS_CARD("Arrive.MirrorLagoon.Dredge", Dredge, StopArrive, MirrorLagoon, "Charming lagoon. Have they considered a multi-storey?");
		KS_CARD("Arrive.Tradewind.Odd", CaptainOdd, StopArrive, TradewindChannel, "The ferry leaves on time. It has never once left on time.");
		KS_CARD("Arrive.Tradewind.Brock", Brock, StopArrive, TradewindChannel, "I beat the ferry by so much the captain waved. Sadly, I thought.");
		KS_CARD("Arrive.Tradewind.Odd2", CaptainOdd, StopArrive, TradewindChannel, "Mind the gates. And the gulls. The gulls think they own the channel.");
		KS_CARD("Arrive.PierPoint.Sven", BigSven, StopArrive, PierPoint, "Land on the far side of the pier. The near side has my sandwiches.");
		KS_CARD("Arrive.PierPoint.Brock", Brock, StopArrive, PierPoint, "The pier is thirty metres. I jumped thirty-eight. I had time to wave.");
		KS_CARD("Arrive.PierPoint.Sven2", BigSven, StopArrive, PierPoint, "Cold water makes good jumpers. Nobody wants to land in it.");
		KS_CARD("Arrive.LoopReef.Lous", LouAndLou, StopArrive, LoopReef, "One loop is a mistake. Two is a trick. Five is lunch.");
		KS_CARD("Arrive.LoopReef.Brock", Brock, StopArrive, LoopReef, "Eight loops. I'd have done nine, but I got bored.");
		KS_CARD("Arrive.LoopReef.Lous2", LouAndLou, StopArrive, LoopReef, "We finish each other's... loops. Sentences too. Mostly loops.");
		KS_CARD("Arrive.Stormbreak.Judge", ThirdJudge, StopArrive, Stormbreak, "Welcome to Stormbreak. I'm only free until the 24th, so do hurry.");
		KS_CARD("Arrive.Stormbreak.Brock", Brock, StopArrive, Stormbreak, "This is my storm. I had it monogrammed.");
		KS_CARD("Arrive.Stormbreak.Dredge", Dredge, StopArrive, Stormbreak, "Lovely storm. Do enjoy the beach while it's still a beach.");
		KS_CARD("Arrive.Stormbreak.Mags", Mags, StopArrive, Stormbreak, "I rode the Howler three times. It never once said thank you.");

		// --- A session starts. ---
		KS_CARD("Session.SB1", Mags, SessionStart, SB1, "Ride, pop, land. Buzz films it. That's a clip. Off you go.");
		KS_CARD("Session.SB2", Tiny, SessionStart, SB2, "Buzz is learning to fly. Go fast, turn round, go up. He'll follow. Probably.");
		KS_CARD("Session.SB3", Mags, SessionStart, SB3, "Kite low, edge hard, point upwind. The beach will wait for you.");
		KS_CARD("Race.ShackBay", Tiny, SessionStart, SBRace, "Upwind to Bob, round him, and back before Buzz's battery dies. Do NOT hit Bob.");
		KS_CARD("Session.ML1", Coco, SessionStart, ML1, "Height is nice. Style is nicer. Grab something.");
		KS_CARD("Session.ML2", Coco, SessionStart, ML2, "Today we go upside down. The lagoon looks even better from there.");
		KS_CARD("Session.ML3", Coco, SessionStart, ML3, "My list. Three tricks, all different. Make them look easy.");
		KS_CARD("Session.TC1", CaptainOdd, SessionStart, TC1, "Open water, steady trades. Get some speed on and go up. The gulls are judging.");
		KS_CARD("Session.TC2", CaptainOdd, SessionStart, TC2, "Swell's running. Loop the kite low, ride the bumps, and jump off the big ones.");
		KS_CARD("Session.TC3", CaptainOdd, SessionStart, TC3, "Follow the gates downwind. Mind my ferry. She does not brake.");
		KS_CARD("Race.Tradewind", CaptainOdd, SessionStart, TCRace, "Six gates to the island. Beat my ferry and I'll stamp your pass myself.");
		KS_CARD("Session.Mags", Mags, SessionStart, Any, "Buzz is charged and the wind is in. Go and make a clip.");
		KS_CARD("Session.Tiny", Tiny, SessionStart, Any, "Buzz likes you. He beeped. That's basically a hug.");
		KS_CARD("Session.Mags2", Mags, SessionStart, Any, "Same water, new list. Off you go.");
		KS_CARD("Session.Pip", Pip, SessionStart, Any, "Reminder!! Logo side towards the drone. No pressure!! Some pressure.");

		// --- Goals banked. ---
		KS_CARD("Goal.WarmUp.Tiny.Shack", Tiny, GoalWarmUp, ShackBay, "Warm-up done! Bob saw. Bob is proud.");
		KS_CARD("Goal.WarmUp.Coco", Coco, GoalWarmUp, MirrorLagoon, "Warm. Now make it pretty.");
		KS_CARD("Goal.WarmUp.Odd", CaptainOdd, GoalWarmUp, TradewindChannel, "Warm-up done. The ferry's still loading. It's always loading.");
		KS_CARD("Goal.WarmUp.Sven", BigSven, GoalWarmUp, PierPoint, "Good. The fish are impressed. Fish are easily impressed.");
		KS_CARD("Goal.WarmUp.Lous", LouAndLou, GoalWarmUp, LoopReef, "Warm! Now do it spinning.");
		KS_CARD("Goal.WarmUp.Judge", ThirdJudge, GoalWarmUp, Stormbreak, "A fine warm-up. Very... festive.");
		KS_CARD("Goal.WarmUp.Mags", Mags, GoalWarmUp, Any, "Warm-up done. See? You do know which way round the board goes.");
		KS_CARD("Goal.WarmUp.Tiny", Tiny, GoalWarmUp, Any, "One down! I'm keeping score. In crayon.");
		KS_CARD("Goal.Solid.Coco", Coco, GoalSolid, MirrorLagoon, "Oh, that was smooth. The club noticed. We pretend not to.");
		KS_CARD("Goal.Solid.Odd", CaptainOdd, GoalSolid, TradewindChannel, "Solid work. I'd toot the horn, but it frightens the gulls.");
		KS_CARD("Goal.Solid.Sven", BigSven, GoalSolid, PierPoint, "Solid. I measured it. The line agrees.");
		KS_CARD("Goal.Solid.Lous", LouAndLou, GoalSolid, LoopReef, "Solid! We both saw it. That's two witnesses.");
		KS_CARD("Goal.Solid.Judge", ThirdJudge, GoalSolid, Stormbreak, "Solid. You're on the nice list. I mean, the score sheet.");
		KS_CARD("Goal.Solid.Mags", Mags, GoalSolid, Any, "Solid. I've seen worse. I've mostly seen worse.");
		KS_CARD("Goal.Solid.Tiny", Tiny, GoalSolid, Any, "That was SOLID. It says so on the screen and everything.");
		KS_CARD("Goal.Sick.Coco", Coco, GoalSick, MirrorLagoon, "Sick. I'd clap, but I'm holding a smoothie.");
		KS_CARD("Goal.Sick.Odd", CaptainOdd, GoalSick, TradewindChannel, "By my barnacles. Better than the 4:15 crossing, that was.");
		KS_CARD("Goal.Sick.Sven", BigSven, GoalSick, PierPoint, "Sick! I dropped my rod. Worth it.");
		KS_CARD("Goal.Sick.Lous", LouAndLou, GoalSick, LoopReef, "Sick! Lou owes Lou a sandwich.");
		KS_CARD("Goal.Sick.Judge", ThirdJudge, GoalSick, Stormbreak, "Ho h... I mean: nine point five.");
		KS_CARD("Goal.Sick.Mags", Mags, GoalSick, Any, "Now that was sick. Don't tell anyone I said 'sick'.");
		KS_CARD("Goal.Sick.Brock", Brock, GoalSick, Any, "Sick? I suppose. For a rookie. In that wind. With that van.");

		// --- The road goes on (context: the stop that opened). ---
		KS_CARD("Road.MirrorLagoon", Mags, RoadOpen, MirrorLagoon, "Mirror Lagoon's open. Coco runs the club. Bring your best grab.");
		KS_CARD("Road.Tradewind", Coco, RoadOpen, TradewindChannel, "Tradewind Channel next. Tell Odd the club says ahoy.");
		KS_CARD("Road.PierPoint", CaptainOdd, RoadOpen, PierPoint, "Pier Point's next. Sven will feed you. You can't stop him.");
		KS_CARD("Road.LoopReef", BigSven, RoadOpen, LoopReef, "Loop Reef next. The twins are loud. Bring a sandwich.");
		KS_CARD("Road.Stormbreak", LouAndLou, RoadOpen, Stormbreak, "Stormbreak's open! We're coming to watch. Both of us.");
		KS_CARD("Road.Mags", Mags, RoadOpen, Any, "Five goals. The road's open. The van started on the second try!");
		KS_CARD("Road.Brock", Brock, RoadOpen, Any, "Oh, you're following me now? Cute. Do try to keep up.");
		KS_CARD("Road.Dredge", Dredge, RoadOpen, Any, "Still on the road? How persistent. I admire that. From a distance.");

		// --- Stamps. ---
		KS_CARD("Stamp.ShackBay", Mags, Stamp, ShackBay, "Round Bob and back. That's your first stamp. Bob says well done.");
		KS_CARD("Stamp.ShackBay.Tiny", Tiny, Stamp, ShackBay, "You didn't hit Bob! He's very relieved.");
		KS_CARD("Stamp.MirrorLagoon", Coco, Stamp, MirrorLagoon, "The club's stamp. It's gold-ish. Wear it with style.");
		KS_CARD("Stamp.Tradewind", CaptainOdd, Stamp, TradewindChannel, "You beat the ferry. So did a pelican once. Still: stamped!");
		KS_CARD("Stamp.PierPoint", BigSven, Stamp, PierPoint, "Clean over the pier. Sandwiches untouched. Stamp earned.");
		KS_CARD("Stamp.LoopReef", LouAndLou, Stamp, LoopReef, "Five loops! That's lunch. And a stamp. Mostly lunch.");
		KS_CARD("Stamp.Stormbreak", ThirdJudge, Stamp, Stormbreak, "The crown fits. Nine point five. I'd say ten, but I never do.");

		// --- Brock, less smug each time. ---
		KS_CARD("Clip.Brock1", Brock, ClipBeaten, Any, "You beat my clip? I wasn't even trying. I was barely there.");
		KS_CARD("Clip.Brock2", Brock, ClipBeaten, Any, "Fine. Enjoy it. My clip had better lighting.");
		KS_CARD("Clip.Brock3", Brock, ClipBeaten, Any, "Again? Buzz clearly prefers your good side. I have two.");
		KS_CARD("Record.ShackBay", Brock, RecordBeaten, ShackBay, "My Bob record? I let you have that one. Obviously.");
		KS_CARD("Record.MirrorLagoon", Brock, RecordBeaten, MirrorLagoon, "Nice jam. I do those to warm up. On a smaller kite. In my sleep.");
		KS_CARD("Record.Tradewind", Brock, RecordBeaten, TradewindChannel, "The current was different. Everybody knows the current was different.");
		KS_CARD("Record.PierPoint", Brock, RecordBeaten, PierPoint, "Thirty-eight metres was rounded down anyway. A lot.");
		KS_CARD("Record.LoopReef", Brock, RecordBeaten, LoopReef, "Fine. FINE. The wind was different.");
		KS_CARD("Record.Stormbreak", Brock, RecordBeaten, Stormbreak, "...That was actually good. Don't tell anyone I said that.");
		KS_CARD("Rematch.Brock1", Brock, RematchBeaten, Any, "I've been practising since. Mostly my celebration, but still.");
		KS_CARD("Rematch.Brock2", Brock, RematchBeaten, Any, "Okay. You're good. I'm still taller.");

		// --- Pip and the sponsor tiers. ---
		KS_CARD("Tier.LocalHero", Pip, Tier, FName(TEXT("LocalHero")), "LOVE the clip!! You're a Local Hero! Legally that's just a nickname.");
		KS_CARD("Tier.FlowRider", Pip, Tier, FName(TEXT("FlowRider")), "Gustline wants YOU!! The terms and conditions want you slightly more.");
		KS_CARD("Tier.Team", Pip, Tier, FName(TEXT("Team")), "You're on the TEAM!! Smiling in clips is clause 4. LOVE clause 4!!");
		KS_CARD("Tier.Pro", Pip, Tier, FName(TEXT("Pro")), "PRO!! We printed your face on a kite! Is that okay? It's printed.");
		KS_CARD("Tier.Legend", Pip, Tier, FName(TEXT("Legend")), "LEGEND!! The contract just says 'wow' now. Legal signed off on 'wow'.");

		// --- Crashes. ---
		KS_CARD("Crash.Coco", Coco, Crash, MirrorLagoon, "Even the splash had style. Mostly the splash.");
		KS_CARD("Crash.Odd", CaptainOdd, Crash, TradewindChannel, "Man overboard! Oh. You're meant to be in there. Carry on.");
		KS_CARD("Crash.Sven", BigSven, Crash, PierPoint, "You scared the fish. They'll be back. So will you.");
		KS_CARD("Crash.Lous", LouAndLou, Crash, LoopReef, "That one didn't count. We counted it anyway. For fun.");
		KS_CARD("Crash.Judge", ThirdJudge, Crash, Stormbreak, "A brave landing. Nine point five.");
		KS_CARD("Crash.Mags", Mags, Crash, Any, "Everyone eats it sometimes. Kite up, board on, off you go.");
		KS_CARD("Crash.Tiny", Tiny, Crash, Any, "That looked wet.");
		KS_CARD("Crash.Pip", Pip, Crash, Any, "LOVE the clip!! Tiny note: could you crash a bit further from the logo?");
		KS_CARD("Crash.Brock", Brock, Crash, Any, "I saw that. Buzz saw that. My followers will see that.");
		KS_CARD("Crash.Mags2", Mags, Crash, Any, "The water's soft. Mostly. Go again.");
		KS_CARD("Crash.Tiny2", Tiny, Crash, Any, "Bob saw that. Bob won't tell.");
		KS_CARD("Crash.Dredge", Dredge, Crash, Any, "Do be careful. I'd hate to buy a beach with a dent in it.");

		// --- The results card's line. ---
		KS_CARD("Great.Coco", Coco, ResultGreat, MirrorLagoon, "Golden. Somebody frame that.");
		KS_CARD("Great.Coco2", Coco, ResultGreat, MirrorLagoon, "The whole club stopped talking. That never happens.");
		KS_CARD("Great.Odd", CaptainOdd, ResultGreat, TradewindChannel, "Best thing I've seen since the ferry left on time. It hasn't yet.");
		KS_CARD("Great.Sven", BigSven, ResultGreat, PierPoint, "Good clip. I showed the fish.");
		KS_CARD("Great.Lous", LouAndLou, ResultGreat, LoopReef, "We watched it twice! Once each.");
		KS_CARD("Great.Judge", ThirdJudge, ResultGreat, Stormbreak, "Splendid. Nine point five. Don't look so surprised.");
		KS_CARD("Great.Mags", Mags, ResultGreat, Any, "Now THAT is a clip. That one's going on the shack wall.");
		KS_CARD("Great.Tiny", Tiny, ResultGreat, Any, "Mum! I mean, Mags! Did you SEE that?");
		KS_CARD("Great.Mags2", Mags, ResultGreat, Any, "Your best yet. Your knees will thank you. Mine won't.");
		KS_CARD("Great.Pip", Pip, ResultGreat, Any, "The numbers!! They're going UP!! That's the good direction!!");
		KS_CARD("Good.Coco", Coco, ResultGood, MirrorLagoon, "Progress. It suits you.");
		KS_CARD("Good.Odd", CaptainOdd, ResultGood, TradewindChannel, "Steady as she goes. That's sailor for 'not bad'.");
		KS_CARD("Good.Sven", BigSven, ResultGood, PierPoint, "A keeper. Not a big one. But a keeper.");
		KS_CARD("Good.Lous", LouAndLou, ResultGood, LoopReef, "One more off the list! Lou's counting. So is Lou.");
		KS_CARD("Good.Mags", Mags, ResultGood, Any, "One for the list. Keep chipping away.");
		KS_CARD("Good.Tiny", Tiny, ResultGood, Any, "I ticked it off. In crayon. It's official.");
		KS_CARD("Good.Mags2", Mags, ResultGood, Any, "Tidy. Next time, the same, but more.");
		KS_CARD("Quiet.Coco", Coco, ResultQuiet, MirrorLagoon, "No goals, but the sunset was nice. Go again.");
		KS_CARD("Quiet.Odd", CaptainOdd, ResultQuiet, TradewindChannel, "Empty nets. Happens to the best ferries.");
		KS_CARD("Quiet.Sven", BigSven, ResultQuiet, PierPoint, "No fish today. Cast again.");
		KS_CARD("Quiet.Lous", LouAndLou, ResultQuiet, LoopReef, "Zero! That's a round number. Go again!");
		KS_CARD("Quiet.Mags", Mags, ResultQuiet, Any, "Nothing banked. That's what the retry button is for.");
		KS_CARD("Quiet.Tiny", Tiny, ResultQuiet, Any, "Buzz filmed all of it. Sorry.");
		KS_CARD("Quiet.Mags2", Mags, ResultQuiet, Any, "The battery's flat and so was that. Again, with feeling.");

		// --- The finale (offered by CR10). ---
		KS_CARD("Finale.Heat.Judge", ThirdJudge, FinaleHeat, Any, "Round one. Jump high. I usually judge from above.");
		KS_CARD("Finale.Heat.Brock", Brock, FinaleHeat, Any, "Megaloop, fourteen metres. Yes, I narrate my own jumps.");
		KS_CARD("Finale.Heat.Dredge", Dredge, FinaleHeat, Any, "Do lose gracefully. The marina brochure is already printed.");
		KS_CARD("Finale.Lost.Judge", ThirdJudge, FinaleLost, Any, "Not this heat. Go again. I've got until the 24th.");
		KS_CARD("Finale.Lost.Mags", Mags, FinaleLost, Any, "Heats you've won stay won. Shake it off and go again.");
		KS_CARD("Finale.Won.Dredge", Dredge, FinaleWon, Any, "A bet is a bet. The bay is yours. ...Does Mags do lessons?");
		KS_CARD("Finale.Won.Brock", Brock, FinaleWon, Any, "Rematch. Next season. I'm bringing a bigger van.");
		KS_CARD("Finale.Won.Mags", Mags, FinaleWon, Any, "You did it. The beach stays. New sign: 'No yacht valet'.");
		KS_CARD("Finale.Won.Judge", ThirdJudge, FinaleWon, Any, "Nine point five. Merry... I mean, congratulations.");
		return Out;
	}

#undef KS_CARD

	TArray<FCareerPostcard> BuildPostcards()
	{
		using namespace CareerCatalog;
		TArray<FCareerPostcard> Out;
		auto Add = [&Out](FName Id, FName StopId, FName Picture, const FText& Title, const FText& Note1, const FText& Note2)
		{
			FCareerPostcard& P = Out.AddDefaulted_GetRef();
			P.Id = Id;
			P.StopId = StopId;
			P.PictureStop = Picture;
			P.Title = Title;
			P.Note1 = Note1;
			P.Note2 = Note2;
		};
		Add(CareerCards::BetPostcard, NAME_None, ShackBay, NSLOCTEXT("CareerCards", "Post.Bet", "Shack Bay"),
			NSLOCTEXT("CareerCards", "Post.Bet.1", "Mr Dredge wants a marina. We bet the beach on the storm crown."),
			NSLOCTEXT("CareerCards", "Post.Bet.2", "Mags's knee says no, so it's me. The van started on the third try."));
		Add(MirrorLagoon, MirrorLagoon, MirrorLagoon, NSLOCTEXT("CareerCards", "Post.ML", "Mirror Lagoon"),
			NSLOCTEXT("CareerCards", "Post.ML.1", "Day 3. Van smells of wetsuit. 212 followers. One is my mum."),
			NSLOCTEXT("CareerCards", "Post.ML.2", "The water is so flat I can see myself falling."));
		Add(TradewindChannel, TradewindChannel, TradewindChannel, NSLOCTEXT("CareerCards", "Post.TC", "Tradewind Channel"),
			NSLOCTEXT("CareerCards", "Post.TC.1", "Raced a ferry today. The ferry is not in a hurry."),
			NSLOCTEXT("CareerCards", "Post.TC.2", "Captain Odd let me toot the horn. Best day so far."));
		Add(PierPoint, PierPoint, PierPoint, NSLOCTEXT("CareerCards", "Post.PP", "Pier Point"),
			NSLOCTEXT("CareerCards", "Post.PP.1", "It is cold here. Sven says that is the point."),
			NSLOCTEXT("CareerCards", "Post.PP.2", "I have eaten nine sandwiches. Send a bigger wetsuit."));
		Add(LoopReef, LoopReef, LoopReef, NSLOCTEXT("CareerCards", "Post.LR", "Loop Reef"),
			NSLOCTEXT("CareerCards", "Post.LR.1", "Met the twins. I think there are two. They spin a lot."),
			NSLOCTEXT("CareerCards", "Post.LR.2", "Did a loop by accident. Told everyone it was on purpose."));
		Add(Stormbreak, Stormbreak, Stormbreak, NSLOCTEXT("CareerCards", "Post.SB", "Stormbreak"),
			NSLOCTEXT("CareerCards", "Post.SB.1", "The Howler is here. So is everybody else."),
			NSLOCTEXT("CareerCards", "Post.SB.2", "One judge looks very familiar. Keep the beach warm for me."));
		return Out;
	}

	/** "Mirror Lagoon" is "ML", "Stormbreak" is "ST". */
	FString ShortOf(const FString& Title)
	{
		TArray<FString> Words;
		Title.ParseIntoArray(Words, TEXT(" "));
		if (Words.Num() >= 2)
		{
			return (Words[0].Left(1) + Words[1].Left(1)).ToUpper();
		}
		return Title.Left(2).ToUpper();
	}
}

const TArray<FCareerCharacter>& CareerCards::Characters()
{
	static const TArray<FCareerCharacter> All = CareerCardsPrivate::BuildCharacters();
	return All;
}

const FCareerCharacter* CareerCards::FindCharacter(FName Id)
{
	return Characters().FindByPredicate([Id](const FCareerCharacter& C) { return C.Id == Id; });
}

const TArray<FCareerCard>& CareerCards::Cards()
{
	static const TArray<FCareerCard> All = CareerCardsPrivate::BuildCards();
	return All;
}

const FCareerCard* CareerCards::FindCard(FName Id)
{
	return Cards().FindByPredicate([Id](const FCareerCard& C) { return C.Id == Id; });
}

const FCareerCard* CareerCards::NextCard(ECareerCardTrigger Trigger, FName Context, TConstArrayView<FName> Seen)
{
	const FCareerCard* General = nullptr;
	for (const FCareerCard& Card : Cards())
	{
		if (Card.Trigger != Trigger || Seen.Contains(Card.Id))
		{
			continue;
		}
		if (!Card.Context.IsNone() && Card.Context == Context)
		{
			return &Card;
		}
		if (Card.Context.IsNone() && !General)
		{
			General = &Card;
		}
	}
	return General;
}

ECareerCardTrigger CareerCards::GoalTrigger(ECareerTier Tier)
{
	switch (Tier)
	{
	case ECareerTier::Solid: return ECareerCardTrigger::GoalSolid;
	case ECareerTier::Sick: return ECareerCardTrigger::GoalSick;
	default: return ECareerCardTrigger::GoalWarmUp;
	}
}

ECareerCardTrigger CareerCards::ResultTrigger(int32 GoalsBankedThisRun, bool bNewBest)
{
	if (bNewBest || GoalsBankedThisRun >= 2)
	{
		return ECareerCardTrigger::ResultGreat;
	}
	return GoalsBankedThisRun == 1 ? ECareerCardTrigger::ResultGood : ECareerCardTrigger::ResultQuiet;
}

bool CareerCards::SuitsResults(ECareerCardTrigger Trigger)
{
	switch (Trigger)
	{
	case ECareerCardTrigger::GoalWarmUp:
	case ECareerCardTrigger::GoalSolid:
	case ECareerCardTrigger::GoalSick:
	case ECareerCardTrigger::RoadOpen:
	case ECareerCardTrigger::Stamp:
	case ECareerCardTrigger::ClipBeaten:
	case ECareerCardTrigger::RecordBeaten:
	case ECareerCardTrigger::RematchBeaten:
	case ECareerCardTrigger::Tier:
		return true;
	default:
		return false;
	}
}

FString CareerCards::OneLine(const FCareerCard& Card)
{
	const FCareerCharacter* Who = FindCharacter(Card.Character);
	return FString::Printf(TEXT("%s  ·  %s"), Who ? *Who->Name.ToString().ToUpper() : TEXT(""), *Card.Line.ToString());
}

const TArray<FCareerPostcard>& CareerCards::Postcards()
{
	static const TArray<FCareerPostcard> All = CareerCardsPrivate::BuildPostcards();
	return All;
}

const FCareerPostcard* CareerCards::FindPostcard(FName Id)
{
	return Postcards().FindByPredicate([Id](const FCareerPostcard& P) { return P.Id == Id; });
}

bool CareerCards::IsPostcardEarned(const FCareerSave& Save, const FCareerPostcard& Postcard, const FCareerData& Data)
{
	if (Postcard.StopId.IsNone())
	{
		return true;
	}
	const FCareerStopDef* Stop = Data.FindStop(Postcard.StopId);
	return Stop && Stop->IsPlayable() && CareerRules::IsStopOpen(Save, Postcard.StopId, Data);
}

const FCareerPostcard* CareerCards::NextPostcard(const FCareerSave& Save, const FCareerData& Data)
{
	for (const FCareerPostcard& Postcard : Postcards())
	{
		if (!Save.SeenPostcards.Contains(Postcard.Id) && IsPostcardEarned(Save, Postcard, Data))
		{
			return &Postcard;
		}
	}
	return nullptr;
}

TArray<FCareerAlbumEntry> CareerCards::BuildAlbum(const FCareerSave& Save, const FCareerData& Data)
{
	TArray<FCareerAlbumEntry> Album;
	for (const FCareerPostcard& Postcard : Postcards())
	{
		FCareerAlbumEntry& Entry = Album.AddDefaulted_GetRef();
		Entry.Postcard = &Postcard;
		Entry.bInAlbum = Save.SeenPostcards.Contains(Postcard.Id);
		const FCareerStopRecord* Record = Save.FindStop(Postcard.PictureStop);
		Entry.bStamp = Record && Record->bStamp && Data.FindStop(Postcard.PictureStop) != nullptr;
	}
	return Album;
}

FText CareerCards::AlbumText(const FCareerSave& Save, const FCareerData& Data)
{
	int32 Kept = 0;
	const TArray<FCareerAlbumEntry> Album = BuildAlbum(Save, Data);
	for (const FCareerAlbumEntry& Entry : Album)
	{
		Kept += Entry.bInAlbum ? 1 : 0;
	}
	return FText::FromString(FString::Printf(TEXT("POSTCARDS %d / %d"), Kept, Album.Num()));
}

TArray<FCareerPassSlot> CareerCards::BuildPass(const FCareerSave& Save, const FCareerData& Data)
{
	TArray<FCareerPassSlot> Pass;
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		if (Stop.bFinale)
		{
			continue;
		}
		FCareerPassSlot& Slot = Pass.AddDefaulted_GetRef();
		Slot.StopId = Stop.Id;
		Slot.Title = Stop.Title;
		Slot.Short = CareerCardsPrivate::ShortOf(Stop.Title.ToString());
		Slot.bOnRoad = Stop.IsPlayable();
		const FCareerStopRecord* Record = Save.FindStop(Stop.Id);
		Slot.bStamped = Record && Record->bStamp;
	}
	return Pass;
}

FText CareerCards::PassText(const FCareerSave& Save, const FCareerData& Data)
{
	int32 Stamped = 0;
	int32 OnRoad = 0;
	for (const FCareerPassSlot& Slot : BuildPass(Save, Data))
	{
		OnRoad += Slot.bOnRoad ? 1 : 0;
		Stamped += Slot.bOnRoad && Slot.bStamped ? 1 : 0;
	}
	return FText::FromString(FString::Printf(TEXT("STORM PASS %d / %d"), Stamped, OnRoad));
}
