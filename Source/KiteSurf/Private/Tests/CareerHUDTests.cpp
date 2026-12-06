#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerHUD.h"
#include "Career/CareerRules.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "KiteRiderPawn.h"
#include "KiteSurfHUD.h"
#include "KiteSurfUnits.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "WindComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// The career session's HUD (docs/story.md section 7, CR3): the battery row and the goal pips, the bank and
// progress lines, the pause menu's goal list and the results card, as texts and states. The first three
// fill CareerHUD's input by hand; the last runs a director in a throwaway world under an AKiteSurfHUD.

namespace CareerHUDTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	FCareerHUDGoal Goal(const TCHAR* Id, const TCHAR* Title, ECareerTier Tier, bool bBanked = false, bool bThisRun = false)
	{
		FCareerHUDGoal G;
		G.Id = Id;
		G.Title = Title;
		G.Tier = Tier;
		G.bBanked = bBanked;
		G.bBankedThisRun = bThisRun;
		return G;
	}

	/** Mirror Lagoon 1, 2:14 into a 150 s battery, the first warm-up banked in an earlier run. */
	FCareerHUDInput MidSession()
	{
		FCareerHUDInput In;
		In.Phase = ECareerSessionPhase::Running;
		In.StopTitle = TEXT("Mirror Lagoon");
		In.SessionTitle = TEXT("Something with a grab");
		In.BatterySeconds = 150.0f;
		In.BatteryLeft = 133.4f;
		In.Score = 12.34f;
		In.Goals.Add(Goal(TEXT("ML1.Jump3"), TEXT("Jump 3 m"), ECareerTier::WarmUp, true));
		In.Goals.Add(Goal(TEXT("ML1.AnyGrab"), TEXT("Any grab"), ECareerTier::WarmUp));
		In.Goals.Add(Goal(TEXT("ML1.GrabHold"), TEXT("Hold a grab 1.5 s"), ECareerTier::Solid));
		In.Goals.Add(Goal(TEXT("ML1.ThreeGrabs"), TEXT("Three different grabs"), ECareerTier::Sick));
		In.Goals[3].bCounts = true;
		In.Goals[3].Target = 3.0f;
		In.FollowersBefore = 400;
		In.FollowersNow = 400;
		In.TierBefore = TEXT("Nobody yet");
		In.TierNow = TEXT("Nobody yet");
		return In;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCareerBatteryAndPips, "KiteSurf.HUD.CareerBatteryClockAndGoalPips", CareerHUDTest::Flags)

bool FKiteSurfHUDCareerBatteryAndPips::RunTest(const FString& Parameters)
{
	using namespace CareerHUDTest;
	TestFalse(TEXT("No session: no row"), CareerHUD::BuildView(FCareerHUDInput()).bRow);
	TestFalse(TEXT("No session: no card"), CareerHUD::BuildView(FCareerHUDInput()).bCard);

	FCareerHUDInput In = MidSession();
	FCareerHUDView View = CareerHUD::BuildView(In);
	TestTrue(TEXT("The battery runs: the row shows"), View.bRow);
	TestFalse(TEXT("and no results card"), View.bCard);
	TestEqual(TEXT("The clock rounds up to the second"), View.Clock, FString(TEXT("2:14")));
	TestNearlyEqual(TEXT("The battery's level is what is left"), View.BatteryFraction, 133.4f / 150.0f, 0.001f);
	TestFalse(TEXT("No hurry with two minutes left"), View.bHurry);
	TestEqual(TEXT("The score"), View.Score, FString(TEXT("12.3 pts")));
	if (TestEqual(TEXT("One pip per goal"), View.Pips.Num(), 4))
	{
		TestTrue(TEXT("The banked goal's pip is filled"), View.Pips[0].bFilled);
		TestFalse(TEXT("but not as banked in this run"), View.Pips[0].bThisRun);
		TestFalse(TEXT("The others are hollow"), View.Pips[1].bFilled || View.Pips[2].bFilled || View.Pips[3].bFilled);
		TestTrue(TEXT("In the session's order: warm-ups, solid, sick"),
			View.Pips[0].Tier == ECareerTier::WarmUp && View.Pips[1].Tier == ECareerTier::WarmUp && View.Pips[2].Tier == ECareerTier::Solid && View.Pips[3].Tier == ECareerTier::Sick);
	}

	In.Goals[2].bBanked = true;
	In.Goals[2].bBankedThisRun = true;
	View = CareerHUD::BuildView(In);
	TestTrue(TEXT("A goal banked in this run fills its pip"), View.Pips[2].bFilled && View.Pips[2].bThisRun);

	In.BatteryLeft = 9.2f;
	View = CareerHUD::BuildView(In);
	TestTrue(TEXT("The last ten seconds hurry"), View.bHurry);
	TestEqual(TEXT("0:10"), View.Clock, FString(TEXT("0:10")));
	In.Phase = ECareerSessionPhase::Overtime;
	In.BatteryLeft = 0.0f;
	View = CareerHUD::BuildView(In);
	TestTrue(TEXT("Overtime keeps the row"), View.bRow && View.bHurry);
	TestEqual(TEXT("at 0:00"), View.Clock, FString(TEXT("0:00")));
	TestEqual(TEXT("with an empty battery"), View.BatteryFraction, 0.0f);

	In.Phase = ECareerSessionPhase::Finished;
	View = CareerHUD::BuildView(In);
	TestFalse(TEXT("The battery dead: the row goes"), View.bRow);
	TestTrue(TEXT("and the card comes"), View.bCard);

	// The row's geometry on a desktop: on the screen, at the top, the pips inside it.
	const FKiteHUDLayout L = FKiteHUDLayout::Compute(FVector2D(1920.0, 1080.0), FMargin(0.0f), false);
	const FCareerRowGeometry Row = CareerHUD::ComputeRow(CareerHUD::BuildView(MidSession()), L);
	if (TestTrue(TEXT("The row is laid out"), Row.IsValid()))
	{
		TestNearlyEqual(TEXT("at the top of the centre stack (px)"), static_cast<float>(Row.Box.Min.Y), L.TopY, 0.5f);
		TestNearlyEqual(TEXT("centred (px)"), static_cast<float>(Row.Box.GetCenter().X), 960.0f, 1.0f);
		TestTrue(TEXT("small: under 64 design px tall"), Row.Box.GetSize().Y <= L.Px(64.0f));
		TestEqual(TEXT("with four pips"), Row.PipCentres.Num(), 4);
		for (const FVector2D& Pip : Row.PipCentres)
		{
			TestTrue(TEXT("each inside the row"), Row.Box.IsInside(Pip));
		}
		TestTrue(TEXT("and a wider gap between tiers than inside one"), Row.PipCentres[2].X - Row.PipCentres[1].X > Row.PipCentres[1].X - Row.PipCentres[0].X + 1.0);
		TestTrue(TEXT("The battery is inside the row"), Row.Box.IsInside(Row.Battery.Min) && Row.Box.IsInside(Row.Battery.Max));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCareerLines, "KiteSurf.HUD.CareerProgressLinesAndPauseList", CareerHUDTest::Flags)

bool FKiteSurfHUDCareerLines::RunTest(const FString& Parameters)
{
	using namespace CareerHUDTest;
	TestEqual(TEXT("Clock"), CareerHUD::FormatClock(150.0f), FString(TEXT("2:30")));
	TestEqual(TEXT("Clock never negative"), CareerHUD::FormatClock(-3.0f), FString(TEXT("0:00")));
	TestEqual(TEXT("Thousands"), CareerHUD::FormatCount(12480), FString(TEXT("12,480")));
	TestEqual(TEXT("Millions"), CareerHUD::FormatCount(1234567), FString(TEXT("1,234,567")));
	TestEqual(TEXT("Small"), CareerHUD::FormatCount(950), FString(TEXT("950")));
	TestEqual(TEXT("Whole value"), CareerHUD::FormatValue(3.0f), FString(TEXT("3")));
	TestEqual(TEXT("Fraction"), CareerHUD::FormatValue(1.23f), FString(TEXT("1.2")));

	FCareerHUDInput In = MidSession();
	FCareerHUDGoal& Grabs = In.Goals[3];
	Grabs.Value = 2.0f;
	TestEqual(TEXT("A counted goal that moved says its number"), CareerHUD::ProgressLine(Grabs, 1.0f), FString(TEXT("Three different grabs  2 / 3")));
	TestTrue(TEXT("Not when it did not move"), CareerHUD::ProgressLine(Grabs, 2.0f).IsEmpty());
	Grabs.Value = 3.0f;
	TestTrue(TEXT("Not when it is met: the bank line says that"), CareerHUD::ProgressLine(Grabs, 2.0f).IsEmpty());
	Grabs.Value = 2.0f;
	Grabs.bBanked = true;
	TestTrue(TEXT("Not for a goal already banked"), CareerHUD::ProgressLine(Grabs, 1.0f).IsEmpty());
	Grabs.bBanked = false;
	FCareerHUDGoal Hold = In.Goals[2];
	Hold.Value = 1.2f;
	Hold.Target = 1.5f;
	TestTrue(TEXT("Not for a goal that is not counted in steps"), CareerHUD::ProgressLine(Hold, 0.0f).IsEmpty());

	// The pause menu's list: name, tier, banked or the best so far.
	In.Goals[2].Value = 1.2f;
	In.Goals[2].Target = 1.5f;
	const FCareerHUDView View = CareerHUD::BuildView(In);
	TestEqual(TEXT("The list's title"), View.PauseTitle, FString(TEXT("MIRROR LAGOON  ·  Something with a grab")));
	if (TestEqual(TEXT("One line per goal"), View.PauseGoals.Num(), 4))
	{
		TestEqual(TEXT("Tier"), View.PauseGoals[0].Tier, FString(TEXT("WARM-UP")));
		TestEqual(TEXT("Name"), View.PauseGoals[0].Title, FString(TEXT("Jump 3 m")));
		TestTrue(TEXT("Banked"), View.PauseGoals[0].bBanked);
		TestEqual(TEXT("says BANKED"), View.PauseGoals[0].Status, FString(TEXT("BANKED")));
		TestTrue(TEXT("Nothing yet: no status"), View.PauseGoals[1].Status.IsEmpty() && !View.PauseGoals[1].bBanked);
		TestEqual(TEXT("The best so far"), View.PauseGoals[2].Status, FString(TEXT("1.2 / 1.5")));
		TestEqual(TEXT("SOLID"), View.PauseGoals[2].Tier, FString(TEXT("SOLID")));
		TestEqual(TEXT("A count so far"), View.PauseGoals[3].Status, FString(TEXT("2 / 3")));
		// Seen in a -game run: a 2.99 m jump read "3 / 3" beside an unbanked "Jump 3 m".
		FCareerHUDInput Near = In;
		Near.Goals[1].Value = 2.99f;
		Near.Goals[1].Target = 3.0f;
		TestEqual(TEXT("A near miss does not read as done"), CareerHUD::BuildView(Near).PauseGoals[1].Status, FString(TEXT("2.99 / 3")));
		TestEqual(TEXT("SICK"), View.PauseGoals[3].Tier, FString(TEXT("SICK")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCareerResultsCard, "KiteSurf.HUD.CareerResultsCardText", CareerHUDTest::Flags)

bool FKiteSurfHUDCareerResultsCard::RunTest(const FString& Parameters)
{
	using namespace CareerHUDTest;
	FCareerHUDInput In = MidSession();
	In.Phase = ECareerSessionPhase::Finished;
	In.BatteryLeft = 0.0f;
	In.Score = 42.3f;
	In.CountingJumps = { TEXT("Back roll  6.2 m  18.1"), TEXT("Indy  5.0 m  14.2"), TEXT("Jump  4.1 m  10.0") };
	In.Goals[1].bBanked = In.Goals[1].bBankedThisRun = true;
	In.Goals[2].bBanked = In.Goals[2].bBankedThisRun = true;
	In.bNewBest = true;
	In.bHadPreviousBest = true;
	In.PreviousBest = 30.0f;
	In.FollowersBefore = 400;
	In.FollowersNow = 400 + 100 + 250 + 123;
	In.TierNow = TEXT("Local hero");
	In.bHasRival = true;
	In.RivalValue = 75.0f;
	In.RivalUnit = TEXT("pts");
	In.bHasNext = true;

	FCareerHUDView View = CareerHUD::BuildView(In);
	TestTrue(TEXT("The card is up"), View.bCard);
	TestEqual(TEXT("Caption"), View.CardCaption, FString(TEXT("BATTERY DEAD  ·  MIRROR LAGOON")));
	TestEqual(TEXT("The clip score"), View.CardScore, FString(TEXT("CLIP  42.3")));
	TestEqual(TEXT("NEW BEST when it is"), View.CardBest, FString(TEXT("NEW BEST")));
	if (TestEqual(TEXT("The three counting jumps"), View.CardJumps.Num(), 3))
	{
		TestEqual(TEXT("ranked"), View.CardJumps[0], FString(TEXT("1  Back roll  6.2 m  18.1")));
		TestEqual(TEXT("to the third"), View.CardJumps[2], FString(TEXT("3  Jump  4.1 m  10.0")));
	}
	TestEqual(TEXT("Goals banked of the session's"), View.CardGoalCount, FString(TEXT("GOALS 3 / 4")));
	TestEqual(TEXT("The goals banked in this run"), View.CardGoals, FString(TEXT("BANKED  Any grab, Hold a grab 1.5 s")));
	TestEqual(TEXT("Followers, counted up"), View.CardFollowers, FString(TEXT("+473 followers  ·  873 total")));
	TestEqual(TEXT("A sponsor tier reached"), View.CardTier, FString(TEXT("NEW SPONSOR TIER: Local hero")));
	TestTrue(TEXT("Brock's bar"), View.bRival);
	TestFalse(TEXT("not beaten"), View.bRivalBeaten);
	TestNearlyEqual(TEXT("the run's score along it"), View.RivalScoreFraction, 42.3f / 75.0f, 0.001f);
	TestNearlyEqual(TEXT("his record at its end"), View.RivalMarkFraction, 1.0f, 0.001f);
	TestEqual(TEXT("You"), View.RivalYou, FString(TEXT("YOU 42.3")));
	TestEqual(TEXT("Brock"), View.RivalBrock, FString(TEXT("BROCK 75.0 pts")));
	if (TestEqual(TEXT("RETRY, NEXT, MAP"), View.CardButtons.Num(), 3))
	{
		TestTrue(TEXT("RETRY"), View.CardButtons[0].Action == ECareerCardAction::Retry && View.CardButtons[0].Label == TEXT("RETRY"));
		TestTrue(TEXT("NEXT leads after a run that banked something"), View.CardButtons[1].Action == ECareerCardAction::Next && View.CardButtons[1].bPrimary && !View.CardButtons[0].bPrimary);
		TestTrue(TEXT("MAP"), View.CardButtons[2].Action == ECareerCardAction::Map && !View.CardButtons[2].bPrimary);
	}
	TestTrue(TEXT("The card's lines carry the score and the followers"), View.CardLines().Contains(View.CardScore) && View.CardLines().Contains(View.CardFollowers));

	// The followers count up: nothing at first, part of the way, all of it from 1.2 s on, never past.
	TestEqual(TEXT("At 0 s"), CareerHUD::BuildView(In, 0.0f).CardFollowers, FString(TEXT("+0 followers  ·  400 total")));
	const int32 Half = CareerHUD::CountUp(473, 0.5f * CareerHUD::FollowerCountSeconds);
	TestTrue(FString::Printf(TEXT("Half way through it shows some but not all (%d)"), Half), Half > 0 && Half < 473);
	TestTrue(TEXT("and only goes up"), CareerHUD::CountUp(473, 0.9f) >= Half);
	TestEqual(TEXT("All of it at the end"), CareerHUD::CountUp(473, CareerHUD::FollowerCountSeconds), 473);
	TestEqual(TEXT("and after"), CareerHUD::CountUp(473, 60.0f), 473);

	// A run that beat Brock, banked nothing new, with nowhere next to go.
	In.Score = 80.0f;
	In.Goals[1].bBankedThisRun = In.Goals[2].bBankedThisRun = false;
	In.bNewBest = false;
	In.TierNow = In.TierBefore;
	In.bHasNext = false;
	View = CareerHUD::BuildView(In);
	TestTrue(TEXT("Brock is beaten above his record"), View.bRivalBeaten);
	TestNearlyEqual(TEXT("the bar is full"), View.RivalScoreFraction, 1.0f, 0.001f);
	TestNearlyEqual(TEXT("and his mark falls behind"), View.RivalMarkFraction, 75.0f / 80.0f, 0.001f);
	TestEqual(TEXT("Not a new best: the best"), View.CardBest, FString(TEXT("Best 30.0")));
	TestTrue(TEXT("No goals line"), View.CardGoals.IsEmpty());
	TestTrue(TEXT("No tier line"), View.CardTier.IsEmpty());
	if (TestEqual(TEXT("RETRY and MAP"), View.CardButtons.Num(), 2))
	{
		TestTrue(TEXT("RETRY leads"), View.CardButtons[0].bPrimary && View.CardButtons[0].Action == ECareerCardAction::Retry);
		TestTrue(TEXT("MAP"), View.CardButtons[1].Action == ECareerCardAction::Map);
	}
	In.bHadPreviousBest = false;
	In.CountingJumps.Reset();
	In.bHasRival = false;
	View = CareerHUD::BuildView(In);
	TestEqual(TEXT("A first run says so"), View.CardBest, FString(TEXT("First clip here")));
	TestEqual(TEXT("No jumps"), View.CardJumps.Num() == 1 ? View.CardJumps[0] : FString(), FString(TEXT("No jumps counted")));
	TestFalse(TEXT("No rival, no bar"), View.bRival);

	// Nothing new while the rider is in the air: the card waits for the landing.
	In.bAirborne = true;
	View = CareerHUD::BuildView(In);
	TestFalse(TEXT("In the air: no card"), View.bCard);
	TestEqual(TEXT("and no buttons"), View.CardButtons.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfHUDCareerSessionState, "KiteSurf.HUD.CareerSessionOnTheHUDAndPauseMenu", CareerHUDTest::Flags)

bool FKiteSurfHUDCareerSessionState::RunTest(const FString& Parameters)
{
	using namespace CareerHUDTest;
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
	UCareerSubsystem* Career = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
	const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(CareerCatalog::MirrorLagoon);
	if (!TestTrue(TEXT("Controller, HUD, rider, career and Mirror Lagoon"), PC && HUD && Rider && Career && Stop && Stop->Sessions.Num() >= 2))
	{
		return false;
	}
	Career->SetWriteToDisk(false);
	Career->SetTravelEnabled(false);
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

	// Mirror Lagoon 1 on a 4 s battery, its first warm-up made a goal a riding start meets at once
	// (5 kn of speed), so the bank line, the pip and the card can be seen without a scripted jump.
	FCareerSessionDef Session = Stop->Sessions[0];
	Session.BatterySeconds = 4.0f;
	const FName FirstGoal = Session.Goals[0].Id;
	const FString FirstTitle = Session.Goals[0].Title.ToString();
	Session.Goals[0].Type = ECareerGoalType::PeakSpeed;
	Session.Goals[0].Target = 5.0f;

	HUD->UpdateCareerLayer(0.016f);
	TestFalse(TEXT("Free ride: no career row"), HUD->GetCareerView().bRow);
	TestFalse(TEXT("and no card to tap"), HUD->IsCardInputLive());

	ACareerSessionDirector* Director = ACareerSessionDirector::StartInWorld(World, *Stop, Session, Rider, Career);
	if (!TestNotNull(TEXT("The session starts"), Director))
	{
		return false;
	}
	const float Dt = 1.0f / 60.0f;
	auto Frame = [&]()
	{
		Rider->Tick(Dt);
		if (IsValid(Director))
		{
			Director->UpdateSession(Dt);
		}
		HUD->UpdateCareerLayer(Dt);
	};
	const int32 FollowersBefore = Career->GetFollowers();
	TArray<FString> Notices;
	bool bSawRow = false;
	bool bPipFilledWhileRunning = false;
	for (int32 I = 0; I < 12 * 60 && Director->GetPhase() != ECareerSessionPhase::Finished; ++I)
	{
		Frame();
		const FString Notice = HUD->GetJumpRejectionText();
		if (!Notice.IsEmpty() && (Notices.Num() == 0 || Notices.Last() != Notice))
		{
			Notices.Add(Notice);
		}
		const FCareerHUDView& View = HUD->GetCareerView();
		if (View.bRow)
		{
			bSawRow = true;
			bPipFilledWhileRunning = bPipFilledWhileRunning || (View.Pips.Num() == Session.Goals.Num() && View.Pips[0].bFilled && View.Pips[0].bThisRun);
		}
	}
	TestTrue(TEXT("The battery row shows while the battery runs"), bSawRow);
	TestTrue(TEXT("The banked goal's pip fills while the run goes on"), bPipFilledWhileRunning);
	TestTrue(FString::Printf(TEXT("The session's start is said first (%s)"), *FString::Join(Notices, TEXT(" | "))),
		Notices.Num() > 0 && Notices[0] == FString::Printf(TEXT("%s: %s"), *Stop->Title.ToString(), *Session.Title.ToString()));
	TestTrue(FString::Printf(TEXT("then the goal banked, with its tier (%s)"), *FString::Join(Notices, TEXT(" | "))),
		Notices.Contains(FString::Printf(TEXT("WARM-UP: %s"), *FirstTitle)));
	TestFalse(TEXT("The end is the card's to say, not a notice"), Notices.ContainsByPredicate([](const FString& N) { return N.Contains(TEXT("BATTERY DEAD")); }));

	if (!TestEqual(TEXT("The battery dies"), Director->GetPhase(), ECareerSessionPhase::Finished))
	{
		return false;
	}
	Frame();
	const FCareerHUDView Card = HUD->GetCareerView();
	TestTrue(TEXT("The results card is up"), Card.bCard);
	TestFalse(TEXT("and the row gone"), Card.bRow);
	TestEqual(TEXT("with the goal banked in this run"), Card.CardGoals, FString::Printf(TEXT("BANKED  %s"), *FirstTitle));
	TestEqual(TEXT("one of four"), Card.CardGoalCount, FString(TEXT("GOALS 1 / 4")));
	const int32 Gained = Career->GetFollowers() - FollowersBefore;
	TestEqual(TEXT("The run gained the warm-up's payout"), Gained, CareerCatalog::Get().Payouts.WarmUpGoal);
	TestFalse(FString::Printf(TEXT("The followers are still counting up when the card appears (%s)"), *Card.CardFollowers), Card.CardFollowers.StartsWith(FString::Printf(TEXT("+%d "), Gained)));
	for (int32 I = 0; I < 90; ++I)
	{
		Frame();
	}
	TestEqual(TEXT("and reach the gain"), HUD->GetCareerView().CardFollowers,
		FString::Printf(TEXT("+%s followers  ·  %s total"), *CareerHUD::FormatCount(Gained), *CareerHUD::FormatCount(Career->GetFollowers())));
	TestTrue(TEXT("Mirror Lagoon's jam record is Brock's bar"), HUD->GetCareerView().bRival && HUD->GetCareerView().RivalBrock.StartsWith(TEXT("BROCK 75.0")));
	if (TestEqual(TEXT("RETRY, NEXT and MAP"), HUD->GetCareerView().CardButtons.Num(), 3))
	{
		TestTrue(TEXT("NEXT leads: the stop has more to bank"), HUD->GetCareerView().CardButtons[1].bPrimary);
	}

	// The card's pills take taps where they are laid out.
	const FKiteHUDLayout L = FKiteHUDLayout::Compute(FVector2D(1920.0, 1080.0), FMargin(0.0f), false);
	HUD->LayOutCareerCard(L, 52.0f);
	TestTrue(TEXT("The card is laid out with its three pills"), HUD->GetCareerCardGeometry().IsValid() && HUD->GetCareerCardGeometry().Buttons.Num() == 3);
	TestTrue(TEXT("The pills take taps"), HUD->IsCardInputLive());
	const FBox2D Pill = HUD->GetCardButtonViewBox(0);
	TestTrue(TEXT("RETRY has a place in the view"), Pill.bIsValid && Pill.Min.X > 0.0 && Pill.Max.X < 1.0 && Pill.Min.Y > 0.0 && Pill.Max.Y < 1.0);
	TestFalse(TEXT("There is no fourth pill"), HUD->GetCardButtonViewBox(3).bIsValid);

	// The pause menu over the finished session: the goal list, then RESUME, RETRY, NEXT SESSION, GEAR, MAP, SETTINGS.
	HUD->ShowPauseMenu();
	if (UKiteSurfPauseMenuWidget* Pause = HUD->GetActivePauseMenuWidget())
	{
		const TArray<FString> Names = Pause->GetMenuItemNames();
		TestTrue(TEXT("The career's items"), Pause->ShowsCareerItems());
		TestTrue(FString::Printf(TEXT("RESUME, RETRY, NEXT SESSION, GEAR, MAP, SETTINGS in that order (%s)"), *FString::Join(Names, TEXT(", "))),
			Names.Num() >= 6 && Names[0] == TEXT("RESUME") && Names[1] == TEXT("RETRY") && Names[2] == TEXT("NEXT SESSION") && Names[3] == TEXT("GEAR") && Names[4] == TEXT("MAP") && Names[5] == TEXT("SETTINGS"));
		TestFalse(TEXT("No free ride items"), Names.Contains(TEXT("BEST-THREE SESSION")) || Names.Contains(TEXT("SCHOOL")) || Names.Contains(TEXT("MAIN MENU")));
		const TArray<FString> Goals = Pause->GetCareerGoalLines();
		if (TestEqual(TEXT("The goal list in full"), Goals.Num(), 4))
		{
			TestEqual(TEXT("The banked one"), Goals[0], FString::Printf(TEXT("WARM-UP  %s  BANKED"), *FirstTitle));
			TestTrue(TEXT("The sick one, not banked"), Goals[3].StartsWith(TEXT("SICK  ")) && !Goals[3].Contains(TEXT("BANKED")));
		}
		TestFalse(TEXT("Under the pause menu the card's pills wait"), HUD->IsCardInputLive());
		// RETRY from the menu: the session runs again and the ride resumes.
		Pause->GetNavigator().Select(1);
		Pause->GetNavigator().HandleKey(EKeys::Enter);
		TestEqual(TEXT("RETRY starts the battery again"), Director->GetPhase(), ECareerSessionPhase::Running);
		TestFalse(TEXT("and the ride resumes"), World->IsPaused());
	}
	else
	{
		AddError(TEXT("The pause menu did not open"));
	}
	HUD->HidePauseMenu();
	Frame();
	TestTrue(TEXT("After RETRY the row is back"), HUD->GetCareerView().bRow);
	TestFalse(TEXT("and the card gone"), HUD->GetCareerView().bCard || HUD->IsCardInputLive());
	TestTrue(TEXT("The goal banked last run keeps its pip"), HUD->GetCareerView().Pips.Num() > 0 && HUD->GetCareerView().Pips[0].bFilled && !HUD->GetCareerView().Pips[0].bThisRun);

	// To the end again, then NEXT on the card: the stop's second session.
	for (int32 I = 0; I < 12 * 60 && Director->GetPhase() != ECareerSessionPhase::Finished; ++I)
	{
		Frame();
	}
	Frame();
	HUD->LayOutCareerCard(L, 52.0f);
	if (TestTrue(TEXT("The card is up again"), HUD->GetCareerView().bCard && HUD->IsCardInputLive()))
	{
		TestTrue(TEXT("Tapping NEXT does it"), HUD->PressCardButton(1));
		// This career's game instance has no world, so the session waits for its rider as it does across a map change.
		TestEqual(TEXT("NEXT asks for the stop's second session"), Career->GetPendingSessionId(), Stop->Sessions[1].Id);
		Director = Career->StartPendingSession(Rider);
		TestTrue(TEXT("The stop's second session is on"), Director && Director->GetSessionId() == Stop->Sessions[1].Id && Director->IsRunActive());
		Frame();
		TestTrue(TEXT("with its own row"), HUD->GetCareerView().bRow && !HUD->GetCareerView().bCard);
	}
	// MAP leaves the water (with travel off, the session only ends).
	TestTrue(TEXT("MAP is done"), HUD->HandleCareerAction(ECareerCardAction::Map));
	Director = nullptr;
	TestNull(TEXT("No session is left on the water"), ACareerSessionDirector::FindInWorld(World));
	HUD->UpdateCareerLayer(Dt);
	TestFalse(TEXT("and the HUD shows no career"), HUD->GetCareerView().bRow || HUD->GetCareerView().bCard);
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
