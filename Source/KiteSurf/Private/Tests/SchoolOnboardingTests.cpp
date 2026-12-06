#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfGameMode.h"
#include "KiteSurfHUD.h"
#include "KiteSurfUnits.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Misc/SecureHash.h"
#include "School/LessonCatalog.h"
#include "School/LessonDirector.h"
#include "School/LessonSubsystem.h"
#include "School/SchoolOnboarding.h"
#include "Career/CareerSubsystem.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfGearWidget.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "UI/KiteSurfSaveGame.h"
#include "WindComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

// Tests on the first-run tutorial (docs/tutorials.md S7): lessons A1 to A3 replace the old four-step
// HUD onboarding. PLAY on a first run starts A1 (the pending lesson, travel off), SKIP TUTORIAL goes to
// free ride and sets bSkipOnboarding, completed or skipped onboarding starts nothing, passing A3 sets
// bOnboardingCompleted, and the old prompt is gone from the HUD. Every subsystem here has disk writes
// and travel off, and the tests that use a real game instance check that the player's Settings save
// is unchanged.

// Named, not anonymous, so a unity build cannot merge these with another file's helpers.
namespace SchoolOnboardingTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const float TutorialFrameSeconds = 1.0f / 60.0f;

	/** A game instance that was never initialised (no disk read), with a lesson subsystem and the tutorial on it. */
	struct FBareTutorial
	{
		UKiteSurfGameInstance* GI = nullptr;
		ULessonSubsystem* Lessons = nullptr;
		USchoolOnboardingSubsystem* Onboarding = nullptr;

		FBareTutorial()
		{
			GI = NewObject<UKiteSurfGameInstance>();
			Lessons = NewObject<ULessonSubsystem>(GI);
			Lessons->SetWriteToDisk(false);
			Lessons->SetTravelEnabled(false);
			Onboarding = NewObject<USchoolOnboardingSubsystem>(GI);
			Onboarding->SetWriteToDisk(false);
			Onboarding->SetLessonSubsystem(Lessons);
		}
	};

	/** The player's Settings save, before and after: it must come out of a test unchanged. */
	struct FTutorialSettingsGuard
	{
		FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), UKiteSurfSaveGame::DefaultSaveSlot + TEXT(".sav"));
		bool bExisted = false;
		FDateTime Stamp;
		FString Hash;

		FTutorialSettingsGuard()
		{
			bExisted = IFileManager::Get().FileExists(*Path);
			Stamp = IFileManager::Get().GetTimeStamp(*Path);
			Hash = bExisted ? LexToString(FMD5Hash::HashFile(*Path)) : FString();
		}

		void Check(FAutomationTestBase& Test) const
		{
			const bool bExists = IFileManager::Get().FileExists(*Path);
			Test.TestEqual(TEXT("The Settings save is neither made nor removed"), bExists, bExisted);
			if (bExisted && bExists)
			{
				Test.TestEqual(TEXT("The Settings save's contents are unchanged (MD5)"), LexToString(FMD5Hash::HashFile(*Path)), Hash);
				Test.TestTrue(TEXT("The Settings save's time stamp is unchanged"), IFileManager::Get().GetTimeStamp(*Path) == Stamp);
			}
		}
	};

	/**
	 * A game instance initialised as a standalone game (its own world, Init made the subsystems and read
	 * the Settings slot), then set to a first run in memory: both flags off, no lesson progress, no disk
	 * writes, no travel. Shut down with the fixture.
	 */
	struct FStandaloneTutorial
	{
		UKiteSurfGameInstance* GI = nullptr;
		UWorld* World = nullptr;
		ULessonSubsystem* Lessons = nullptr;
		USchoolOnboardingSubsystem* Onboarding = nullptr;
		float VolumeBefore = 1.0f;

		FStandaloneTutorial()
		{
			VolumeBefore = FApp::GetVolumeMultiplier(); // Init applies the Settings slot's volume
			GI = NewObject<UKiteSurfGameInstance>(GEngine);
			GI->InitializeStandalone();
			World = GI->GetWorld();
			Lessons = GI->GetSubsystem<ULessonSubsystem>();
			Onboarding = GI->GetSubsystem<USchoolOnboardingSubsystem>();
			if (Lessons && Onboarding)
			{
				Lessons->SetWriteToDisk(false);
				Lessons->SetTravelEnabled(false);
				Onboarding->SetWriteToDisk(false);
				Lessons->ResetProgress();
				GI->SetSkipOnboarding(false);
				GI->SetOnboardingCompleted(false);
			}
		}

		~FStandaloneTutorial()
		{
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

		bool IsValid() const { return GI && World && Lessons && Onboarding; }

		/** A kite rider in steady 20 kn, possessed by a controller with a ride HUD. */
		AKiteRiderPawn* SpawnRide(AKiteSurfHUD*& OutHUD) const
		{
			OutHUD = nullptr;
			APlayerController* PC = World->SpawnActor<APlayerController>();
			AKiteSurfHUD* HUD = World->SpawnActor<AKiteSurfHUD>();
			AKiteRiderPawn* Rider = World->SpawnActor<AKiteRiderPawn>();
			if (!PC || !HUD || !Rider)
			{
				return nullptr;
			}
			Rider->bInterpolateRendering = false;
			if (UWindComponent* Wind = Rider->GetWind())
			{
				Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(20.0f), 0.0f, 0.0f);
				Wind->GustStrength = 0.0f;
				Wind->DirectionDriftDeg = 0.0f;
			}
			PC->SetPlayerState(World->SpawnActor<APlayerState>());
			HUD->PlayerOwner = PC;
			PC->MyHUD = HUD;
			PC->Possess(Rider);
			OutHUD = HUD;
			return Rider;
		}
	};

	/** A catalogue lesson cut to one step that passes on its first judged sample (any speed), so its result card comes at once. */
	FLessonDef TutorialQuickPass(const TCHAR* Id)
	{
		FLessonDef L = *LessonCatalog::Find(Id);
		FLessonObjective Any;
		Any.Metric = ELessonMetric::Channel;
		Any.Channel = ELessonChannel::Speed;
		Any.Min = 0.0f;
		L.Steps.SetNum(1);
		L.Steps[0].Objective = Any;
		L.Pass = Any;
		L.Stars.HigherBar.Reset();
		return L;
	}

	/** Steps the rider and the director until the director has a result card, for up to Seconds. */
	bool TutorialRideToCard(AKiteRiderPawn* Rider, ALessonDirector* Director, float Seconds)
	{
		for (float T = 0.0f; T < Seconds; T += TutorialFrameSeconds)
		{
			Rider->Tick(TutorialFrameSeconds);
			Director->UpdateLesson(TutorialFrameSeconds);
			if (Director->GetPhase() == ELessonPhase::Result
				&& (Director->GetOutcome() == ELessonOutcome::Passed || Director->GetOutcome() == ELessonOutcome::Failed))
			{
				return true;
			}
		}
		return false;
	}

	bool TutorialLineContains(const TArray<FString>& Lines, const TCHAR* Text)
	{
		return Lines.ContainsByPredicate([Text](const FString& L) { return L.Contains(Text); });
	}
}

using namespace SchoolOnboardingTest;

// A first run (neither completed nor skipped) starts A1: the subsystem keeps A1 as the pending lesson
// (travel is off; in the game L_FlatWater opens and the game mode starts it after the ride set-up), and
// the main menu's PLAY takes that path instead of the gear screen. With onboarding skipped, PLAY opens
// the gear screen as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolOnboardingFirstRunStartsA1, "KiteSurf.School.OnboardingFirstRunStartsA1", SchoolOnboardingTest::Flags)

bool FKiteSurfSchoolOnboardingFirstRunStartsA1::RunTest(const FString& Parameters)
{
	{
		FBareTutorial T;
		TestTrue(TEXT("A fresh game instance needs the tutorial"), T.Onboarding->NeedsFirstRunTutorial());
		TestEqual(TEXT("It starts with A1"), T.Onboarding->GetTutorialStartLessonId(), FName(TEXT("A1")));
		TestFalse(TEXT("Not running before PLAY"), T.Onboarding->IsTutorialRunning());
		TestTrue(TEXT("StartFirstRunTutorial starts it"), T.Onboarding->StartFirstRunTutorial());
		TestEqual(TEXT("A1 is the pending lesson"), T.Lessons->GetPendingLessonId(), FName(TEXT("A1")));
		TestTrue(TEXT("The tutorial is running"), T.Onboarding->IsTutorialRunning());
		TestFalse(TEXT("Starting it sets neither flag"), T.GI->bSkipOnboarding || T.GI->bOnboardingCompleted);

		// A player who left part-way (A1 passed) resumes at A2.
		T.Lessons->ClearPendingLesson();
		T.Lessons->RecordLessonResult(TEXT("A1"), true, 1, NAN, false);
		TestEqual(TEXT("A1 passed: the tutorial resumes at A2"), T.Onboarding->GetTutorialStartLessonId(), FName(TEXT("A2")));
		TestTrue(TEXT("and starts it"), T.Onboarding->StartFirstRunTutorial() && T.Lessons->GetPendingLessonId() == FName(TEXT("A2")));
	}

	// The main menu on a real game instance: the tutorial is offered, not forced (docs/tutorials.md
	// 3.1). Choosing the offer starts A1 as PLAY used to.
	const FTutorialSettingsGuard Settings;
	{
		FStandaloneTutorial T;
		if (!TestTrue(TEXT("A standalone game instance with the lesson subsystem and the tutorial"), T.IsValid()))
		{
			return false;
		}
		UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(T.World, UKiteSurfMainMenuWidget::StaticClass());
		if (!TestNotNull(TEXT("Main menu created"), MainMenu))
		{
			return false;
		}
		TestTrue(TEXT("A first run: the menu offers the kite school"), MainMenu->ShouldOfferSchool());
		const int32 Offer = MainMenu->GetMenuItemNames().IndexOfByKey(TEXT("KITE SCHOOL"));
		TestEqual(TEXT("as the last item, under the menu"), Offer, MainMenu->GetMenuItemNames().Num() - 1);
		MainMenu->GetNavigator().Select(Offer);
		MainMenu->GetNavigator().HandleKey(EKeys::Enter);
		TestEqual(TEXT("Choosing the offer: A1 is pending"), T.Lessons->GetPendingLessonId(), FName(TEXT("A1")));
		TestNull(TEXT("and there is no gear screen"), MainMenu->ActiveGearWidget.Get());
		TestTrue(TEXT("The tutorial is running"), T.Onboarding->IsTutorialRunning());

		// Skipped: no offer, and PLAY is a free ride.
		T.Lessons->ClearPendingLesson();
		T.GI->SetSkipOnboarding(true);
		TestFalse(TEXT("Skipped: no offer"), MainMenu->ShouldOfferSchool());
		MainMenu->FocusFirst();
		TestFalse(TEXT("and no offer item"), MainMenu->GetMenuItemNames().Contains(TEXT("KITE SCHOOL")));
		MainMenu->OnPlayClicked();
		TestTrue(TEXT("Skipped: nothing pending"), T.Lessons->GetPendingLessonId().IsNone());
		TestEqual(TEXT("PLAY starts the ride"), MainMenu->GetStartedRideMap(), FName(TEXT("L_OpenWater")));
	}
	Settings.Check(*this);
	return true;
}

// PLAY on a first run is a free ride with the default loadout, not lesson A1 (docs/tutorials.md 3.1):
// nothing pending, the tutorial not running, no gear screen, the open ocean, and a rider rigged with
// the 9 m loop kite in 20 kn on the 138. A lesson left pending is dropped.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfPlayStartsFreeRideWithDefaultLoadout, "KiteSurf.UI.PlayStartsFreeRideWithDefaultLoadout", SchoolOnboardingTest::Flags)

bool FKiteSurfPlayStartsFreeRideWithDefaultLoadout::RunTest(const FString& Parameters)
{
	{
		// What a new player has: a game instance and a save that never saw a disk.
		const UKiteSurfGameInstance* Fresh = NewObject<UKiteSurfGameInstance>();
		TestTrue(TEXT("A new game instance has the default loadout"), Fresh->HasDefaultLoadout());
		TestEqual(TEXT("wind (kn)"), Fresh->PendingWindKnots, 20.0f);
		TestEqual(TEXT("kite (m2)"), Fresh->KiteSizeM2, 9.0f);
		TestEqual(TEXT("kite model"), Fresh->KiteModel, EKiteModel::Loop);
		TestEqual(TEXT("board"), Fresh->BoardSize, EBoardSize::Medium);
		TestEqual(TEXT("map"), Fresh->PendingMapName, FString(TEXT("L_OpenWater")));
		TestEqual(TEXT("The main menu's line says what PLAY rides"), Fresh->GetLoadoutSummary(), FString(TEXT("9 m LOOP  ·  20 kn  ·  Open Ocean")));
		const UKiteSurfSaveGame* NewSave = UKiteSurfSaveGame::LoadOrCreateSettings(TEXT("KiteSurfTest_NoSuchSlot"));
		TestTrue(TEXT("A new save is the default loadout"), NewSave && NewSave->WindStrengthKnots == 20.0f && NewSave->KiteSizeM2 == 9.0f
			&& NewSave->KiteModelIndex == static_cast<int32>(EKiteModel::Loop) && NewSave->BoardSizeIndex == static_cast<int32>(EBoardSize::Medium));
		TestEqual(TEXT("at the current version"), NewSave ? NewSave->SaveVersion : -1, UKiteSurfSaveGame::CurrentVersion);
	}

	const FTutorialSettingsGuard Settings;
	{
		FStandaloneTutorial T;
		if (!TestTrue(TEXT("A standalone game instance on a first run"), T.IsValid() && T.Onboarding->NeedsFirstRunTutorial()))
		{
			return false;
		}
		// Init read this machine's Settings slot: put the loadout a new player has.
		T.GI->ApplyDefaultLoadout();
		T.Lessons->StartLessonIgnoringPrerequisites(TEXT("B2")); // left pending, as by kitesurf.Lesson
		UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(T.World, UKiteSurfMainMenuWidget::StaticClass());
		if (!TestNotNull(TEXT("Main menu created"), MainMenu))
		{
			return false;
		}
		TestEqual(TEXT("PLAY is the first item"), MainMenu->GetMenuItemNames().IsValidIndex(0) ? MainMenu->GetMenuItemNames()[0] : FString(), FString(TEXT("PLAY")));
		MainMenu->GetNavigator().Select(0);
		MainMenu->GetNavigator().HandleKey(EKeys::Enter);
		TestEqual(TEXT("PLAY on a first run starts the ride on the open ocean"), MainMenu->GetStartedRideMap(), FName(TEXT("L_OpenWater")));
		TestTrue(TEXT("with no lesson pending (the left-over B2 is dropped)"), T.Lessons->GetPendingLessonId().IsNone());
		TestFalse(TEXT("and no tutorial"), T.Onboarding->IsTutorialRunning());
		TestNull(TEXT("and no gear screen"), MainMenu->ActiveGearWidget.Get());
		TestFalse(TEXT("PLAY sets no onboarding flag: the offer stays"), T.GI->bSkipOnboarding || T.GI->bOnboardingCompleted);

		// The ride the map's game mode sets up for the player.
		AKiteSurfHUD* HUD = nullptr;
		AKiteRiderPawn* Rider = T.SpawnRide(HUD);
		if (!TestNotNull(TEXT("Rider spawned"), Rider))
		{
			return false;
		}
		AKiteSurfGameMode::InitializePlayerRide(Rider, KiteUnits::KnotsToCmS(12.0f));
		TestEqual(TEXT("The kite rigged is the 9 m (m2)"), Rider->GetKite()->AreaM2, 9.0f);
		TestEqual(TEXT("the loop kite"), Rider->GetKite()->GetKiteModel(), EKiteModel::Loop);
		TestEqual(TEXT("on the 138"), Rider->GetBoardMovement()->GetBoardSize(), EBoardSize::Medium);
		TestNearlyEqual(TEXT("in 20 kn"), KiteUnits::CmSToKnots(Rider->GetWind()->BaseWind.Size()), 20.0f, 0.01f);
	}
	Settings.Check(*this);
	return true;
}

// The owner's "it defaults back to a bigger kite": with the tutorial neither completed nor skipped
// (leaving it by MAIN MENU or quitting set no flag), every PLAY used to start lesson A1 again, which
// rigs the 17 m recommended for its 12 kn whatever kite was chosen. Now a chosen kite size is what
// every PLAY rides, after coming back to the menu, after a lesson, and at any wind.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfChosenKiteSticksAcrossSessions, "KiteSurf.UI.ChosenKiteSticksAcrossSessions", SchoolOnboardingTest::Flags)

bool FKiteSurfChosenKiteSticksAcrossSessions::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The kite recommended for 20 kn is the 9 m (m2)"), UKiteComponent::RecommendKiteSizeM2(20.0f), 9.0f);
	TestEqual(TEXT("for the 12 kn of A1 it is the 17 m: the bigger kite the owner saw"), UKiteComponent::RecommendKiteSizeM2(12.0f), 17.0f);

	const FTutorialSettingsGuard Settings;
	{
		FStandaloneTutorial T;
		if (!TestTrue(TEXT("A standalone game instance on a first run"), T.IsValid() && T.Onboarding->NeedsFirstRunTutorial()))
		{
			return false;
		}
		T.GI->ApplyDefaultLoadout();

		// The tutorial chosen from the offer and left by MAIN MENU: no flag is set.
		TestTrue(TEXT("The tutorial starts from the offer"), T.Onboarding->StartFirstRunTutorial());
		T.Lessons->ClearPendingLesson();
		TestTrue(TEXT("Left by MAIN MENU: the tutorial is still needed"), T.Onboarding->NeedsFirstRunTutorial());

		AKiteSurfHUD* HUD = nullptr;
		AKiteRiderPawn* Rider = T.SpawnRide(HUD);
		if (!TestNotNull(TEXT("Rider spawned"), Rider))
		{
			return false;
		}
		// What A1 rigs, still on the rider from the lesson.
		Rider->GetKite()->SetKiteSize(UKiteComponent::RecommendKiteSizeM2(12.0f));

		for (const float Knots : { 20.0f, 30.0f, 12.0f })
		{
			// The gear screen: 9 m chosen, the wind moved. The size stays.
			UKiteSurfGearWidget* Gear = CreateWidget<UKiteSurfGearWidget>(T.World, UKiteSurfGearWidget::StaticClass());
			if (!TestNotNull(TEXT("Gear screen created"), Gear))
			{
				return false;
			}
			// Every wind open (UNLOCK EVERYTHING), whatever career the machine's save holds: 30 kn is past a new save's 25 (CR6).
			UCareerSubsystem* Career = NewObject<UCareerSubsystem>(T.GI);
			Career->SetWriteToDisk(false);
			Career->SetUnlockAll(true);
			Gear->SetCareerSubsystem(Career);
			Gear->SetKiteSizeM2(9.0f);
			Gear->SetWindKnots(Knots);
			TestEqual(FString::Printf(TEXT("%.0f kn: the gear screen keeps the chosen 9 m (m2)"), Knots), Gear->GetEffectiveKiteSizeM2(), 9.0f);
			// What RIDE stores (Confirm also writes the slot, which a test must not).
			T.GI->SetPendingWindKnots(Gear->CurrentWindKnots);
			T.GI->SetKiteSizeM2(Gear->CurrentKiteSizeM2);
			// Through a save and back, as the next session loads it.
			UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
			T.GI->WriteToSaveGame(*Save);
			TestFalse(TEXT("A save written now migrates nothing on load"), Save->MigrateToCurrentVersion());
			T.GI->ApplySaveGame(*Save);

			// Back on the menu, PLAY: a free ride, not A1.
			UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(T.World, UKiteSurfMainMenuWidget::StaticClass());
			MainMenu->OnPlayClicked();
			TestTrue(FString::Printf(TEXT("%.0f kn: PLAY starts no lesson"), Knots), T.Lessons->GetPendingLessonId().IsNone());
			AKiteSurfGameMode::InitializePlayerRide(Rider, KiteUnits::KnotsToCmS(12.0f));
			TestEqual(FString::Printf(TEXT("%.0f kn: the ride rigs the chosen 9 m (m2)"), Knots), Rider->GetKite()->AreaM2, 9.0f);
			TestNearlyEqual(FString::Printf(TEXT("%.0f kn: in the chosen wind (kn)"), Knots), KiteUnits::CmSToKnots(Rider->GetWind()->BaseWind.Size()), Knots, 0.01f);
		}

		// AUTO (0) is the only mode that follows the wind; at the default 20 kn it is the 9 m too.
		T.GI->SetKiteSizeM2(0.0f);
		T.GI->SetPendingWindKnots(20.0f);
		TestEqual(TEXT("AUTO in 20 kn rigs the 9 m (m2)"), T.GI->GetEffectiveKiteSizeM2(), 9.0f);
	}
	Settings.Check(*this);
	return true;
}

// SKIP TUTORIAL: during A1 the HUD shows the welcome and how to skip, the pause menu's FREE RIDE reads
// SKIP TUTORIAL, and choosing it ends the lesson in free ride, sets bSkipOnboarding and leaves nothing
// to start on the next PLAY.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolOnboardingSkipGoesToFreeRide, "KiteSurf.School.OnboardingSkipGoesToFreeRide", SchoolOnboardingTest::Flags)

bool FKiteSurfSchoolOnboardingSkipGoesToFreeRide::RunTest(const FString& Parameters)
{
	{
		// The subsystem alone, with no lesson running.
		FBareTutorial T;
		T.Onboarding->StartFirstRunTutorial();
		T.Lessons->ClearPendingLesson();
		T.Onboarding->SkipTutorial(nullptr);
		TestTrue(TEXT("Skip sets bSkipOnboarding"), T.GI->bSkipOnboarding);
		TestFalse(TEXT("and not bOnboardingCompleted"), T.GI->bOnboardingCompleted);
		TestFalse(TEXT("The tutorial no longer runs"), T.Onboarding->IsTutorialRunning());
		TestFalse(TEXT("Nothing to start on the next PLAY"), T.Onboarding->StartFirstRunTutorial());
		TestTrue(TEXT("and nothing pending"), T.Lessons->GetPendingLessonId().IsNone());
	}

	const FTutorialSettingsGuard Settings;
	{
		FStandaloneTutorial T;
		if (!TestTrue(TEXT("A standalone game instance with the lesson subsystem and the tutorial"), T.IsValid()))
		{
			return false;
		}
		AKiteSurfHUD* HUD = nullptr;
		AKiteRiderPawn* Rider = T.SpawnRide(HUD);
		if (!TestTrue(TEXT("Controller, HUD and rider spawned"), Rider && HUD))
		{
			return false;
		}
		TestTrue(TEXT("The first-run tutorial starts"), T.Onboarding->StartFirstRunTutorial());
		// In the game L_FlatWater opens and AKiteSurfGameMode::HandleStartingNewPlayer starts the pending
		// lesson once the rider is set up; here (travel off) the test does what the game mode does.
		if (T.Lessons->GetPendingLessonId() == FName(TEXT("A1")))
		{
			T.Lessons->StartPendingLesson(Rider);
		}
		ALessonDirector* Director = HUD->FindLessonDirector();
		if (!TestNotNull(TEXT("A1 runs in the ride"), Director))
		{
			return false;
		}
		TestEqual(TEXT("The lesson is A1"), Director->GetLessonId(), FName(TEXT("A1")));

		HUD->UpdateTutorialHint();
		const TArray<FString>& Hint = HUD->GetTutorialHintLines();
		TestTrue(TEXT("The HUD welcomes the player"), Hint.Num() == 2 && Hint[0] == TEXT("Welcome to kite school: lesson 1 of the basics."));
		TestTrue(TEXT("and says how to skip"), TutorialLineContains(Hint, TEXT("Skip tutorial: [Esc | Start], then SKIP TUTORIAL")));
		// The same lines for the device in use: the touch controls' pause button, or the pad's or the keyboard's only.
		TestTrue(TEXT("On touch: tap II"), TutorialLineContains(T.Onboarding->GetHintLines(Director, FKiteInputHintContext(EKiteInputDevice::Touch)), TEXT("Skip tutorial: tap II, then SKIP TUTORIAL")));
		TestTrue(TEXT("On a pad: Start"), TutorialLineContains(T.Onboarding->GetHintLines(Director, FKiteInputHintContext(EKiteInputDevice::Gamepad)), TEXT("Skip tutorial: [Start], then SKIP TUTORIAL")));
		TestTrue(TEXT("On a keyboard: Esc"), TutorialLineContains(T.Onboarding->GetHintLines(Director, FKiteInputHintContext(EKiteInputDevice::KeyboardMouse)), TEXT("Skip tutorial: [Esc], then SKIP TUTORIAL")));

		HUD->ShowPauseMenu();
		UKiteSurfPauseMenuWidget* Pause = HUD->GetActivePauseMenuWidget();
		if (!TestNotNull(TEXT("The pause menu opens"), Pause))
		{
			return false;
		}
		TestTrue(TEXT("It shows the lesson items"), Pause->ShowsLessonItems());
		TestEqual(TEXT("The same ten items as in any lesson"), Pause->GetNavigator().Num(), 10);
		TestTrue(TEXT("FREE RIDE reads SKIP TUTORIAL"), Pause->ShowsSkipTutorial());
		TestEqual(TEXT("Its label"), Pause->GetFreeRideLabel().ToString(), FString(TEXT("SKIP TUTORIAL")));
		Pause->GetNavigator().Select(6);
		Pause->GetNavigator().HandleKey(EKeys::Enter);

		TestTrue(TEXT("SKIP TUTORIAL ends the lesson: free ride"), !IsValid(Director) || !Director->IsRunning());
		TestNull(TEXT("No lesson runs"), HUD->FindLessonDirector());
		TestFalse(TEXT("The ride resumes"), UGameplayStatics::IsGamePaused(T.World));
		TestTrue(TEXT("bSkipOnboarding is set"), T.GI->bSkipOnboarding);
		TestFalse(TEXT("The tutorial no longer runs"), T.Onboarding->IsTutorialRunning());
		HUD->UpdateTutorialHint();
		TestEqual(TEXT("The tutorial line is gone"), HUD->GetTutorialHintLines().Num(), 0);
		TestFalse(TEXT("PLAY starts no lesson now"), T.Onboarding->StartFirstRunTutorial());

		// A lesson started later from the School menu has a plain FREE RIDE.
		Director = ALessonDirector::StartInWorld(T.World, *LessonCatalog::Find(TEXT("A1")), Rider);
		HUD->ShowPauseMenu();
		Pause = HUD->GetActivePauseMenuWidget();
		if (TestNotNull(TEXT("A School menu lesson runs and the pause menu opens"), Director ? Pause : nullptr))
		{
			TestEqual(TEXT("Outside the tutorial it is FREE RIDE"), Pause->GetFreeRideLabel().ToString(), FString(TEXT("FREE RIDE")));
		}
		HUD->UpdateTutorialHint();
		TestEqual(TEXT("and there is no tutorial line"), HUD->GetTutorialHintLines().Num(), 0);
		HUD->HidePauseMenu();
		if (Director)
		{
			Director->ExitToFreeRide();
		}
	}
	Settings.Check(*this);
	return true;
}

// Completed or skipped onboarding starts nothing, and a save whose player already passed A1 to A3 (from
// the School menu) is marked completed rather than sent back to A1.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolOnboardingCompletedDoesNotStartA1, "KiteSurf.School.OnboardingCompletedDoesNotStartA1", SchoolOnboardingTest::Flags)

bool FKiteSurfSchoolOnboardingCompletedDoesNotStartA1::RunTest(const FString& Parameters)
{
	{
		FBareTutorial T;
		T.GI->SetOnboardingCompleted(true);
		TestFalse(TEXT("Completed: no tutorial needed"), T.Onboarding->NeedsFirstRunTutorial());
		TestFalse(TEXT("Completed: StartFirstRunTutorial starts nothing"), T.Onboarding->StartFirstRunTutorial());
		TestTrue(TEXT("Completed: nothing pending"), T.Lessons->GetPendingLessonId().IsNone());
		TestFalse(TEXT("Completed: not running"), T.Onboarding->IsTutorialRunning());
	}
	{
		FBareTutorial T;
		T.GI->SetSkipOnboarding(true);
		TestFalse(TEXT("Skipped: no tutorial needed"), T.Onboarding->NeedsFirstRunTutorial());
		TestFalse(TEXT("Skipped: StartFirstRunTutorial starts nothing"), T.Onboarding->StartFirstRunTutorial());
		TestTrue(TEXT("Skipped: nothing pending"), T.Lessons->GetPendingLessonId().IsNone());
	}
	{
		FBareTutorial T;
		// Without the tutorial listening, so the flag stays off as in an old save.
		T.Onboarding->SetLessonSubsystem(nullptr);
		for (const TCHAR* Id : { TEXT("A1"), TEXT("A2"), TEXT("A3") })
		{
			T.Lessons->RecordLessonResult(Id, true, 1, NAN, false);
		}
		T.Onboarding->SetLessonSubsystem(T.Lessons);
		TestFalse(TEXT("The flag is still off"), T.GI->bOnboardingCompleted);
		TestTrue(TEXT("A1 to A3 passed: nothing left to start"), T.Onboarding->GetTutorialStartLessonId().IsNone());
		TestFalse(TEXT("StartFirstRunTutorial starts nothing"), T.Onboarding->StartFirstRunTutorial());
		TestTrue(TEXT("and nothing is pending"), T.Lessons->GetPendingLessonId().IsNone());
		TestTrue(TEXT("but marks the tutorial completed"), T.GI->bOnboardingCompleted);
	}
	return true;
}

// The tutorial runs A1, A2 and A3 with the result card's Next; passing A3 sets bOnboardingCompleted (and
// the save gets it), and A3's card offers to continue the school, the first jump and free ride. With B2
// unlocked the first jump points to it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolOnboardingPassingA3Completes, "KiteSurf.School.OnboardingPassingA3Completes", SchoolOnboardingTest::Flags)

bool FKiteSurfSchoolOnboardingPassingA3Completes::RunTest(const FString& Parameters)
{
	{
		// The result hook alone.
		FBareTutorial T;
		T.Lessons->RecordLessonResult(TEXT("A1"), true, 1, NAN, false);
		T.Lessons->RecordLessonResult(TEXT("A2"), true, 1, NAN, false);
		TestFalse(TEXT("A1 and A2 do not complete it"), T.GI->bOnboardingCompleted);
		T.Lessons->RecordLessonResult(TEXT("A3"), false, 0, NAN, false);
		TestFalse(TEXT("A failed A3 does not complete it"), T.GI->bOnboardingCompleted);
		T.Lessons->RecordLessonResult(TEXT("A3"), true, 1, NAN, false);
		TestTrue(TEXT("Passing A3 sets bOnboardingCompleted"), T.GI->bOnboardingCompleted);
		TestTrue(TEXT("this session"), T.Onboarding->WasCompletedThisSession());
		UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
		T.GI->WriteToSaveGame(*Save);
		TestTrue(TEXT("The save carries it"), Save->bOnboardingCompleted);
		TestFalse(TEXT("PLAY starts no lesson now"), T.Onboarding->StartFirstRunTutorial());
	}

	// The whole chain on a rider: each lesson cut to a quick pass, Next between them as on the card.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (World && GEngine)
	{
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	}
	ON_SCOPE_EXIT
	{
		if (World)
		{
			if (GEngine)
			{
				GEngine->DestroyWorldContext(World);
			}
			World->DestroyWorld(false);
		}
	};
	AKiteRiderPawn* Rider = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	ALessonDirector* Director = World ? World->SpawnActor<ALessonDirector>() : nullptr;
	if (!TestTrue(TEXT("Rider and director spawned"), Rider && Director))
	{
		return false;
	}
	Rider->bInterpolateRendering = false;
	if (UWindComponent* Wind = Rider->GetWind())
	{
		Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(20.0f), 0.0f, 0.0f);
		Wind->GustStrength = 0.0f;
		Wind->DirectionDriftDeg = 0.0f;
	}
	FBareTutorial T;
	Director->SetLessonSubsystem(T.Lessons);
	Director->IntroSeconds = 0.0f;
	TestTrue(TEXT("The tutorial starts (A1 pending: no ride in the game instance's world)"), T.Onboarding->StartFirstRunTutorial());
	T.Lessons->ClearPendingLesson();

	const TCHAR* Chain[] = { TEXT("A1"), TEXT("A2"), TEXT("A3") };
	for (int32 I = 0; I < UE_ARRAY_COUNT(Chain); ++I)
	{
		const FName Id(Chain[I]);
		if (I > 0)
		{
			TestEqual(FString::Printf(TEXT("Next went on to %s"), Chain[I]), Director->GetLessonId(), Id);
		}
		TestTrue(FString::Printf(TEXT("%s begins (cut to a quick pass)"), Chain[I]), Director->BeginLesson(TutorialQuickPass(Chain[I]), Rider));
		// In its intro: the quick pass comes on the first judged sample.
		const TArray<FString> During = T.Onboarding->GetHintLines(Director);
		const FString Welcome = I == 0 ? FString(TEXT("Welcome to kite school: lesson 1 of the basics."))
			: FString::Printf(TEXT("Kite school: lesson %d of the basics."), I + 1);
		TestTrue(FString::Printf(TEXT("%s: the tutorial line names the lesson"), Chain[I]), During.Num() == 2 && During[0] == Welcome);
		TestTrue(FString::Printf(TEXT("%s: and how to skip"), Chain[I]), TutorialLineContains(During, TEXT("SKIP TUTORIAL")));
		if (!TestTrue(FString::Printf(TEXT("%s passes"), Chain[I]), TutorialRideToCard(Rider, Director, 3.0f) && Director->GetOutcome() == ELessonOutcome::Passed))
		{
			return false;
		}
		if (I < 2)
		{
			TestFalse(FString::Printf(TEXT("%s: not completed yet"), Chain[I]), T.GI->bOnboardingCompleted);
			TestEqual(FString::Printf(TEXT("%s: no tutorial line over its result card"), Chain[I]), T.Onboarding->GetHintLines(Director).Num(), 0);
			TestTrue(FString::Printf(TEXT("%s: the card's Next"), Chain[I]), Director->Next());
		}
	}
	TestTrue(TEXT("Passing A3 sets bOnboardingCompleted"), T.GI->bOnboardingCompleted);
	TestFalse(TEXT("The tutorial has finished"), T.Onboarding->IsTutorialRunning());

	TArray<FString> Done = T.Onboarding->GetHintLines(Director);
	TestTrue(TEXT("A3's card: tutorial complete"), Done.Num() == 4 && Done[0] == TEXT("Tutorial complete: you have the basics."));
	TestTrue(TEXT("Continue the school with the card's Next (A4)"), TutorialLineContains(Done, TEXT("Continue the school: [Space | A] next lesson, A4 Upwind")));
	TestTrue(TEXT("B2 locked: where jumps start, and the lesson menu"), TutorialLineContains(Done, TEXT("Jumps start at B1 Pop. Every lesson is in the lesson menu [Esc | Start]")));
	TestTrue(TEXT("Or free ride"), TutorialLineContains(Done, TEXT("FREE RIDE")));

	// A player with B1 already passed: the first jump is B2.
	T.Lessons->RecordLessonResult(TEXT("B1"), true, 1, NAN, false);
	Done = T.Onboarding->GetHintLines(Director);
	TestTrue(TEXT("B2 unlocked: the first jump points to it"), TutorialLineContains(Done, TEXT("Your first jump: B2 Small jump is open in the lesson menu [Esc | Start]")));
	TestTrue(TEXT("On touch: the card's LESSON MENU button, not II (which pauses)"), TutorialLineContains(T.Onboarding->GetHintLines(Director, FKiteInputHintContext(EKiteInputDevice::Touch)), TEXT("Your first jump: B2 Small jump is open in the LESSON MENU")));

	TestTrue(TEXT("Next goes on to the school"), Director->Next());
	TestEqual(TEXT("A4 runs"), Director->GetLessonId(), FName(TEXT("A4")));
	TestEqual(TEXT("and the tutorial line is gone"), T.Onboarding->GetHintLines(Director).Num(), 0);
	Director->ExitToFreeRide();
	return true;
}

// The old four-step onboarding (steer, sheet, edge, jump) is gone from the HUD: none of its functions or
// properties exist, and a ride with no lesson on a first run shows no tutorial line.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSchoolOnboardingOldPromptGone, "KiteSurf.School.OnboardingOldPromptGone", SchoolOnboardingTest::Flags)

bool FKiteSurfSchoolOnboardingOldPromptGone::RunTest(const FString& Parameters)
{
	const UClass* HUDClass = AKiteSurfHUD::StaticClass();
	for (const TCHAR* Name : { TEXT("StartOnboarding"), TEXT("SkipOnboarding"), TEXT("AdvanceOnboardingStep"), TEXT("GetCurrentPromptText"),
		TEXT("IsOnboardingActive"), TEXT("GetCurrentOnboardingStep"), TEXT("GetCurrentStepProgress") })
	{
		TestNull(FString::Printf(TEXT("No HUD function %s"), Name), HUDClass->FindFunctionByName(Name));
	}
	for (const TCHAR* Name : { TEXT("CurrentOnboardingStep"), TEXT("bOnboardingActive"), TEXT("CurrentStepProgress") })
	{
		TestNull(FString::Printf(TEXT("No HUD property %s"), Name), HUDClass->FindPropertyByName(Name));
	}

	const FTutorialSettingsGuard Settings;
	{
		FStandaloneTutorial T;
		if (!TestTrue(TEXT("A standalone game instance on a first run"), T.IsValid() && T.Onboarding->NeedsFirstRunTutorial()))
		{
			return false;
		}
		AKiteSurfHUD* HUD = nullptr;
		AKiteRiderPawn* Rider = T.SpawnRide(HUD);
		if (!TestTrue(TEXT("Controller, HUD and rider spawned"), Rider && HUD))
		{
			return false;
		}
		HUD->UpdateLessonLayer(TutorialFrameSeconds);
		HUD->UpdateTutorialHint();
		TestFalse(TEXT("Free ride: no lesson layer"), HUD->IsLessonLayerVisible());
		TestEqual(TEXT("Free ride on a first run: no tutorial line (the tutorial is the lessons)"), HUD->GetTutorialHintLines().Num(), 0);
		TestTrue(TEXT("and no lesson was started from the HUD"), T.Lessons->GetPendingLessonId().IsNone() && !HUD->FindLessonDirector());
	}
	Settings.Check(*this);
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
