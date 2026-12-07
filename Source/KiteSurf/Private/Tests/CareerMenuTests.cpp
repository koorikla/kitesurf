#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "HAL/FileManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerMap.h"
#include "Career/CareerRules.h"
#include "Career/CareerSubsystem.h"
#include "School/LessonSubsystem.h"
#include "School/SchoolOnboarding.h"
#include "UI/KiteSurfCareerMapWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfGearWidget.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfMenuLayout.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "UI/KiteSurfSaveGame.h"
#include "UI/KiteSurfSchoolWidget.h"
#include "UI/KiteSurfShackWidget.h"

// The career map and the menus round it (docs/story.md section 7, CR4): the main menu's entries, the
// map's nodes from a save, that a locked stop or session starts nothing, what CONTINUE picks, and that
// FREE RIDE is one press from the main menu on a new, an old and a career save. No test writes the
// player's save or opens a level: every subsystem has disk writes and travel off.

// Named, not anonymous, so a unity build cannot merge these with another file's helpers.
namespace CareerMenuTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A game world with an engine context (a gear screen's preview needs one) and no game instance. */
	struct FMenuWorld
	{
		UWorld* World = nullptr;

		FMenuWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (World && GEngine)
			{
				GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			}
		}

		~FMenuWorld()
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
	};

	/** A career that never writes the player's save and never opens a level. */
	UCareerSubsystem* MakeCareer(const FCareerSave& Save = FCareerSave())
	{
		UCareerSubsystem* Career = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
		Career->SetWriteToDisk(false);
		Career->SetTravelEnabled(false);
		UKiteSurfSaveGame* SaveGame = NewObject<UKiteSurfSaveGame>();
		SaveGame->Career = Save;
		Career->LoadFromSaveGame(*SaveGame);
		return Career;
	}

	UKiteSurfCareerMapWidget* MakeMap(UWorld* World, UCareerSubsystem* Career)
	{
		UKiteSurfCareerMapWidget* Map = World ? CreateWidget<UKiteSurfCareerMapWidget>(World, UKiteSurfCareerMapWidget::StaticClass()) : nullptr;
		if (Map)
		{
			Map->SetCareerSubsystem(Career);
		}
		return Map;
	}

	void BankSession(FCareerSave& Save, const FCareerSessionDef& Session, const FCareerData& Data)
	{
		for (const FCareerGoal& Goal : Session.Goals)
		{
			CareerRules::BankGoal(Save, Goal.Id, Data);
		}
	}

	/** The game's career: since CR9, Tradewind Channel has its sessions, so the road has a second stop to lock and open. */
	FCareerData DataWithTwoStops()
	{
		return CareerCatalog::Get();
	}

	/** A save with five goals banked at Shack Bay, home, so Mirror Lagoon is open (docs/story.md section 5). */
	FCareerSave LagoonOpenSave()
	{
		const FCareerData& Data = CareerCatalog::Get();
		FCareerSave Save;
		int32 Banked = 0;
		for (const FCareerSessionDef& Session : Data.FindStop(CareerCatalog::ShackBay)->Sessions)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Banked < Data.GoalsToOpenNext)
				{
					Banked += CareerRules::BankGoal(Save, Goal.Id, Data) ? 1 : 0;
				}
			}
		}
		return Save;
	}

	/** The player's Settings save, before and after: it must come out of a test unchanged. */
	struct FSettingsGuard
	{
		FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), UKiteSurfSaveGame::DefaultSaveSlot + TEXT(".sav"));
		bool bExisted = false;
		FString Hash;

		FSettingsGuard()
		{
			bExisted = IFileManager::Get().FileExists(*Path);
			Hash = bExisted ? LexToString(FMD5Hash::HashFile(*Path)) : FString();
		}

		void Check(FAutomationTestBase& Test) const
		{
			const bool bExists = IFileManager::Get().FileExists(*Path);
			Test.TestEqual(TEXT("The Settings save is neither made nor removed"), bExists, bExisted);
			if (bExisted && bExists)
			{
				Test.TestEqual(TEXT("The Settings save's contents are unchanged (MD5)"), LexToString(FMD5Hash::HashFile(*Path)), Hash);
			}
		}
	};

	/**
	 * A game instance initialised as a standalone game (its own world and subsystems; Init read this
	 * machine's Settings slot), then given a career save in memory and the default loadout, with no
	 * disk writes and no travel. Shut down with the fixture.
	 */
	struct FStandaloneGame
	{
		UKiteSurfGameInstance* GI = nullptr;
		UWorld* World = nullptr;
		UCareerSubsystem* Career = nullptr;
		ULessonSubsystem* Lessons = nullptr;
		float VolumeBefore = 1.0f;

		explicit FStandaloneGame(const FCareerSave& Save)
		{
			VolumeBefore = FApp::GetVolumeMultiplier(); // Init applies the Settings slot's volume
			GI = NewObject<UKiteSurfGameInstance>(GEngine);
			GI->InitializeStandalone();
			World = GI->GetWorld();
			Career = GI->GetSubsystem<UCareerSubsystem>();
			Lessons = GI->GetSubsystem<ULessonSubsystem>();
			if (USchoolOnboardingSubsystem* Onboarding = GI->GetSubsystem<USchoolOnboardingSubsystem>())
			{
				Onboarding->SetWriteToDisk(false);
			}
			if (Lessons)
			{
				Lessons->SetWriteToDisk(false);
				Lessons->SetTravelEnabled(false);
			}
			if (Career)
			{
				Career->SetWriteToDisk(false);
				Career->SetTravelEnabled(false);
				UKiteSurfSaveGame* SaveGame = NewObject<UKiteSurfSaveGame>();
				SaveGame->Career = Save;
				Career->LoadFromSaveGame(*SaveGame);
			}
			GI->ApplyDefaultLoadout();
		}

		~FStandaloneGame()
		{
			if (Career)
			{
				Career->ClearPendingSession();
			}
			if (Lessons)
			{
				Lessons->ClearPendingLesson();
			}
			if (GI)
			{
				GI->Shutdown();
			}
			if (World && GEngine)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
			FApp::SetVolumeMultiplier(VolumeBefore);
		}

		bool IsValid() const { return GI && World && Career && Lessons; }
	};
}

// The main menu: FREE RIDE (the item named PLAY), CAREER, KITE SHACK, SETTINGS, then the rest. CAREER
// opens the map and KITE SHACK the hub, whose TIPS and GEAR are the lesson menu and the gear screen;
// each BACK goes one screen up.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUICareerMainMenuEntries, "KiteSurf.UI.CareerMainMenuEntries", CareerMenuTest::Flags)

bool FKiteSurfUICareerMainMenuEntries::RunTest(const FString& Parameters)
{
	using namespace CareerMenuTest;
	FMenuWorld Fx;
	UKiteSurfMainMenuWidget* MainMenu = Fx.World ? CreateWidget<UKiteSurfMainMenuWidget>(Fx.World, UKiteSurfMainMenuWidget::StaticClass()) : nullptr;
	if (!TestNotNull(TEXT("Main menu created"), MainMenu))
	{
		return false;
	}
	const TArray<FString> Names = MainMenu->GetMenuItemNames();
	if (!TestTrue(TEXT("At least four entries"), Names.Num() >= 4))
	{
		return false;
	}
	TestEqual(TEXT("The free ride first (its item keeps the name PLAY)"), Names[0], FString(TEXT("PLAY")));
	TestEqual(TEXT("CAREER"), Names[1], FString(TEXT("CAREER")));
	TestEqual(TEXT("KITE SHACK"), Names[2], FString(TEXT("KITE SHACK")));
	TestEqual(TEXT("SETTINGS"), Names[3], FString(TEXT("SETTINGS")));
	TestFalse(TEXT("GEAR and SCHOOL moved into the shack"), Names.Contains(TEXT("GEAR")) || Names.Contains(TEXT("SCHOOL")));
	TestEqual(TEXT("With no career played the line under CAREER invites"), MainMenu->GetCareerLineText().ToString(), FString(TEXT("Career: start the season")));
	TestFalse(TEXT("and FREE RIDE leads"), MainMenu->IsCareerLeading());

	// CAREER opens the map in place of the menu; its BACK comes back.
	FKiteMenuNavigator& Nav = MainMenu->GetNavigator();
	Nav.Select(1);
	Nav.HandleKey(EKeys::Enter);
	UKiteSurfCareerMapWidget* Map = MainMenu->ActiveCareerMapWidget;
	if (!TestNotNull(TEXT("CAREER opens the career map"), Map))
	{
		return false;
	}
	TestEqual(TEXT("in place of the main menu"), MainMenu->GetVisibility(), ESlateVisibility::Collapsed);
	Map->GetNavigator().Select(Map->GetBackItem());
	Map->GetNavigator().HandleKey(EKeys::Enter);
	TestNull(TEXT("BACK closes the map"), MainMenu->ActiveCareerMapWidget.Get());
	TestEqual(TEXT("and shows the main menu"), MainMenu->GetVisibility(), ESlateVisibility::Visible);

	// KITE SHACK: the hub over the lesson menu and the gear screen.
	MainMenu->GetNavigator().Select(2);
	MainMenu->GetNavigator().HandleKey(EKeys::Enter);
	UKiteSurfShackWidget* Shack = MainMenu->ActiveShackWidget;
	if (!TestNotNull(TEXT("KITE SHACK opens the shack"), Shack))
	{
		return false;
	}
	TestEqual(TEXT("in place of the main menu"), MainMenu->GetVisibility(), ESlateVisibility::Collapsed);
	const TArray<FString> ShackNames = Shack->GetMenuItemNames();
	TestTrue(TEXT("The shack: TIPS, GEAR, POSTCARDS, BACK"), ShackNames.Num() == 4 && ShackNames[0] == TEXT("TIPS") && ShackNames[1] == TEXT("GEAR") && ShackNames[2] == TEXT("POSTCARDS") && ShackNames[3] == TEXT("BACK"));

	Shack->GetNavigator().Select(1);
	Shack->GetNavigator().HandleKey(EKeys::Enter);
	if (TestNotNull(TEXT("GEAR opens the gear screen"), MainMenu->ActiveGearWidget.Get()))
	{
		TestEqual(TEXT("in place of the shack"), Shack->GetVisibility(), ESlateVisibility::Collapsed);
		MainMenu->ActiveGearWidget->Cancel();
		TestNull(TEXT("Its BACK closes it"), MainMenu->ActiveGearWidget.Get());
		TestEqual(TEXT("and shows the shack"), Shack->GetVisibility(), ESlateVisibility::Visible);
		TestEqual(TEXT("not the main menu"), MainMenu->GetVisibility(), ESlateVisibility::Collapsed);
	}

	Shack->GetNavigator().Select(0);
	Shack->GetNavigator().HandleKey(EKeys::Enter);
	if (TestNotNull(TEXT("TIPS opens the lesson menu"), MainMenu->ActiveSchoolWidget.Get()))
	{
		TestEqual(TEXT("in place of the shack"), Shack->GetVisibility(), ESlateVisibility::Collapsed);
		MainMenu->ActiveSchoolWidget->Close();
		TestNull(TEXT("Its BACK closes it"), MainMenu->ActiveSchoolWidget.Get());
		TestEqual(TEXT("and shows the shack"), Shack->GetVisibility(), ESlateVisibility::Visible);
	}

	Shack->Close();
	TestNull(TEXT("The shack's BACK closes it"), MainMenu->ActiveShackWidget.Get());
	TestEqual(TEXT("and shows the main menu"), MainMenu->GetVisibility(), ESlateVisibility::Visible);

	// The gear screen opened straight from the menu (kitesurf.OpenGear) still comes back to the menu.
	MainMenu->OnGearClicked();
	if (MainMenu->ActiveGearWidget)
	{
		MainMenu->ActiveGearWidget->Cancel();
	}
	TestEqual(TEXT("Gear without the shack returns to the main menu"), MainMenu->GetVisibility(), ESlateVisibility::Visible);
	return true;
}

// The map's nodes from a save: coming soon for a stop that is not built, locked for one not reached,
// open otherwise, with the goals banked, the stamp and the van's stop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUICareerMapNodeStates, "KiteSurf.UI.CareerMapNodeLockStateFromSave", CareerMenuTest::Flags)

bool FKiteSurfUICareerMapNodeStates::RunTest(const FString& Parameters)
{
	using namespace CareerMenuTest;
	const FCareerData& Game = CareerCatalog::Get();
	{
		// The game as it ships: Shack Bay, Mirror Lagoon and Tradewind Channel have sessions.
		const FCareerSave New;
		const TArray<FCareerMapNode> Nodes = CareerMap::BuildNodes(New, Game);
		if (!TestEqual(TEXT("Six stops on the map"), Nodes.Num(), 6))
		{
			return false;
		}
		TestEqual(TEXT("In road order"), Nodes[0].StopId, CareerCatalog::ShackBay);
		TestEqual(TEXT("numbered from 1"), Nodes[1].Number, 2);
		TestEqual(TEXT("Shack Bay, home, is open on a new save"), Nodes[0].State, ECareerStopState::Open);
		TestTrue(TEXT("and is where the van is"), Nodes[0].bCurrent);
		TestEqual(TEXT("with no goal banked"), CareerMap::NodeStatus(Nodes[0]).ToString(), FString::Printf(TEXT("0 / %d goals"), Nodes[0].GoalsTotal));
		TestTrue(TEXT("of its sessions' goals"), Nodes[0].GoalsTotal >= 9);
		TestEqual(TEXT("Mirror Lagoon is locked on a new save"), Nodes[1].State, ECareerStopState::Locked);
		TestFalse(TEXT("and not the van's stop"), Nodes[1].bCurrent);
		TestEqual(TEXT("Tradewind Channel is locked on a new save"), Nodes[2].State, ECareerStopState::Locked);
		TestFalse(TEXT("and not the van's stop"), Nodes[2].bCurrent);
		for (const int32 Index : { 3, 4 })
		{
			TestEqual(FString::Printf(TEXT("%s is coming soon"), *Nodes[Index].StopId.ToString()), Nodes[Index].State, ECareerStopState::ComingSoon);
			TestFalse(TEXT("and not the van's stop"), Nodes[Index].bCurrent);
		}
		TestEqual(TEXT("Stormbreak is on the map from the start, locked"), Nodes[5].State, ECareerStopState::Locked);
		TestEqual(TEXT("with the forecast in stamps"), CareerMap::StopStatus(New, CareerCatalog::Stormbreak, Game).ToString(), FString(TEXT("Locked: 2 stamps to go")));

		FCareerSave Stamped;
		Stamped.FindOrAddStop(CareerCatalog::ShackBay).bStamp = true;
		Stamped.FindOrAddStop(CareerCatalog::MirrorLagoon).bStamp = true;
		const TArray<FCareerMapNode> After = CareerMap::BuildNodes(Stamped, Game);
		TestTrue(TEXT("A stamp shows on its node"), After[0].bStamp && CareerMap::NodeStatus(After[0]).ToString().StartsWith(TEXT("Stamped")));
		// The contest is not built (CR10): with the stamps in, Stormbreak is no longer locked but coming soon.
		TestEqual(TEXT("and takes the lock off Stormbreak"), After[5].State, ECareerStopState::ComingSoon);
		TestFalse(TEXT("which still starts nothing"), CareerRules::IsStopOpen(Stamped, CareerCatalog::Stormbreak, Game));
	}
	{
		// A road with a second stop: locked until five goals are banked at the one before it.
		const FCareerData Data = DataWithTwoStops();
		FCareerSave Save = LagoonOpenSave();
		TestEqual(TEXT("Tradewind Channel is locked on a new save"), CareerMap::StopState(Save, CareerCatalog::TradewindChannel, Data), ECareerStopState::Locked);
		TestEqual(TEXT("and says what opens it"), CareerMap::StopStatus(Save, CareerCatalog::TradewindChannel, Data).ToString(),
			FString(TEXT("Locked: bank 5 goals at Mirror Lagoon (0 / 5)")));
		TestEqual(TEXT("Its node reads LOCKED"), CareerMap::NodeStatus(CareerMap::BuildNodes(Save, Data)[2]).ToString(), FString(TEXT("LOCKED")));
		const FCareerStopDef* Lagoon = Data.FindStop(CareerCatalog::MirrorLagoon);
		int32 Banked = 0;
		for (const FCareerSessionDef& Session : Lagoon->Sessions)
		{
			for (const FCareerGoal& Goal : Session.Goals)
			{
				if (Banked < 4)
				{
					Banked += CareerRules::BankGoal(Save, Goal.Id, Data) ? 1 : 0;
				}
			}
		}
		TestEqual(TEXT("Four goals: still locked"), CareerMap::StopState(Save, CareerCatalog::TradewindChannel, Data), ECareerStopState::Locked);
		TestEqual(TEXT("with the count"), CareerMap::StopStatus(Save, CareerCatalog::TradewindChannel, Data).ToString(),
			FString(TEXT("Locked: bank 5 goals at Mirror Lagoon (4 / 5)")));
		TestTrue(TEXT("The challenge is locked too"), CareerMap::ChallengeStatus(Save, CareerCatalog::MirrorLagoon, Data).ToString().EndsWith(TEXT(": locked")));
		CareerRules::BankGoal(Save, Lagoon->Sessions.Last().Goals.Last().Id, Data);
		TestEqual(TEXT("The fifth goal opens it"), CareerMap::StopState(Save, CareerCatalog::TradewindChannel, Data), ECareerStopState::Open);
		const TArray<FCareerMapNode> Nodes = CareerMap::BuildNodes(Save, Data);
		TestEqual(TEXT("Mirror Lagoon's node counts the goals"), Nodes[1].GoalsBanked, 5);
		TestEqual(TEXT("Tradewind Channel has its own"), CareerMap::NodeStatus(Nodes[2]).ToString(), FString::Printf(TEXT("0 / %d goals"), Data.FindStop(CareerCatalog::TradewindChannel)->NumGoals()));
		TestTrue(TEXT("The challenge opened with it"), CareerMap::ChallengeStatus(Save, CareerCatalog::MirrorLagoon, Data).ToString().Contains(TEXT("open")));
	}
	{
		// The widget shows the save of the career it is given.
		FMenuWorld Fx;
		FCareerSave Save = LagoonOpenSave();
		const FCareerStopDef* Lagoon = Game.FindStop(CareerCatalog::MirrorLagoon);
		CareerRules::BankGoal(Save, Lagoon->Sessions[0].Goals[0].Id, Game);
		Save.LastStop = CareerCatalog::MirrorLagoon;
		UKiteSurfCareerMapWidget* Map = MakeMap(Fx.World, MakeCareer(Save));
		if (!TestNotNull(TEXT("Map created"), Map))
		{
			return false;
		}
		const FCareerMapNode* Node = Map->FindNode(CareerCatalog::MirrorLagoon);
		TestTrue(TEXT("The map's Mirror Lagoon node has the banked goal"), Node && Node->GoalsBanked == 1 && Node->State == ECareerStopState::Open);
		TestEqual(TEXT("The map opens on the van's stop"), Map->GetFocusedStopId(), CareerCatalog::MirrorLagoon);
		TestEqual(TEXT("Its first session shows the goal"), Map->GetSessionStatusText(0).ToString(), FString::Printf(TEXT("1 / %d goals"), Lagoon->Sessions[0].Goals.Num()));
		TestTrue(TEXT("The header counts the stamps"), Map->GetHeaderStatsText().ToString().StartsWith(TEXT("STAMPS 0 / 3")));
		TestEqual(TEXT("The panel names the loadout"), Map->GetStopLoadoutText().ToString(), FString(TEXT("20 kn  ·  9 m LOOP  ·  138 cm")));
	}
	return true;
}

// A stop that is locked or coming soon starts nothing, by START, by the road, or by its session
// row; nor does a session that is not the stop's. An open stop's session starts.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUICareerLockedCannotStart, "KiteSurf.UI.CareerLockedStopOrSessionCannotStart", CareerMenuTest::Flags)

bool FKiteSurfUICareerLockedCannotStart::RunTest(const FString& Parameters)
{
	using namespace CareerMenuTest;
	const FCareerData& Game = CareerCatalog::Get();
	FMenuWorld Fx;
	UCareerSubsystem* Career = MakeCareer(LagoonOpenSave());
	UKiteSurfCareerMapWidget* Map = MakeMap(Fx.World, Career);
	if (!TestNotNull(TEXT("Map created"), Map))
	{
		return false;
	}
	const FCareerStopDef* Lagoon = Game.FindStop(CareerCatalog::MirrorLagoon);
	FKiteMenuNavigator& Nav = Map->GetNavigator();

	for (const FName StopId : { CareerCatalog::PierPoint, CareerCatalog::Stormbreak })
	{
		const FString Where = StopId.ToString();
		Map->FocusStop(StopId);
		TestFalse(Where + TEXT(": nothing to start"), Map->CanStartFocused());
		TestTrue(Where + TEXT(": no START label"), Map->GetStartLabel().IsEmpty());
		TestFalse(Where + TEXT(": StartFocusedSession refuses"), Map->StartFocusedSession());
		for (const int32 Item : { Map->GetStartItem(), Map->GetRoadItem(), Map->GetSessionsItem() })
		{
			Nav.Select(Item);
			Nav.HandleKey(EKeys::Enter);
		}
		TestTrue(Where + TEXT(": accept on START, the road and the sessions starts nothing"), Career->GetPendingSessionId().IsNone());
		// Another stop's session cannot be slipped in.
		Map->FocusSession(Lagoon->Sessions[0].Id);
		TestFalse(Where + TEXT(": Mirror Lagoon's session is not its own"), Map->CanStartFocused());
		TestFalse(Where + TEXT(": by the rules either"), CareerMap::CanStartSession(Career->GetSave(), StopId, Lagoon->Sessions[0].Id, Game));
	}
	TestFalse(TEXT("The subsystem refuses a locked stop too"), Career->StartSession(CareerCatalog::Stormbreak, Lagoon->Sessions[0].Id));
	TestTrue(TEXT("Still nothing pending"), Career->GetPendingSessionId().IsNone());

	// A locked stop with sessions: its sessions are locked with it.
	{
		const FCareerData Data = DataWithTwoStops();
		const FCareerSave New;
		TestFalse(TEXT("A session of a locked stop cannot start"), CareerMap::CanStartSession(New, CareerCatalog::TradewindChannel, TEXT("TC1"), Data));
		FCareerSave Open = New;
		for (const FCareerSessionDef& Session : Data.FindStop(CareerCatalog::MirrorLagoon)->Sessions)
		{
			BankSession(Open, Session, Data);
		}
		TestTrue(TEXT("and can once the stop is open"), CareerMap::CanStartSession(Open, CareerCatalog::TradewindChannel, TEXT("TC1"), Data));
		TestFalse(TEXT("A session the data does not have never starts"), CareerMap::CanStartSession(Open, CareerCatalog::TradewindChannel, TEXT("TC9"), Data));
	}

	// The open stop: its second session, chosen on the session row, starts from START.
	Map->FocusStop(CareerCatalog::MirrorLagoon);
	TestTrue(TEXT("Mirror Lagoon can start"), Map->CanStartFocused());
	Nav.Select(Map->GetSessionsItem());
	Nav.HandleKey(EKeys::Right);
	TestEqual(TEXT("Right on the session row moves to the second session"), Map->GetFocusedSessionId(), Lagoon->Sessions[1].Id);
	Nav.Select(Map->GetStartItem());
	Nav.HandleKey(EKeys::Enter);
	TestEqual(TEXT("START starts it: the session is pending"), Career->GetPendingSessionId(), Lagoon->Sessions[1].Id);
	TestEqual(TEXT("at its stop"), Career->GetPendingStopId(), CareerCatalog::MirrorLagoon);
	Career->ClearPendingSession();
	return true;
}

// CONTINUE: the stop's last session while it has a goal to bank, else the first unfinished one in
// order; the map opens on it with START selected, so one press continues the season.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUICareerContinue, "KiteSurf.UI.CareerContinuePicksNextUnfinishedSession", CareerMenuTest::Flags)

bool FKiteSurfUICareerContinue::RunTest(const FString& Parameters)
{
	using namespace CareerMenuTest;
	const FCareerData& Game = CareerCatalog::Get();
	const FCareerStopDef* Lagoon = Game.FindStop(CareerCatalog::MirrorLagoon);
	if (!TestTrue(TEXT("Mirror Lagoon has three sessions"), Lagoon && Lagoon->Sessions.Num() == 3))
	{
		return false;
	}
	const FName First = Lagoon->Sessions[0].Id;
	const FName Second = Lagoon->Sessions[1].Id;
	const FName Third = Lagoon->Sessions[2].Id;

	FCareerSave Save;
	TestEqual(TEXT("A new save continues at the first session"), CareerMap::ContinueSession(Save, CareerCatalog::MirrorLagoon, Game), First);
	TestTrue(TEXT("A stop without sessions has none"), CareerMap::ContinueSession(Save, CareerCatalog::PierPoint, Game).IsNone());
	BankSession(Save, Lagoon->Sessions[0], Game);
	TestEqual(TEXT("The first session done: the second"), CareerMap::ContinueSession(Save, CareerCatalog::MirrorLagoon, Game), Second);
	CareerRules::RecordRun(Save, Third, 12.0f, Game);
	TestEqual(TEXT("The third was played last and is unfinished: the third"), CareerMap::ContinueSession(Save, CareerCatalog::MirrorLagoon, Game), Third);
	BankSession(Save, Lagoon->Sessions[2], Game);
	TestEqual(TEXT("The third done: back to the second, the one left"), CareerMap::ContinueSession(Save, CareerCatalog::MirrorLagoon, Game), Second);
	FCareerSave Done = Save;
	BankSession(Done, Lagoon->Sessions[1], Game);
	TestEqual(TEXT("Everything banked: the last one played"), CareerMap::ContinueSession(Done, CareerCatalog::MirrorLagoon, Game), Third);

	FMenuWorld Fx;
	{
		// A new save: START, not CONTINUE, on the first session.
		UCareerSubsystem* Career = MakeCareer();
		UKiteSurfCareerMapWidget* Map = MakeMap(Fx.World, Career);
		if (!TestNotNull(TEXT("Map created"), Map))
		{
			return false;
		}
		TestEqual(TEXT("New save: the map opens on Shack Bay, home"), Map->GetFocusedStopId(), CareerCatalog::ShackBay);
		TestEqual(TEXT("and its first session"), Map->GetFocusedSessionId(), Game.FindStop(CareerCatalog::ShackBay)->Sessions[0].Id);
		TestTrue(TEXT("The button reads START"), Map->GetStartLabel().ToString().StartsWith(TEXT("START  ·  ")));
	}
	{
		// The save above: the map opens on the second session with CONTINUE selected, and accept starts it.
		UCareerSubsystem* Career = MakeCareer(Save);
		UKiteSurfCareerMapWidget* Map = MakeMap(Fx.World, Career);
		if (!TestNotNull(TEXT("Map created"), Map))
		{
			return false;
		}
		TestEqual(TEXT("CONTINUE's stop"), Map->GetContinueStopId(), CareerCatalog::MirrorLagoon);
		TestEqual(TEXT("CONTINUE's session"), Map->GetContinueSessionId(), Second);
		TestEqual(TEXT("The map opens on it"), Map->GetFocusedSessionId(), Second);
		TestEqual(TEXT("The button reads CONTINUE with the session's name"), Map->GetStartLabel().ToString(),
			FString::Printf(TEXT("CONTINUE  ·  %s"), *Lagoon->Sessions[1].Title.ToString()));
		FKiteMenuNavigator& Nav = Map->GetNavigator();
		TestEqual(TEXT("with the button selected"), Nav.GetSelected(), Map->GetStartItem());
		// Another session in focus: the button starts that one and says START.
		Map->FocusSession(First);
		TestTrue(TEXT("Another session in focus reads START"), Map->GetStartLabel().ToString().StartsWith(TEXT("START  ·  ")));
		Map->FocusStop(CareerCatalog::MirrorLagoon);
		Nav.HandleKey(EKeys::Enter);
		TestEqual(TEXT("One press continues: the second session is pending"), Career->GetPendingSessionId(), Second);
		Career->ClearPendingSession();

		// Continue() goes there whatever is in focus.
		UKiteSurfCareerMapWidget* Again = MakeMap(Fx.World, Career);
		Again->FocusStop(CareerCatalog::Stormbreak);
		TestTrue(TEXT("Continue() starts from a locked stop's panel"), Again->Continue());
		TestEqual(TEXT("the next unfinished session"), Career->GetPendingSessionId(), Second);
		Career->ClearPendingSession();
	}
	return true;
}

// FREE RIDE is one press from the main menu: on a new save and on an old one (from before the
// career) it is the item selected when the menu opens; once the career is under way CAREER is
// selected and FREE RIDE is still the first item, one press, no screen in between. A session left
// with MAP comes back to the map.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUICareerFreeRide, "KiteSurf.UI.CareerFreeRideIsOneActivation", CareerMenuTest::Flags)

bool FKiteSurfUICareerFreeRide::RunTest(const FString& Parameters)
{
	using namespace CareerMenuTest;
	const FCareerData& Game = CareerCatalog::Get();
	const FCareerStopDef* Lagoon = Game.FindStop(CareerCatalog::MirrorLagoon);
	const FSettingsGuard Settings;

	FCareerSave Old;
	Old.bGrandfathered = true;
	FCareerSave Played;
	CareerRules::RecordRun(Played, Lagoon->Sessions[0].Id, 20.0f, Game);

	struct FCase
	{
		const TCHAR* Name;
		FCareerSave Save;
		bool bCareerLeads;
	};
	const FCase Cases[] = { { TEXT("new save"), FCareerSave(), false }, { TEXT("old save"), Old, false }, { TEXT("career save"), Played, true } };
	for (const FCase& Case : Cases)
	{
		FStandaloneGame T(Case.Save);
		if (!TestTrue(FString::Printf(TEXT("%s: a standalone game with a career"), Case.Name), T.IsValid()))
		{
			return false;
		}
		UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(T.World, UKiteSurfMainMenuWidget::StaticClass());
		if (!TestNotNull(TEXT("Main menu created"), MainMenu))
		{
			return false;
		}
		const FString Where = Case.Name;
		const TArray<FString> Names = MainMenu->GetMenuItemNames();
		TestEqual(Where + TEXT(": the free ride is the first item"), Names.IsValidIndex(0) ? Names[0] : FString(), FString(TEXT("PLAY")));
		TestEqual(Where + TEXT(": who leads"), MainMenu->IsCareerLeading(), Case.bCareerLeads);
		FKiteMenuNavigator& Nav = MainMenu->GetNavigator();
		TestEqual(Where + TEXT(": the item selected as the menu opens"), Nav.GetSelected(), Case.bCareerLeads ? 1 : 0);
		if (Case.bCareerLeads)
		{
			TestEqual(Where + TEXT(": the line says where the season stands"), MainMenu->GetCareerLineText().ToString(), FString(TEXT("Career: Mirror Lagoon  ·  0 / 3 stamps")));
			Nav.Select(0);
		}
		// A career session left pending must not start on the free ride.
		T.Career->StartSession(CareerCatalog::ShackBay, Game.FindStop(CareerCatalog::ShackBay)->Sessions[0].Id);
		TestFalse(Where + TEXT(": a session was left pending"), T.Career->GetPendingSessionId().IsNone());
		Nav.HandleKey(EKeys::Enter);
		TestEqual(Where + TEXT(": one press starts the ride on the open ocean"), MainMenu->GetStartedRideMap(), FName(TEXT("L_OpenWater")));
		TestTrue(Where + TEXT(": with no screen in between"), !MainMenu->ActiveCareerMapWidget && !MainMenu->ActiveShackWidget && !MainMenu->ActiveGearWidget && !MainMenu->ActiveSchoolWidget);
		TestTrue(Where + TEXT(": as a free ride (no career session pending)"), T.Career->GetPendingSessionId().IsNone());
		TestTrue(Where + TEXT(": and no lesson"), T.Lessons->GetPendingLessonId().IsNone());

		// MAP from a session: the menu opens the map when it comes up, once.
		TestFalse(Where + TEXT(": no map asked for"), MainMenu->OpenRequestedScreen());
		T.Career->LeaveForMap(T.World);
		TestTrue(Where + TEXT(": MAP asks for the map"), T.Career->IsMapRequested());
		UKiteSurfMainMenuWidget* Back = CreateWidget<UKiteSurfMainMenuWidget>(T.World, UKiteSurfMainMenuWidget::StaticClass());
		TestTrue(Where + TEXT(": the menu that comes up opens it"), Back && Back->OpenRequestedScreen() && Back->ActiveCareerMapWidget);
		TestFalse(Where + TEXT(": once"), T.Career->IsMapRequested());
		if (Back && Back->ActiveCareerMapWidget)
		{
			Back->ActiveCareerMapWidget->Close();
			TestEqual(Where + TEXT(": the map's BACK shows the main menu"), Back->GetVisibility(), ESlateVisibility::Visible);
		}
	}
	Settings.Check(*this);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
