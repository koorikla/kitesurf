#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "RiderCharacter.h"
#include "KiteGear.h"
#include "KiteMotionBar.h"
#include "UI/KiteSurfTouchInput.h"
#include "Tricks/TrickBook.h"
#include "KiteSurfGameInstance.generated.h"

class UKiteSurfSaveGame;
struct FJumpRecord;

UCLASS()
class KITESURF_API UKiteSurfGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	UKiteSurfGameInstance();

	virtual void Init() override;

	/**
	 * The default loadout, the sweet spot for an arcade ride: the 9 m loop kite in 20 kn on the 138,
	 * at the open ocean spot. A new save starts with it, PLAY rides it until the player chooses other
	 * gear, the gear screen's DEFAULT GEAR puts it back, and a save from before
	 * UKiteSurfSaveGame::DefaultLoadoutVersion is moved to it once.
	 */
	static constexpr float DefaultWindKnots = 20.0f;
	static constexpr float DefaultKiteSizeM2 = 9.0f;
	static constexpr EKiteModel DefaultKiteModel = EKiteModel::Loop;
	static constexpr EBoardSize DefaultBoardSize = EBoardSize::Medium;
	static const TCHAR* const DefaultMapName; // L_OpenWater

	/** Sets the wind, kite size, kite model, board and map to the default loadout; the rider and the spot features stay. Does not write to disk. */
	void ApplyDefaultLoadout();

	/** Whether the wind, kite size, kite model, board and map are the default loadout. */
	bool HasDefaultLoadout() const;

	/** What PLAY will ride, for the main menu: e.g. "9 m LOOP  ·  20 kn  ·  Open Ocean". */
	FString GetLoadoutSummary() const;

	/** The name a player sees for a ride map: "Open Ocean", "Flat Water", "Storm". */
	static FString GetMapDisplayName(const FString& MapName);

	/** Chosen wind strength in knots passed between menus and gameplay levels (default 20 kn, which suits the default 9 m kite) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float PendingWindKnots;

	/** Master audio volume (0.0 to 1.0, default 1.0) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MasterVolume;

	/** Music volume (0.0 to 1.0, default 0.6), on top of the master volume */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float MusicVolume;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetMusicVolume(float InVolume);

	/** Ambient volume (0.0 to 1.0, default 1.0): wind, water, spray, lines and the kite */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float AmbientVolume;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetAmbientVolume(float InVolume);

	/** Effects volume (0.0 to 1.0, default 1.0): the pop, landings, crashes and the menus' sounds */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float EffectsVolume;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetEffectsVolume(float InVolume);

	/** Whether onboarding prompts should be skipped */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSkipOnboarding;

	/** Whether onboarding tutorial has been completed */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bOnboardingCompleted;

	/** Who rides the board */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	ERiderCharacter RiderCharacter;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetRiderCharacter(ERiderCharacter InCharacter);

	/** Use the controller's motion sensors as the bar instead of the right stick (off by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bMotionBar;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetMotionBar(bool bEnabled);

	/** How the motion bar reads power: tip the pad (Tilt, the default) or move it up and down (Move) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	EMotionSheetMode MotionSheetMode;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetMotionSheetMode(EMotionSheetMode InMode);

	/** How the kite is flown with touch controls: the phone held as the bar (Tilt, the default) or a stick under the right thumb (Drag) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	EKiteTouchKiteMode TouchKiteMode;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetTouchKiteMode(EKiteTouchKiteMode InMode);

	/** Where the power comes from with touch controls: the board stick's up and down (Stick, the default) or the phone's pitch (Tilt) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	EKiteTouchPowerMode TouchPowerMode;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetTouchPowerMode(EKiteTouchPowerMode InMode);

	/** How much a tilt of the phone does (1 by default; 2 needs half the angle) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float TiltSensitivity;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetTiltSensitivity(float InSensitivity);

	/** The tilt sensitivity steps the settings screen offers. */
	static TConstArrayView<float> GetTiltSensitivitySteps();

	/** The bar springs back to the middle when the power keys, stick or triggers are let go (on by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bBarReturnsToMiddle;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetBarReturnsToMiddle(bool bEnabled);

	/** The riding HUD's jump guide (Settings > JUMP GUIDE; on by default): UI/KiteSurfJumpGuide.h */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bJumpGuide = true;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetJumpGuide(bool bEnabled);

	/** Controller vibration on pops, landings, crashes and hard pulls (on by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bHaptics;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetHaptics(bool bEnabled);

	/** Reduced motion (kitesurf.ReducedMotion): no camera shake or pop punch, gentler camera kick (off by default) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bReducedMotion = false;

	/** Sets bReducedMotion and the kitesurf.ReducedMotion cvar the ride feel reads. */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetReducedMotion(bool bEnabled);

	/** What is in the water at the spot */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSpotIslands;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSpotSandbars;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	bool bSpotSharks;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetSpotFeatures(bool bIslands, bool bSandbars, bool bSharks);

	/** The kind of kite to rig */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	EKiteModel KiteModel;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetKiteModel(EKiteModel InModel);

	/** The board to ride */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	EBoardSize BoardSize;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetBoardSize(EBoardSize InSize);

	/** Chosen kite size in m^2 (default 9, the middle of the range); 0 means the size recommended for the wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	float KiteSizeM2;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetKiteSizeM2(float InSizeM2);

	/** The kite that will be rigged: the chosen size, or the recommended one for PendingWindKnots. */
	UFUNCTION(BlueprintPure, Category = "Settings")
	float GetEffectiveKiteSizeM2() const;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetSkipOnboarding(bool bInSkip);

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetOnboardingCompleted(bool bInCompleted);

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void LoadSettingsFromDisk();

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SaveSettingsToDisk();

	/**
	 * Takes the settings, the trick book and the session and heat bests from a loaded save, and hands the
	 * lesson progress to ULessonSubsystem when it exists (it does once Init has run): what
	 * LoadSettingsFromDisk does with the Settings slot.
	 */
	void ApplySaveGame(const UKiteSurfSaveGame& SaveGame);

	/**
	 * Writes the settings, the trick book and the session and heat bests into a save, and the lesson
	 * progress from ULessonSubsystem when it exists (otherwise the save's progress is left as it
	 * was): what SaveSettingsToDisk does before writing the Settings slot.
	 */
	void WriteToSaveGame(UKiteSurfSaveGame& SaveGame) const;

	/** The tricks landed so far, loaded from and saved to the Settings slot with the settings. */
	const FTrickBook& GetTrickBook() const { return TrickBook; }

	/**
	 * Counts a finished jump in the trick book (FTrickBook::RecordLanding, twin-tip). True when it
	 * was the first landing of that trick. Does not write to disk itself: called by
	 * UTrickTrackerComponent::StepTracker on every finished jump, which calls SaveSettingsToDisk
	 * when this returns true (review batch D, problem 7).
	 */
	bool RecordTrickLanding(const FJumpRecord& Record);

	/** Whether a best-three session of this length (whole seconds) has a local best. */
	bool HasBestSessionTotal(int32 DurationSeconds) const { return BestSessionTotalBySeconds.Contains(DurationSeconds); }

	/** The local best best-three session total for this length (whole seconds); 0 when there is none. */
	float GetBestSessionTotal(int32 DurationSeconds) const;

	/**
	 * Offers a finished best-three session's total (T2.5). True when it is a new local best for its
	 * length (the first session of that length scoring above 0, or beating the best), which is then
	 * kept. Does not write to disk: the caller saves through SaveSettingsToDisk.
	 */
	bool RecordSessionTotal(int32 DurationSeconds, float Total);

	/** The local bests per session length, loaded from and saved to the Settings slot with the settings. */
	const TMap<int32, float>& GetBestSessionTotals() const { return BestSessionTotalBySeconds; }

	/** Whether a freestyle heat of this many attempts has a local best. */
	bool HasBestHeatTotal(int32 Attempts) const { return BestFreestyleHeatTotalByAttempts.Contains(Attempts); }

	/** The local best freestyle heat total for this many attempts; 0 when there is none. */
	float GetBestHeatTotal(int32 Attempts) const;

	/**
	 * Offers a finished freestyle heat's total (T3.6). True when it is a new local best for its
	 * attempt count (the first heat of that count scoring above 0, or beating the best), which is
	 * then kept. Does not write to disk: the caller saves through SaveSettingsToDisk.
	 */
	bool RecordHeatTotal(int32 Attempts, float Total);

	/** The local bests per heat attempt count, loaded from and saved to the Settings slot with the settings. */
	const TMap<int32, float>& GetBestHeatTotals() const { return BestFreestyleHeatTotalByAttempts; }

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetPendingWindKnots(float InKnots);

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetMasterVolume(float InVolume);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Settings")
	FString PendingMapName = TEXT("L_OpenWater");

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetPendingMapName(const FString& InMapName) { PendingMapName = InMapName; }

private:
	FTrickBook TrickBook;

	TMap<int32, float> BestSessionTotalBySeconds;

	TMap<int32, float> BestFreestyleHeatTotalByAttempts;
};
