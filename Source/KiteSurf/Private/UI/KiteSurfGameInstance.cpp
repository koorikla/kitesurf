#include "UI/KiteSurfGameInstance.h"
#include "KiteGear.h"
#include "HAL/IConsoleManager.h"
#include "KiteComponent.h"
#include "UI/KiteSurfSaveGame.h"
#include "School/LessonSubsystem.h"
#include "Career/CareerSubsystem.h"
#include "Tricks/JumpRecord.h"
#include "Misc/App.h"

const TCHAR* const UKiteSurfGameInstance::DefaultMapName = TEXT("L_OpenWater");

UKiteSurfGameInstance::UKiteSurfGameInstance()
	: PendingWindKnots(DefaultWindKnots)
	, MasterVolume(1.0f)
	, MusicVolume(0.6f)
	, AmbientVolume(1.0f)
	, EffectsVolume(1.0f)
	, bSkipOnboarding(false)
	, bOnboardingCompleted(false)
	, RiderCharacter(ERiderCharacter::Santa)
	, bMotionBar(false)
	, MotionSheetMode(EMotionSheetMode::Tilt)
	, TouchKiteMode(EKiteTouchKiteMode::Tilt)
	, TouchPowerMode(EKiteTouchPowerMode::Stick)
	, TiltSensitivity(1.0f)
	, bBarReturnsToMiddle(true)
	, bHaptics(true)
	, bSpotIslands(true)
	, bSpotSandbars(true)
	, bSpotSharks(true)
	, KiteModel(DefaultKiteModel)
	, BoardSize(DefaultBoardSize)
	, KiteSizeM2(DefaultKiteSizeM2)
{
}

void UKiteSurfGameInstance::ApplyDefaultLoadout()
{
	SetPendingWindKnots(DefaultWindKnots);
	SetKiteSizeM2(DefaultKiteSizeM2);
	SetKiteModel(DefaultKiteModel);
	SetBoardSize(DefaultBoardSize);
	SetPendingMapName(DefaultMapName);
}

bool UKiteSurfGameInstance::HasDefaultLoadout() const
{
	return FMath::IsNearlyEqual(PendingWindKnots, DefaultWindKnots) && KiteSizeM2 == DefaultKiteSizeM2
		&& KiteModel == DefaultKiteModel && BoardSize == DefaultBoardSize && PendingMapName == DefaultMapName;
}

FString UKiteSurfGameInstance::GetLoadoutSummary() const
{
	FString KiteName = KiteGear::GetDisplayName(KiteModel);
	int32 Space = INDEX_NONE;
	if (KiteName.FindChar(TEXT(' '), Space))
	{
		KiteName.LeftInline(Space); // "LOOP (3 STRUT)" -> "LOOP"
	}
	return FString::Printf(TEXT("%.0f m %s  ·  %.0f kn  ·  %s"), GetEffectiveKiteSizeM2(), *KiteName, PendingWindKnots, *GetMapDisplayName(PendingMapName));
}

FString UKiteSurfGameInstance::GetMapDisplayName(const FString& MapName)
{
	if (MapName == TEXT("L_FlatWater"))
	{
		return TEXT("Flat Water");
	}
	if (MapName == TEXT("L_StormWater"))
	{
		return TEXT("Storm");
	}
	return TEXT("Open Ocean");
}

void UKiteSurfGameInstance::Init()
{
	Super::Init();
	LoadSettingsFromDisk();
}

void UKiteSurfGameInstance::LoadSettingsFromDisk()
{
	UKiteSurfSaveGame* SaveGame = UKiteSurfSaveGame::LoadOrCreateSettings();
	if (SaveGame)
	{
		ApplySaveGame(*SaveGame);
	}
}

void UKiteSurfGameInstance::ApplySaveGame(const UKiteSurfSaveGame& SaveGame)
{
	PendingWindKnots = FMath::Clamp(SaveGame.WindStrengthKnots, KiteGear::MinWindKnots, KiteGear::MaxWindKnots);
	MasterVolume = FMath::Clamp(SaveGame.MasterVolume, 0.0f, 1.0f);
	MusicVolume = FMath::Clamp(SaveGame.MusicVolume, 0.0f, 1.0f);
	AmbientVolume = FMath::Clamp(SaveGame.AmbientVolume, 0.0f, 1.0f);
	EffectsVolume = FMath::Clamp(SaveGame.EffectsVolume, 0.0f, 1.0f);
	bSkipOnboarding = SaveGame.bSkipOnboarding;
	bOnboardingCompleted = SaveGame.bOnboardingCompleted;
	RiderCharacter = RiderCharacter::FromIndex(SaveGame.RiderCharacterIndex);
	SetKiteSizeM2(SaveGame.KiteSizeM2);
	KiteModel = KiteGear::KiteModelFromIndex(SaveGame.KiteModelIndex);
	bMotionBar = SaveGame.bMotionBar;
	MotionSheetMode = SaveGame.MotionSheetModeIndex == static_cast<int32>(EMotionSheetMode::Move) ? EMotionSheetMode::Move : EMotionSheetMode::Tilt;
	bBarReturnsToMiddle = SaveGame.bBarReturnsToMiddle;
	SetTouchKiteMode(SaveGame.TouchKiteModeIndex == static_cast<int32>(EKiteTouchKiteMode::Drag) ? EKiteTouchKiteMode::Drag : EKiteTouchKiteMode::Tilt);
	SetTouchPowerMode(SaveGame.TouchPowerModeIndex == static_cast<int32>(EKiteTouchPowerMode::Tilt) ? EKiteTouchPowerMode::Tilt : EKiteTouchPowerMode::Stick);
	SetTiltSensitivity(SaveGame.TiltSensitivity);
	bHaptics = SaveGame.bHaptics;
	SetReducedMotion(SaveGame.bReducedMotion);
	bJumpGuide = SaveGame.bJumpGuide;
	SetSpotFeatures(SaveGame.bSpotIslands, SaveGame.bSpotSandbars, SaveGame.bSpotSharks);
	BoardSize = KiteGear::BoardSizeFromIndex(SaveGame.BoardSizeIndex);
	TrickBook.SetEntries(SaveGame.TrickBook.GetEntries());
	BestSessionTotalBySeconds = SaveGame.BestSessionTotalBySeconds;
	BestFreestyleHeatTotalByAttempts = SaveGame.BestFreestyleHeatTotalByAttempts;
	if (ULessonSubsystem* Lessons = GetSubsystem<ULessonSubsystem>())
	{
		Lessons->LoadFromSaveGame(SaveGame);
	}
	if (UCareerSubsystem* CareerSubsystem = GetSubsystem<UCareerSubsystem>())
	{
		CareerSubsystem->LoadFromSaveGame(SaveGame);
	}
	FApp::SetVolumeMultiplier(MasterVolume);
}

void UKiteSurfGameInstance::SaveSettingsToDisk()
{
	UKiteSurfSaveGame* SaveGame = UKiteSurfSaveGame::LoadOrCreateSettings();
	if (SaveGame)
	{
		WriteToSaveGame(*SaveGame);
		SaveGame->SaveSettings();
	}
}

void UKiteSurfGameInstance::WriteToSaveGame(UKiteSurfSaveGame& SaveGame) const
{
	SaveGame.WindStrengthKnots = FMath::Clamp(PendingWindKnots, KiteGear::MinWindKnots, KiteGear::MaxWindKnots);
	SaveGame.MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
	SaveGame.MusicVolume = FMath::Clamp(MusicVolume, 0.0f, 1.0f);
	SaveGame.AmbientVolume = FMath::Clamp(AmbientVolume, 0.0f, 1.0f);
	SaveGame.EffectsVolume = FMath::Clamp(EffectsVolume, 0.0f, 1.0f);
	SaveGame.bSkipOnboarding = bSkipOnboarding;
	SaveGame.bOnboardingCompleted = bOnboardingCompleted;
	SaveGame.RiderCharacterIndex = static_cast<int32>(RiderCharacter);
	SaveGame.KiteSizeM2 = KiteSizeM2;
	SaveGame.KiteModelIndex = static_cast<int32>(KiteModel);
	SaveGame.bMotionBar = bMotionBar;
	SaveGame.MotionSheetModeIndex = static_cast<int32>(MotionSheetMode);
	SaveGame.bBarReturnsToMiddle = bBarReturnsToMiddle;
	SaveGame.TouchKiteModeIndex = static_cast<int32>(TouchKiteMode);
	SaveGame.TouchPowerModeIndex = static_cast<int32>(TouchPowerMode);
	SaveGame.TiltSensitivity = TiltSensitivity;
	SaveGame.bHaptics = bHaptics;
	SaveGame.bReducedMotion = bReducedMotion;
	SaveGame.bJumpGuide = bJumpGuide;
	SaveGame.bSpotIslands = bSpotIslands;
	SaveGame.bSpotSandbars = bSpotSandbars;
	SaveGame.bSpotSharks = bSpotSharks;
	SaveGame.BoardSizeIndex = static_cast<int32>(BoardSize);
	SaveGame.TrickBook = TrickBook;
	SaveGame.BestSessionTotalBySeconds = BestSessionTotalBySeconds;
	SaveGame.BestFreestyleHeatTotalByAttempts = BestFreestyleHeatTotalByAttempts;
	// The game instance holds current-version settings (an older save was migrated as it loaded).
	SaveGame.SaveVersion = UKiteSurfSaveGame::CurrentVersion;
	if (const ULessonSubsystem* Lessons = GetSubsystem<ULessonSubsystem>())
	{
		Lessons->WriteToSaveGame(SaveGame);
	}
	// Without the subsystem the save's career is left as it is (it was loaded from the slot).
	if (const UCareerSubsystem* CareerSubsystem = GetSubsystem<UCareerSubsystem>())
	{
		CareerSubsystem->WriteToSaveGame(SaveGame);
	}
}

bool UKiteSurfGameInstance::RecordTrickLanding(const FJumpRecord& Record)
{
	return TrickBook.RecordLanding(Record);
}

float UKiteSurfGameInstance::GetBestSessionTotal(int32 DurationSeconds) const
{
	const float* Best = BestSessionTotalBySeconds.Find(DurationSeconds);
	return Best ? *Best : 0.0f;
}

bool UKiteSurfGameInstance::RecordSessionTotal(int32 DurationSeconds, float Total)
{
	const float* Best = BestSessionTotalBySeconds.Find(DurationSeconds);
	if (Total <= 0.0f || (Best && Total <= *Best))
	{
		return false;
	}
	BestSessionTotalBySeconds.Add(DurationSeconds, Total);
	return true;
}

float UKiteSurfGameInstance::GetBestHeatTotal(int32 Attempts) const
{
	const float* Best = BestFreestyleHeatTotalByAttempts.Find(Attempts);
	return Best ? *Best : 0.0f;
}

bool UKiteSurfGameInstance::RecordHeatTotal(int32 Attempts, float Total)
{
	const float* Best = BestFreestyleHeatTotalByAttempts.Find(Attempts);
	if (Total <= 0.0f || (Best && Total <= *Best))
	{
		return false;
	}
	BestFreestyleHeatTotalByAttempts.Add(Attempts, Total);
	return true;
}

void UKiteSurfGameInstance::SetPendingWindKnots(float InKnots)
{
	PendingWindKnots = FMath::Clamp(InKnots, KiteGear::MinWindKnots, KiteGear::MaxWindKnots);
}

void UKiteSurfGameInstance::SetMasterVolume(float InVolume)
{
	MasterVolume = FMath::Clamp(InVolume, 0.0f, 1.0f);
	FApp::SetVolumeMultiplier(MasterVolume);
}

void UKiteSurfGameInstance::SetSkipOnboarding(bool bInSkip)
{
	bSkipOnboarding = bInSkip;
}

void UKiteSurfGameInstance::SetOnboardingCompleted(bool bInCompleted)
{
	bOnboardingCompleted = bInCompleted;
}

void UKiteSurfGameInstance::SetRiderCharacter(ERiderCharacter InCharacter)
{
	RiderCharacter = RiderCharacter::FromIndex(static_cast<int32>(InCharacter));
}

void UKiteSurfGameInstance::SetKiteSizeM2(float InSizeM2)
{
	// Anything that is not one of the sizes on offer means "recommend one".
	KiteSizeM2 = UKiteComponent::GetKiteSizesM2().Contains(InSizeM2) ? InSizeM2 : 0.0f;
}

float UKiteSurfGameInstance::GetEffectiveKiteSizeM2() const
{
	return KiteSizeM2 > 0.0f ? KiteSizeM2 : UKiteComponent::RecommendKiteSizeM2(PendingWindKnots);
}

void UKiteSurfGameInstance::SetKiteModel(EKiteModel InModel)
{
	KiteModel = KiteGear::KiteModelFromIndex(static_cast<int32>(InModel));
}

void UKiteSurfGameInstance::SetBoardSize(EBoardSize InSize)
{
	BoardSize = KiteGear::BoardSizeFromIndex(static_cast<int32>(InSize));
}

void UKiteSurfGameInstance::SetSpotFeatures(bool bIslands, bool bSandbars, bool bSharks)
{
	bSpotIslands = bIslands;
	bSpotSandbars = bSandbars;
	bSpotSharks = bSharks;
}

void UKiteSurfGameInstance::SetMotionBar(bool bEnabled)
{
	bMotionBar = bEnabled;
}

void UKiteSurfGameInstance::SetMotionSheetMode(EMotionSheetMode InMode)
{
	MotionSheetMode = InMode == EMotionSheetMode::Move ? EMotionSheetMode::Move : EMotionSheetMode::Tilt;
}

void UKiteSurfGameInstance::SetBarReturnsToMiddle(bool bEnabled)
{
	bBarReturnsToMiddle = bEnabled;
}

void UKiteSurfGameInstance::SetTouchKiteMode(EKiteTouchKiteMode InMode)
{
	TouchKiteMode = InMode == EKiteTouchKiteMode::Drag ? EKiteTouchKiteMode::Drag : EKiteTouchKiteMode::Tilt;
}

void UKiteSurfGameInstance::SetTouchPowerMode(EKiteTouchPowerMode InMode)
{
	TouchPowerMode = InMode == EKiteTouchPowerMode::Tilt ? EKiteTouchPowerMode::Tilt : EKiteTouchPowerMode::Stick;
}

TConstArrayView<float> UKiteSurfGameInstance::GetTiltSensitivitySteps()
{
	static const float Steps[] = { 0.6f, 0.8f, 1.0f, 1.25f, 1.6f, 2.0f };
	return Steps;
}

void UKiteSurfGameInstance::SetTiltSensitivity(float InSensitivity)
{
	// A save from before the setting, or a bad value, reads as the default.
	TiltSensitivity = InSensitivity > 0.0f ? FMath::Clamp(InSensitivity, 0.25f, 4.0f) : 1.0f;
}

void UKiteSurfGameInstance::SetJumpGuide(bool bEnabled)
{
	bJumpGuide = bEnabled;
}

void UKiteSurfGameInstance::SetHaptics(bool bEnabled)
{
	bHaptics = bEnabled;
}

void UKiteSurfGameInstance::SetReducedMotion(bool bEnabled)
{
	bReducedMotion = bEnabled;
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("kitesurf.ReducedMotion")))
	{
		Var->Set(bEnabled ? 1 : 0, ECVF_SetByGameSetting);
	}
}

void UKiteSurfGameInstance::SetMusicVolume(float InVolume)
{
	MusicVolume = FMath::Clamp(InVolume, 0.0f, 1.0f);
}

void UKiteSurfGameInstance::SetAmbientVolume(float InVolume)
{
	AmbientVolume = FMath::Clamp(InVolume, 0.0f, 1.0f);
}

void UKiteSurfGameInstance::SetEffectsVolume(float InVolume)
{
	EffectsVolume = FMath::Clamp(InVolume, 0.0f, 1.0f);
}
