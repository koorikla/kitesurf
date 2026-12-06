#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerGear.h"
#include "Career/CareerRules.h"
#include "Career/CareerSubsystem.h"
#include "KiteComponent.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfGearWidget.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "UI/KiteSurfSaveGame.h"
#include "UI/KiteSurfSettingsWidget.h"

// Gear locks and sponsor tiers (docs/story.md section 5, CR6): the starter set, the grandfathered
// save, Mags's loaner, UNLOCK EVERYTHING, the gear screen's LOCKED lines and the tier cards. No test
// writes the player's save: every career has disk writes and travel off.

// Named, not anonymous, so a unity build cannot merge these with another file's helpers.
namespace CareerGearTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A game world with an engine context and no game instance. */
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

	UKiteSurfGearWidget* MakeGear(UWorld* World, UCareerSubsystem* Career)
	{
		UKiteSurfGearWidget* Gear = World ? CreateWidget<UKiteSurfGearWidget>(World, UKiteSurfGearWidget::StaticClass()) : nullptr;
		if (Gear)
		{
			Gear->SetCareerSubsystem(Career);
		}
		return Gear;
	}

	/** Every size the AUTO-then-sizes cycle visits from AUTO back to AUTO. */
	TArray<float> SizesVisited(UKiteSurfGearWidget& Gear)
	{
		TArray<float> Seen;
		Gear.SetKiteSizeM2(0.0f);
		for (int32 Step = 0; Step < 20; ++Step)
		{
			Gear.CycleKiteSize();
			if (Gear.CurrentKiteSizeM2 <= 0.0f)
			{
				break;
			}
			Seen.Add(Gear.CurrentKiteSizeM2);
		}
		return Seen;
	}

	FCareerSave WithStamp(FName StopId)
	{
		FCareerSave Save;
		Save.FindOrAddStop(StopId).bStamp = true;
		return Save;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerGearNewSaveHasStarterSet, "KiteSurf.Career.GearNewSaveHasStarterSet", CareerGearTest::Flags)

bool FKiteSurfCareerGearNewSaveHasStarterSet::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	const FCareerSave Save;
	TestTrue(TEXT("Loop kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Loop, Data));
	TestTrue(TEXT("Boost kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Boost, Data));
	TestFalse(TEXT("no Wave kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Wave, Data));
	TestFalse(TEXT("no Freestyle kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Freestyle, Data));
	for (const float Size : UKiteComponent::GetKiteSizesM2())
	{
		TestEqual(FString::Printf(TEXT("%.0f m kite is in the starter set only from 7 to 12 m"), Size), CareerRules::IsKiteSizeUnlocked(Save, Size, Data), Size >= 7.0f && Size <= 12.0f);
	}
	TestTrue(TEXT("138 board"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Medium, Data));
	TestFalse(TEXT("no 132 board"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Small, Data));
	TestFalse(TEXT("no 145 board"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Large, Data));
	TestTrue(TEXT("Santa"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Santa, Data));
	TestTrue(TEXT("Wetsuit rider"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Wetsuit, Data));
	TestFalse(TEXT("no GL-9"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Robot, Data));
	TestTrue(TEXT("open water"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_OpenWater"), Data));
	TestTrue(TEXT("the lagoon"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_FlatWater"), Data));
	TestFalse(TEXT("no storm"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_StormWater"), Data));
	const FCareerWindRange Wind = CareerRules::WindRange(Save, Data);
	TestEqual(TEXT("wind from (kn)"), Wind.MinKnots, 12.0f);
	TestEqual(TEXT("wind to (kn)"), Wind.MaxKnots, 25.0f);

	// The default loadout is all starter gear.
	TestTrue(TEXT("The default kite model is owned"), CareerRules::IsKiteModelUnlocked(Save, UKiteSurfGameInstance::DefaultKiteModel, Data));
	TestTrue(TEXT("the default size"), CareerRules::IsKiteSizeUnlocked(Save, UKiteSurfGameInstance::DefaultKiteSizeM2, Data));
	TestTrue(TEXT("the default board"), CareerRules::IsBoardUnlocked(Save, UKiteSurfGameInstance::DefaultBoardSize, Data));
	TestTrue(TEXT("the default map"), CareerRules::IsFreeRideMapUnlocked(Save, FName(UKiteSurfGameInstance::DefaultMapName), Data));
	TestTrue(TEXT("the default wind"), UKiteSurfGameInstance::DefaultWindKnots >= Wind.MinKnots && UKiteSurfGameInstance::DefaultWindKnots <= Wind.MaxKnots);

	// The LOCKED lines say where things come from.
	const FString Boards = CareerGear::LockedLine(Save, Data, ECareerUnlockKind::Board);
	TestTrue(FString::Printf(TEXT("The board line names the 145 and its stamp: %s"), *Boards), Boards.Contains(TEXT("145 board: Shack Bay stamp")));
	TestTrue(TEXT("and the 132's"), Boards.Contains(TEXT("132 board: Mirror Lagoon stamp")));
	TestTrue(TEXT("The map line names the storm and the crown"), CareerGear::LockedLine(Save, Data, ECareerUnlockKind::FreeRideMap, TArray<FName>{ FName(TEXT("L_StormWater")) }).Contains(TEXT("King of the Storm")));
	TestTrue(TEXT("The kite line groups by source"), CareerGear::LockedLine(Save, Data, ECareerUnlockKind::KiteSize).Contains(TEXT("14 m kite, 17 m kite: Shack Bay stamp")));
	const FCareerSave Stamped = CareerGearTest::WithStamp(CareerCatalog::ShackBay);
	TestFalse(TEXT("A stamp takes its gear off the line"), CareerGear::LockedLine(Stamped, Data, ECareerUnlockKind::Board).Contains(TEXT("145")));
	TestTrue(TEXT("and unlocks it"), CareerRules::IsBoardUnlocked(Stamped, EBoardSize::Large, Data));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerGearGrandfatheredSaveHasEverything, "KiteSurf.Career.GearGrandfatheredSaveHasEverything", CareerGearTest::Flags)

bool FKiteSurfCareerGearGrandfatheredSaveHasEverything::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	UKiteSurfSaveGame* Old = NewObject<UKiteSurfSaveGame>();
	Old->SaveVersion = UKiteSurfSaveGame::CareerVersion - 1;
	Old->MigrateToCurrentVersion();
	TestTrue(TEXT("A save from before the career is grandfathered"), Old->Career.bGrandfathered);
	const FCareerSave& Save = Old->Career;
	for (int32 Model = 0; Model < static_cast<int32>(EKiteModel::Count); ++Model)
	{
		TestTrue(TEXT("every kite model"), CareerRules::IsKiteModelUnlocked(Save, static_cast<EKiteModel>(Model), Data));
	}
	for (const float Size : UKiteComponent::GetKiteSizesM2())
	{
		TestTrue(TEXT("every kite size"), CareerRules::IsKiteSizeUnlocked(Save, Size, Data));
	}
	for (int32 Board = 0; Board < static_cast<int32>(EBoardSize::Count); ++Board)
	{
		TestTrue(TEXT("every board"), CareerRules::IsBoardUnlocked(Save, static_cast<EBoardSize>(Board), Data));
	}
	TestTrue(TEXT("GL-9"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Robot, Data));
	TestTrue(TEXT("storm free ride"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_StormWater"), Data));
	TestEqual(TEXT("the whole wind range (kn)"), CareerRules::WindRange(Save, Data).MaxKnots, KiteGear::MaxWindKnots);
	for (const ECareerUnlockKind Kind : { ECareerUnlockKind::KiteModel, ECareerUnlockKind::KiteSize, ECareerUnlockKind::Board, ECareerUnlockKind::Rider, ECareerUnlockKind::FreeRideMap, ECareerUnlockKind::WindRange })
	{
		TestTrue(TEXT("and no LOCKED line"), CareerGear::LockedLine(Save, Data, Kind).IsEmpty());
	}

	// The gear screen on it steps through everything.
	CareerGearTest::FMenuWorld MenuWorld;
	UKiteSurfGearWidget* Gear = CareerGearTest::MakeGear(MenuWorld.World, CareerGearTest::MakeCareer(Save));
	if (TestNotNull(TEXT("Gear screen"), Gear))
	{
		TestEqual(TEXT("every kite size is offered"), CareerGearTest::SizesVisited(*Gear).Num(), UKiteComponent::GetKiteSizesM2().Num());
		Gear->SetWindKnots(90.0f);
		TestEqual(TEXT("and every wind (kn)"), Gear->CurrentWindKnots, FMath::Min(90.0f, KiteGear::MaxWindKnots));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerGearLoanerUsableUnowned, "KiteSurf.Career.GearLoanerUsableUnowned", CareerGearTest::Flags)

bool FKiteSurfCareerGearLoanerUsableUnowned::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	const FCareerSave Save;
	const FCareerStopDef* Pier = Data.FindStop(CareerCatalog::PierPoint);
	if (!TestNotNull(TEXT("Pier Point is in the catalogue"), Pier))
	{
		return false;
	}
	const FCareerLoadout& Loadout = Pier->Loadout;
	TestFalse(TEXT("A new save does not own Pier Point's kite size"), CareerRules::IsKiteSizeUnlocked(Save, Loadout.KiteSizeM2, Data));
	TestTrue(TEXT("but its loadout is usable at Pier Point (Mags's loaner)"), CareerRules::IsLoadoutUsableAtStop(Save, Loadout, CareerCatalog::PierPoint, Data));
	TestFalse(TEXT("and not at Mirror Lagoon"), CareerRules::IsLoadoutUsableAtStop(Save, Loadout, CareerCatalog::MirrorLagoon, Data));
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		TestTrue(FString::Printf(TEXT("%s's own loadout is usable there"), *Stop.Id.ToString()), CareerRules::IsLoadoutUsableAtStop(Save, Stop.Loadout, Stop.Id, Data));
	}

	CareerGearTest::FMenuWorld MenuWorld;
	UCareerSubsystem* Career = CareerGearTest::MakeCareer(Save);
	UKiteSurfGearWidget* Gear = CareerGearTest::MakeGear(MenuWorld.World, Career);
	if (!TestNotNull(TEXT("Gear screen"), Gear))
	{
		return false;
	}
	TestFalse(TEXT("In free ride the loaner size is locked"), CareerGearTest::SizesVisited(*Gear).Contains(Loadout.KiteSizeM2));
	Gear->SetWindKnots(Loadout.WindKnots);
	TestEqual(TEXT("and its wind is out of reach (kn)"), Gear->CurrentWindKnots, 25.0f);

	Gear->LoanerStopId = CareerCatalog::PierPoint;
	const TArray<float> Sizes = CareerGearTest::SizesVisited(*Gear);
	TestTrue(TEXT("At Pier Point its size is offered"), Sizes.Contains(Loadout.KiteSizeM2));
	TestFalse(TEXT("but not other locked sizes"), Sizes.Contains(5.0f));
	Gear->SetKiteSizeM2(Loadout.KiteSizeM2);
	TestTrue(TEXT("and it shows as on loan"), Gear->IsOnLoan());
	Gear->SetWindKnots(Loadout.WindKnots);
	TestEqual(TEXT("its wind can be chosen (kn)"), Gear->CurrentWindKnots, Loadout.WindKnots);
	Gear->SetKiteSizeM2(9.0f);
	TestFalse(TEXT("Owned gear is not on loan"), Gear->IsOnLoan());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUIGearScreenSkipsLockedGear, "KiteSurf.UI.GearScreenSkipsLockedGear", CareerGearTest::Flags)

bool FKiteSurfUIGearScreenSkipsLockedGear::RunTest(const FString& Parameters)
{
	CareerGearTest::FMenuWorld MenuWorld;
	UCareerSubsystem* Career = CareerGearTest::MakeCareer();
	UKiteSurfGearWidget* Gear = CareerGearTest::MakeGear(MenuWorld.World, Career);
	if (!TestNotNull(TEXT("Gear screen"), Gear))
	{
		return false;
	}
	const TArray<float> Sizes = CareerGearTest::SizesVisited(*Gear);
	const FString SizesText = FString::JoinBy(Sizes, TEXT(" "), [](float Size) { return FString::Printf(TEXT("%.0f"), Size); });
	TestEqual(TEXT("Kite sizes offered on a new save: 7 to 12 m"), SizesText, FString(TEXT("7 8 9 10 12")));
	Gear->CurrentKiteModel = EKiteModel::Loop;
	Gear->CycleKiteModel();
	TestEqual(TEXT("Loop steps to Boost"), Gear->CurrentKiteModel, EKiteModel::Boost);
	Gear->CycleKiteModel();
	TestEqual(TEXT("and back to Loop, over the locked Wave and Freestyle"), Gear->CurrentKiteModel, EKiteModel::Loop);
	Gear->CycleBoardSize();
	TestEqual(TEXT("The 138 is the only board"), Gear->CurrentBoardSize, EBoardSize::Medium);
	Gear->CurrentRider = ERiderCharacter::Wetsuit;
	Gear->CycleRider();
	TestEqual(TEXT("The rider steps over GL-9"), Gear->CurrentRider, ERiderCharacter::Santa);
	Gear->CycleRiderBack();
	TestEqual(TEXT("both ways"), Gear->CurrentRider, ERiderCharacter::Wetsuit);
	Gear->CurrentMapName = TEXT("L_FlatWater");
	Gear->CycleMap();
	TestEqual(TEXT("The map steps over the storm"), Gear->CurrentMapName, FString(TEXT("L_OpenWater")));
	Gear->SetWindKnots(40.0f);
	TestEqual(TEXT("The wind stops at 25 kn"), Gear->CurrentWindKnots, 25.0f);
	Gear->SetWindKnots(5.0f);
	TestEqual(TEXT("and at 12 kn"), Gear->CurrentWindKnots, 12.0f);
	TestFalse(TEXT("Each row says what is locked"), Gear->GetLockedText(ECareerUnlockKind::Board).IsEmpty());
	TestTrue(TEXT("The wind line names the Tradewind stamp"), Gear->GetLockedText(ECareerUnlockKind::WindRange).Contains(TEXT("Tradewind Channel stamp")));

	// AUTO at 12 kn would rig the 14: it rigs the usable size nearest to it.
	Gear->SetKiteSizeM2(0.0f);
	TestEqual(TEXT("AUTO at 12 kn rigs an owned size (m2)"), Gear->GetEffectiveKiteSizeM2(), 12.0f);

	// UNLOCK EVERYTHING opens it all.
	Career->SetUnlockAll(true);
	Gear->CycleBoardSize();
	TestNotEqual(TEXT("With UNLOCK EVERYTHING the board steps on"), Gear->CurrentBoardSize, EBoardSize::Medium);
	TestTrue(TEXT("and nothing is locked"), Gear->GetLockedText(ECareerUnlockKind::Board).IsEmpty());
	Gear->SetWindKnots(40.0f);
	TestEqual(TEXT("the wind goes past 25 kn"), Gear->CurrentWindKnots, 40.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfUIGearDefaultGearWorksOnNewSave, "KiteSurf.UI.GearDefaultGearWorksOnNewSave", CareerGearTest::Flags)

bool FKiteSurfUIGearDefaultGearWorksOnNewSave::RunTest(const FString& Parameters)
{
	CareerGearTest::FMenuWorld MenuWorld;
	UKiteSurfGearWidget* Gear = CareerGearTest::MakeGear(MenuWorld.World, CareerGearTest::MakeCareer());
	if (!TestNotNull(TEXT("Gear screen"), Gear))
	{
		return false;
	}
	Gear->SetWindKnots(14.0f);
	Gear->SetKiteSizeM2(12.0f);
	Gear->CurrentKiteModel = EKiteModel::Boost;
	Gear->CurrentMapName = TEXT("L_FlatWater");
	Gear->ResetToDefaultGear();
	TestTrue(TEXT("DEFAULT GEAR on a new save is the default loadout"), Gear->IsDefaultGear());
	TestEqual(TEXT("the 9 m (m2)"), Gear->GetEffectiveKiteSizeM2(), 9.0f);
	TestEqual(TEXT("in 20 kn"), Gear->CurrentWindKnots, 20.0f);
	TestTrue(TEXT("all of it usable"), Gear->IsKiteModelUsable(Gear->CurrentKiteModel) && Gear->IsKiteSizeUsable(Gear->CurrentKiteSizeM2)
		&& Gear->IsBoardUsable(Gear->CurrentBoardSize) && Gear->IsMapUsable(Gear->CurrentMapName));
	TestFalse(TEXT("none of it on loan"), Gear->IsOnLoan());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerGearUnlocksSaveRoundTrip, "KiteSurf.Career.GearUnlocksSaveRoundTrip", CareerGearTest::Flags)

bool FKiteSurfCareerGearUnlocksSaveRoundTrip::RunTest(const FString& Parameters)
{
	UCareerSubsystem* Career = CareerGearTest::MakeCareer(CareerGearTest::WithStamp(CareerCatalog::ShackBay));
	TestTrue(TEXT("The Shack Bay stamp gives the 145"), Career->IsBoardUnlocked(EBoardSize::Large));
	TestFalse(TEXT("not the Wave kite"), Career->IsKiteModelUnlocked(EKiteModel::Wave));
	Career->SetUnlockAll(true);
	TestTrue(TEXT("UNLOCK EVERYTHING gives the Wave kite"), Career->IsKiteModelUnlocked(EKiteModel::Wave));

	UKiteSurfSaveGame* Written = NewObject<UKiteSurfSaveGame>();
	Career->WriteToSaveGame(*Written);
	UCareerSubsystem* Loaded = CareerGearTest::MakeCareer();
	Loaded->LoadFromSaveGame(*Written);
	TestTrue(TEXT("UNLOCK EVERYTHING survives the save"), Loaded->GetSave().bUnlockAll);
	TestTrue(TEXT("so does what it opens"), Loaded->IsKiteModelUnlocked(EKiteModel::Wave) && Loaded->IsFreeRideMapUnlocked(TEXT("L_StormWater")));
	TestFalse(TEXT("a new save is not grandfathered by it"), Loaded->GetSave().bGrandfathered);

	Loaded->SetUnlockAll(false);
	TestFalse(TEXT("Switched off, the Wave kite is locked again"), Loaded->IsKiteModelUnlocked(EKiteModel::Wave));
	TestTrue(TEXT("and the stamp's 145 is still there: no progress taken"), Loaded->IsBoardUnlocked(EBoardSize::Large));

	// The Settings row drives it.
	CareerGearTest::FMenuWorld MenuWorld;
	UKiteSurfSettingsWidget* Settings = MenuWorld.World ? CreateWidget<UKiteSurfSettingsWidget>(MenuWorld.World, UKiteSurfSettingsWidget::StaticClass()) : nullptr;
	if (TestNotNull(TEXT("Settings"), Settings))
	{
		Settings->SetCareerSubsystem(Loaded);
		TestFalse(TEXT("UNLOCK EVERYTHING is off"), Settings->bUnlockAll);
		FKiteMenuNavigator& Navigator = Settings->GetNavigator();
		Navigator.Select(Navigator.Num() - 2); // the last row, above BACK
		Navigator.HandleKey(EKeys::Enter);
		TestTrue(TEXT("Accept on the last row turns it on"), Settings->bUnlockAll);
		TestTrue(TEXT("in the career"), Loaded->GetSave().bUnlockAll);
		Settings->ToggleUnlockAll();
		TestFalse(TEXT("and the toggle turns it off"), Loaded->GetSave().bUnlockAll);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerGearTierCards, "KiteSurf.Career.GearTierCards", CareerGearTest::Flags)

bool FKiteSurfCareerGearTierCards::RunTest(const FString& Parameters)
{
	const FCareerData& Data = CareerCatalog::Get();
	TArray<FCareerTierCard> Cards = CareerGear::TierCards(0, Data);
	if (!TestEqual(TEXT("One card per tier"), Cards.Num(), Data.Tiers.Num()) || Cards.Num() < 3)
	{
		return false;
	}
	TestTrue(TEXT("On a new save the first tier is reached"), Cards[0].bReached);
	TestEqual(TEXT("and lends the shack's kit"), Cards[0].Gifts, FString(TEXT("Mags lends the shack's kit")));
	TestTrue(TEXT("the second is next"), Cards[1].bNext);
	TestEqual(TEXT("with its followers to go"), Cards[1].ToGo, 500);
	TestTrue(TEXT("and its gifts named"), Cards[1].Gifts.Contains(TEXT("Shack Bay sunrise")));
	TestFalse(TEXT("the third is ahead, not next"), Cards[2].bNext || Cards[2].bReached);

	Cards = CareerGear::TierCards(3000, Data);
	TestTrue(TEXT("At 3,000 Gustline flow rider is reached"), Cards[2].bReached && Cards[2].Id == FName(TEXT("FlowRider")));
	TestTrue(TEXT("Gustline team is next"), Cards[3].bNext);
	TestEqual(TEXT("5,000 to go"), Cards[3].ToGo, 5000);

	Cards = CareerGear::TierCards(1000000, Data);
	TestFalse(TEXT("At the top nothing is next"), Cards.ContainsByPredicate([](const FCareerTierCard& C) { return C.bNext || !C.bReached; }));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
