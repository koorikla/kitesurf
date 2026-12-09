#include "UI/KiteSurfSaveGame.h"
#include "KiteGear.h"
#include "KiteSurf.h"
#include "UI/KiteSurfGameInstance.h"
#include "Kismet/GameplayStatics.h"

const FString UKiteSurfSaveGame::DefaultSaveSlot = TEXT("Settings");
const int32 UKiteSurfSaveGame::DefaultUserIndex = 0;

UKiteSurfSaveGame::UKiteSurfSaveGame()
	: WindStrengthKnots(UKiteSurfGameInstance::DefaultWindKnots)
	, MasterVolume(1.0f)
	, MusicVolume(0.6f)
	, AmbientVolume(1.0f)
	, EffectsVolume(1.0f)
	, bSkipOnboarding(false)
	, bOnboardingCompleted(false)
	, RiderCharacterIndex(0)
	, KiteSizeM2(UKiteSurfGameInstance::DefaultKiteSizeM2)
	, KiteModelIndex(static_cast<int32>(UKiteSurfGameInstance::DefaultKiteModel))
	, BoardSizeIndex(static_cast<int32>(UKiteSurfGameInstance::DefaultBoardSize))
	, bMotionBar(false)
	, bBarReturnsToMiddle(true)
	, MotionSheetModeIndex(0)
	, bHaptics(true)
	, bSpotIslands(true)
	, bSpotSandbars(true)
	, bSpotSharks(true)
{
}

UKiteSurfSaveGame* UKiteSurfSaveGame::LoadOrCreateSettings(const FString& SlotName, int32 UserIndex)
{
	if (UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex))
	{
		if (USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex))
		{
			if (UKiteSurfSaveGame* SaveGame = Cast<UKiteSurfSaveGame>(Loaded))
			{
				// In memory only: the next write (any SaveSettingsToDisk) stamps the version. A player
				// who changes nothing meanwhile gets the same migration on the next load; one who
				// chooses gear afterwards writes it with the current version and keeps it.
				SaveGame->MigrateToCurrentVersion();
				SaveGame->WindStrengthKnots = FMath::Clamp(SaveGame->WindStrengthKnots, KiteGear::MinWindKnots, KiteGear::MaxWindKnots);
				SaveGame->MasterVolume = FMath::Clamp(SaveGame->MasterVolume, 0.0f, 1.0f);
				return SaveGame;
			}
		}
	}

	UKiteSurfSaveGame* NewSave = NewObject<UKiteSurfSaveGame>();
	NewSave->WindStrengthKnots = UKiteSurfGameInstance::DefaultWindKnots;
	NewSave->MasterVolume = 1.0f;
	NewSave->bSkipOnboarding = false;
	NewSave->bOnboardingCompleted = false;
	NewSave->SaveVersion = CurrentVersion; // a new save has nothing to migrate
	NewSave->Career.bUnlockAll = NewSaveUnlocksAll();
	return NewSave;
}

bool UKiteSurfSaveGame::NewSaveUnlocksAll()
{
	return UE_BUILD_SHIPPING != 0;
}

bool UKiteSurfSaveGame::MigrateToCurrentVersion()
{
	if (SaveVersion >= CurrentVersion)
	{
		return false;
	}
	if (SaveVersion < DefaultLoadoutVersion)
	{
		UE_LOG(LogKiteSurf, Log, TEXT("Save version %d: the gear (%.0f kn, kite %.0f m2, model %d, board %d) becomes the default loadout"),
			SaveVersion, WindStrengthKnots, KiteSizeM2, KiteModelIndex, BoardSizeIndex);
		WindStrengthKnots = UKiteSurfGameInstance::DefaultWindKnots;
		KiteSizeM2 = UKiteSurfGameInstance::DefaultKiteSizeM2;
		KiteModelIndex = static_cast<int32>(UKiteSurfGameInstance::DefaultKiteModel);
		BoardSizeIndex = static_cast<int32>(UKiteSurfGameInstance::DefaultBoardSize);
	}
	if (SaveVersion < CareerVersion)
	{
		// A save from before the career keeps everything it could choose (docs/story.md section 5).
		UE_LOG(LogKiteSurf, Log, TEXT("Save version %d is from before the career: grandfathered, everything stays unlocked"), SaveVersion);
		Career.bGrandfathered = true;
	}
	SaveVersion = CurrentVersion;
	return true;
}

bool UKiteSurfSaveGame::SaveSettings(const FString& SlotName, int32 UserIndex)
{
	WindStrengthKnots = FMath::Clamp(WindStrengthKnots, KiteGear::MinWindKnots, KiteGear::MaxWindKnots);
	MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
	// Whatever is written now was written by this version of the game.
	SaveVersion = CurrentVersion;
	return UGameplayStatics::SaveGameToSlot(this, SlotName, UserIndex);
}
