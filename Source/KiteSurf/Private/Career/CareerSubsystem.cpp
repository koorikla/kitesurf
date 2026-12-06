#include "Career/CareerSubsystem.h"
#include "Career/CareerCatalog.h"
#include "School/LessonSubsystem.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfSaveGame.h"

DEFINE_LOG_CATEGORY(LogKiteCareer);

bool UCareerSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return Outer && Outer->IsA<UKiteSurfGameInstance>();
}

bool UCareerSubsystem::BankGoal(FName GoalId)
{
	if (!CareerRules::BankGoal(Save, GoalId, CareerCatalog::Get()))
	{
		if (!CareerCatalog::Get().FindGoal(GoalId))
		{
			UE_LOG(LogKiteCareer, Warning, TEXT("BankGoal: no goal %s in the catalogue; ignored"), *GoalId.ToString());
		}
		return false;
	}
	UE_LOG(LogKiteCareer, Log, TEXT("Goal banked: %s (%d followers)"), *GoalId.ToString(), GetFollowers());
	OnGoalBanked.Broadcast(GoalId);
	SaveProgress();
	return true;
}

bool UCareerSubsystem::RecordRun(FName SessionId, float Score)
{
	if (!CareerCatalog::Get().FindSession(SessionId))
	{
		UE_LOG(LogKiteCareer, Warning, TEXT("RecordRun: no session %s in the catalogue; ignored"), *SessionId.ToString());
		return false;
	}
	const bool bRaised = CareerRules::RecordRun(Save, SessionId, Score, CareerCatalog::Get());
	UE_LOG(LogKiteCareer, Log, TEXT("Run of %s: %.1f%s"), *SessionId.ToString(), Score, bRaised ? TEXT(" (new best)") : TEXT(""));
	SaveProgress();
	return bRaised;
}

bool UCareerSubsystem::RecordChallenge(FName StopId, float Value)
{
	const bool bChanged = CareerRules::RecordChallenge(Save, StopId, Value, CareerCatalog::Get());
	if (bChanged)
	{
		UE_LOG(LogKiteCareer, Log, TEXT("Challenge at %s: %.2f"), *StopId.ToString(), Value);
		SaveProgress();
	}
	return bChanged;
}

bool UCareerSubsystem::VisitStop(FName StopId)
{
	if (!IsStopOpen(StopId) || !CareerRules::VisitStop(Save, StopId, CareerCatalog::Get()))
	{
		return false;
	}
	SaveProgress();
	return true;
}

void UCareerSubsystem::SetUnlockAll(bool bEnabled)
{
	if (Save.bUnlockAll != bEnabled)
	{
		Save.bUnlockAll = bEnabled;
		SaveProgress();
	}
}

void UCareerSubsystem::ResetProgress()
{
	FCareerSave Fresh;
	Fresh.Version = FCareerSave::CurrentVersion;
	Fresh.bUnlockAll = Save.bUnlockAll;
	Fresh.bGrandfathered = Save.bGrandfathered;
	Fresh.bMagsTips = Save.bMagsTips;
	Save = Fresh;
	SaveProgress();
}

bool UCareerSubsystem::IsGoalBanked(FName GoalId) const
{
	return CareerRules::IsGoalBanked(Save, GoalId, CareerCatalog::Get());
}

int32 UCareerSubsystem::GetGoalsBanked(FName StopId) const
{
	return CareerRules::GoalsBanked(Save, StopId, CareerCatalog::Get());
}

bool UCareerSubsystem::IsStopOpen(FName StopId) const
{
	return CareerRules::IsStopOpen(Save, StopId, CareerCatalog::Get());
}

bool UCareerSubsystem::IsChallengeOpen(FName StopId) const
{
	return CareerRules::IsChallengeOpen(Save, StopId, CareerCatalog::Get());
}

FName UCareerSubsystem::GetContinueStop() const
{
	return CareerRules::ContinueStop(Save, CareerCatalog::Get());
}

int32 UCareerSubsystem::GetTipsPassed() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULessonSubsystem* Lessons = GameInstance ? GameInstance->GetSubsystem<ULessonSubsystem>() : nullptr;
	return Lessons ? CareerRules::TipsPassed(Lessons->GetProgress()) : 0;
}

int32 UCareerSubsystem::GetFollowers() const
{
	return CareerRules::Followers(Save, CareerCatalog::Get(), GetTipsPassed());
}

FName UCareerSubsystem::GetTierId() const
{
	const FCareerTier* Tier = CareerRules::TierFor(GetFollowers(), CareerCatalog::Get());
	return Tier ? Tier->Id : NAME_None;
}

float UCareerSubsystem::GetCompletion() const
{
	return CareerRules::Completion(Save, CareerCatalog::Get());
}

bool UCareerSubsystem::IsKiteModelUnlocked(EKiteModel Model) const
{
	return CareerRules::IsKiteModelUnlocked(Save, Model, CareerCatalog::Get());
}

bool UCareerSubsystem::IsKiteSizeUnlocked(float SizeM2) const
{
	return CareerRules::IsKiteSizeUnlocked(Save, SizeM2, CareerCatalog::Get());
}

bool UCareerSubsystem::IsBoardUnlocked(EBoardSize Board) const
{
	return CareerRules::IsBoardUnlocked(Save, Board, CareerCatalog::Get());
}

bool UCareerSubsystem::IsRiderUnlocked(ERiderCharacter Rider) const
{
	return CareerRules::IsRiderUnlocked(Save, Rider, CareerCatalog::Get());
}

bool UCareerSubsystem::IsFreeRideMapUnlocked(FName Map) const
{
	return CareerRules::IsFreeRideMapUnlocked(Save, Map, CareerCatalog::Get());
}

FCareerWindRange UCareerSubsystem::GetWindRange() const
{
	return CareerRules::WindRange(Save, CareerCatalog::Get());
}

void UCareerSubsystem::LoadFromSaveGame(const UKiteSurfSaveGame& SaveGame)
{
	Save = SaveGame.Career;
	Save.Sanitize();
}

void UCareerSubsystem::WriteToSaveGame(UKiteSurfSaveGame& SaveGame) const
{
	SaveGame.Career = Save;
	SaveGame.Career.Version = FCareerSave::CurrentVersion;
}

void UCareerSubsystem::SaveProgress()
{
	if (!bWriteToDisk)
	{
		return;
	}
	if (UKiteSurfGameInstance* GameInstance = Cast<UKiteSurfGameInstance>(GetGameInstance()))
	{
		GameInstance->SaveSettingsToDisk();
	}
}
