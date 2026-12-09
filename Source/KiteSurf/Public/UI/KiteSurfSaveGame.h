#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Tricks/TrickBook.h"
#include "School/LessonProgress.h"
#include "Career/CareerSave.h"
#include "KiteSurfSaveGame.generated.h"

UCLASS()
class KITESURF_API UKiteSurfSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UKiteSurfSaveGame();

	/** Wind strength in knots (KiteGear::MinWindKnots to MaxWindKnots, default 20) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float WindStrengthKnots;

	/** Master volume (0.0 to 1.0, default 1.0) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MasterVolume;

	/** Music volume (0.0 to 1.0, default 0.6) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MusicVolume;

	/** Ambient volume (0.0 to 1.0, default 1.0) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float AmbientVolume;

	/** Effects volume (0.0 to 1.0, default 1.0) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float EffectsVolume;

	/** Whether onboarding prompts should be skipped */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSkipOnboarding;

	/** Whether the player has completed the first-run onboarding prompt sequence */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bOnboardingCompleted;

	/** Chosen rider, as an ERiderCharacter index (default 0, Santa) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	int32 RiderCharacterIndex;

	/** Chosen kite size in m^2 (default 9); 0 means the size recommended for the wind */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float KiteSizeM2;

	/** Chosen kite model, as an EKiteModel index (default 0, the loop kite) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	int32 KiteModelIndex;

	/** Chosen board, as an EBoardSize index (default 1, the 138) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	int32 BoardSizeIndex;

	/** Use the controller's motion sensors as the bar (off by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bMotionBar;

	/**
	 * The bar springs back to the middle when the power input is let go (on by default). Saves made
	 * before this setting have no such property and load with it on.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bBarReturnsToMiddle;

	/** How the motion bar reads power, as an EMotionSheetMode index (default 0, Tilt) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	int32 MotionSheetModeIndex;

	/** How the kite is flown with touch controls, as an EKiteTouchKiteMode index (default 0, Tilt) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	int32 TouchKiteModeIndex = 0;

	/**
	 * Where the power comes from with touch controls, as an EKiteTouchPowerMode index (default 0, Stick: the
	 * board stick's up and down). Saves made before the setting, and those from when 0 was the power slider, load as Stick.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	int32 TouchPowerModeIndex = 0;

	/** How much a tilt of the phone does (default 1). Saves made before the setting load with the default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float TiltSensitivity = 1.0f;

	/** The riding HUD's jump guide: BUILD, SEND, POP (on by default; a save from before the setting loads with it on) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bJumpGuide = true;

	/** Controller vibration (on by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bHaptics;

	/** Reduced motion: no camera shake or pop punch, gentler camera kick (off by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bReducedMotion = false;

	/** What is in the water at the spot (all on by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSpotIslands;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSpotSandbars;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSpotSharks;

	/**
	 * Tricks landed and the bests on each (T2.7). Saves made before the trick book have no such
	 * property and load with it empty: tagged property serialisation leaves the default.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progress")
	FTrickBook TrickBook;

	/**
	 * Best best-three session total per session length in whole seconds (T2.5): 90 -> the best
	 * 90 s session. Saves made before sessions have no such property and load with no best.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progress")
	TMap<int32, float> BestSessionTotalBySeconds;

	/**
	 * Best freestyle heat total per attempt count (T3.6): 7 -> the best 7-trick heat. Saves made
	 * before heats have no such property and load with no best.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progress")
	TMap<int32, float> BestFreestyleHeatTotalByAttempts;

	/**
	 * Kite school results per lesson (S2), owned at run time by ULessonSubsystem. Saves made before
	 * the kite school have no such property and load with it empty. Separate from the trick book:
	 * resetting lesson progress never touches TrickBook.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progress")
	FLessonProgressBook LessonProgress;

	/**
	 * Career progress (docs/story.md section 8, CR1), owned at run time by UCareerSubsystem: goals
	 * banked, bests, stamps, the finale, and the unlock toggles. Saves made before the career have no
	 * such property and load with it empty; MigrateToCurrentVersion then marks them grandfathered.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progress")
	FCareerSave Career;

	/**
	 * What the save's content follows: 0 for a save written before versions existed (tagged property
	 * serialisation leaves the constructor's 0), CurrentVersion for one written since. Loading
	 * (LoadOrCreateSettings) migrates an older save in memory, and every write (SaveSettings,
	 * UKiteSurfGameInstance::WriteToSaveGame) stamps CurrentVersion, so a migration lands once.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Settings")
	int32 SaveVersion = 0;

	/**
	 * 1: the default loadout, the 9 m loop kite in 20 kn on the 138 (docs/tutorials.md 3.1). Saves
	 * from before it carry gear from the forced first-run kite school and older defaults, and get the
	 * default loadout once.
	 */
	static constexpr int32 DefaultLoadoutVersion = 1;
	/**
	 * 2: the career (docs/story.md section 5). A save from before it is grandfathered: it keeps every
	 * kite, board, rider, spot and wind it could already choose (Career.bGrandfathered, set once).
	 */
	static constexpr int32 CareerVersion = 2;
	static constexpr int32 CurrentVersion = CareerVersion;

	/**
	 * Brings a save of an older SaveVersion up to CurrentVersion. Below DefaultLoadoutVersion the gear
	 * (wind, kite size, kite model, board) becomes the default loadout; the rider, the spot features,
	 * volumes and controls, the onboarding flags and all progress are kept. Below CareerVersion the
	 * save is marked grandfathered (Career.bGrandfathered): everything stays unlocked. True when anything was
	 * migrated; false, with nothing changed, for a current save.
	 */
	bool MigrateToCurrentVersion();

	static const FString DefaultSaveSlot;
	static const int32 DefaultUserIndex;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	/**
	 * Whether a brand-new save starts with UNLOCK ALL on (Career.bUnlockAll). True in Shipping builds,
	 * which are the TestFlight builds (scripts/upload-testflight.sh), so testers can try every kite,
	 * board, rider, spot and wind at once; they can turn it off in Settings. False in Development and
	 * the editor, so the career keeps its locks there. A save that already exists is never changed.
	 */
	static bool NewSaveUnlocksAll();

	static UKiteSurfSaveGame* LoadOrCreateSettings(const FString& SlotName = TEXT("Settings"), int32 UserIndex = 0);

	UFUNCTION(BlueprintCallable, Category = "Settings")
	bool SaveSettings(const FString& SlotName = TEXT("Settings"), int32 UserIndex = 0);
};
