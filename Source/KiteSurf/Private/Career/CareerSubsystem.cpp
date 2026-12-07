#include "Career/CareerSubsystem.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerSessionDirector.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "KiteRiderPawn.h"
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
	const FCareerData& Data = CareerCatalog::Get();
	const FName TierBefore = GetTierId();
	if (!CareerRules::BankGoal(Save, GoalId, Data))
	{
		if (!Data.FindGoal(GoalId))
		{
			UE_LOG(LogKiteCareer, Warning, TEXT("BankGoal: no goal %s in the catalogue; ignored"), *GoalId.ToString());
		}
		return false;
	}
	UE_LOG(LogKiteCareer, Log, TEXT("Goal banked: %s (%d followers)"), *GoalId.ToString(), GetFollowers());
	// What the cast has to say about it (CR5); the queue keeps two and plays them on the water.
	const FCareerStopDef* Stop = nullptr;
	if (const FCareerGoal* Goal = Data.FindGoal(GoalId, &Stop))
	{
		const FName StopId = Stop ? Stop->Id : NAME_None;
		if (!Goal->RivalRecord.IsNone())
		{
			OfferCard(ECareerCardTrigger::ClipBeaten, StopId);
		}
		const FName TierNow = GetTierId();
		if (TierNow != TierBefore)
		{
			OfferCard(ECareerCardTrigger::Tier, TierNow);
		}
		if (Stop && CareerRules::GoalsBanked(Save, StopId, Data) == Data.GoalsToOpenNext)
		{
			// The stop this one opens: the next on the road that can be played.
			const int32 At = Data.Stops.IndexOfByPredicate([StopId](const FCareerStopDef& S) { return S.Id == StopId; });
			for (int32 I = At + 1; At != INDEX_NONE && I < Data.Stops.Num(); ++I)
			{
				if (Data.Stops[I].IsPlayable())
				{
					OfferCard(ECareerCardTrigger::RoadOpen, Data.Stops[I].Id);
					break;
				}
			}
		}
		OfferCard(CareerCards::GoalTrigger(Goal->Tier), StopId);
	}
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
	const FCareerStopRecord* Before = Save.FindStop(StopId);
	const bool bStampBefore = Before && Before->bStamp;
	const bool bRivalBefore = Before && Before->bRivalBeaten;
	const bool bRematchBefore = Before && Before->bRematchBeaten;
	const bool bChanged = CareerRules::RecordChallenge(Save, StopId, Value, CareerCatalog::Get());
	if (bChanged)
	{
		UE_LOG(LogKiteCareer, Log, TEXT("Challenge at %s: %.2f"), *StopId.ToString(), Value);
		if (const FCareerStopRecord* After = Save.FindStop(StopId))
		{
			if (After->bStamp && !bStampBefore)
			{
				OfferCard(ECareerCardTrigger::Stamp, StopId);
			}
			if (After->bRivalBeaten && !bRivalBefore)
			{
				OfferCard(ECareerCardTrigger::RecordBeaten, StopId);
			}
			if (After->bRematchBeaten && !bRematchBefore)
			{
				OfferCard(ECareerCardTrigger::RematchBeaten, StopId);
			}
		}
		SaveProgress();
	}
	return bChanged;
}

bool UCareerSubsystem::OfferCard(ECareerCardTrigger Trigger, FName Context)
{
	const FCareerCard* Card = CareerCards::NextCard(Trigger, Context, Save.SeenCards);
	return Card && CardQueue.Enqueue(Card->Id, Save.SeenCards);
}

bool UCareerSubsystem::QueueCard(FName CardId)
{
	return CareerCards::FindCard(CardId) && CardQueue.Enqueue(CardId, Save.SeenCards);
}

bool UCareerSubsystem::QueueCardAgain(FName CardId)
{
	return CareerCards::FindCard(CardId) && CardQueue.Enqueue(CardId, TConstArrayView<FName>());
}

bool UCareerSubsystem::MarkCardSeen(FName CardId)
{
	if (Save.SeenCards.Contains(CardId) || !CareerCards::FindCard(CardId))
	{
		return false;
	}
	Save.SeenCards.Add(CardId);
	SaveProgress();
	return true;
}

const FCareerCard* UCareerSubsystem::TickCards(float DeltaSeconds, bool bCanShow)
{
	const FName Shown = CardQueue.Tick(DeltaSeconds, bCanShow);
	if (!Shown.IsNone() && MarkCardSeen(Shown))
	{
		if (const FCareerCard* Card = CareerCards::FindCard(Shown))
		{
			UE_LOG(LogKiteCareer, Log, TEXT("Card %s: %s"), *Shown.ToString(), *CareerCards::OneLine(*Card));
		}
	}
	return CardQueue.GetShowing().IsNone() ? nullptr : CareerCards::FindCard(CardQueue.GetShowing());
}

const FCareerCard* UCareerSubsystem::TakeResultsCard(FName StopId, int32 GoalsBankedThisRun, bool bNewBest)
{
	// News of the run that had no time on the water first; a welcome or a brief keeps waiting for the next run.
	const FCareerCard* Card = nullptr;
	for (const FName Waiting : CardQueue.GetWaiting())
	{
		const FCareerCard* Candidate = CareerCards::FindCard(Waiting);
		if (Candidate && CareerCards::SuitsResults(Candidate->Trigger))
		{
			Card = Candidate;
			break;
		}
	}
	if (Card)
	{
		CardQueue.RemoveWaiting(Card->Id);
	}
	if (!Card)
	{
		Card = CareerCards::NextCard(CareerCards::ResultTrigger(GoalsBankedThisRun, bNewBest), StopId, Save.SeenCards);
	}
	if (Card)
	{
		MarkCardSeen(Card->Id);
		UE_LOG(LogKiteCareer, Log, TEXT("Results line %s: %s"), *Card->Id.ToString(), *CareerCards::OneLine(*Card));
	}
	return Card;
}

void UCareerSubsystem::NotifySessionStarted(FName StopId, FName SessionId)
{
	if (Save.SeenCards.Num() == 0)
	{
		OfferCard(ECareerCardTrigger::SeasonStart);
	}
	OfferCard(ECareerCardTrigger::StopArrive, StopId);
	OfferCard(ECareerCardTrigger::SessionStart, SessionId);
}

void UCareerSubsystem::NotifyCrash(FName StopId)
{
	// A crash's line only when nothing else waits: it is the least of the things to say.
	if (CardQueue.GetWaiting().Num() == 0 && CardQueue.GetShowing().IsNone())
	{
		OfferCard(ECareerCardTrigger::Crash, StopId);
	}
}

const FCareerPostcard* UCareerSubsystem::GetArrivalPostcard() const
{
	return CareerCards::NextPostcard(Save, CareerCatalog::Get());
}

bool UCareerSubsystem::MarkPostcardSeen(FName PostcardId)
{
	if (Save.SeenPostcards.Contains(PostcardId) || !CareerCards::FindPostcard(PostcardId))
	{
		return false;
	}
	Save.SeenPostcards.Add(PostcardId);
	SaveProgress();
	return true;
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
	CardQueue.Reset();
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
	CardQueue.Reset();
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

// --- Starting a session (CR2) ---

const FCareerStopDef* UCareerSubsystem::FindStopByText(const FString& Text)
{
	const FCareerData& Data = CareerCatalog::Get();
	for (const FCareerStopDef& Stop : Data.Stops)
	{
		if (Stop.Id.ToString().Equals(Text, ESearchCase::IgnoreCase))
		{
			return &Stop;
		}
	}
	const int32 Number = Text.IsNumeric() ? FCString::Atoi(*Text) : 0;
	return Data.Stops.IsValidIndex(Number - 1) ? &Data.Stops[Number - 1] : nullptr;
}

const FCareerSessionDef* UCareerSubsystem::FindSessionByText(const FCareerStopDef& Stop, const FString& Text)
{
	for (const FCareerSessionDef& Session : Stop.Sessions)
	{
		if (Session.Id.ToString().Equals(Text, ESearchCase::IgnoreCase))
		{
			return &Session;
		}
	}
	const int32 Number = Text.IsNumeric() ? FCString::Atoi(*Text) : 0;
	return Stop.Sessions.IsValidIndex(Number - 1) ? &Stop.Sessions[Number - 1] : nullptr;
}

void UCareerSubsystem::OpenMap()
{
	LeaveForMap(nullptr);
}

void UCareerSubsystem::LeaveForMap(UWorld* World)
{
	if (!World)
	{
		const UGameInstance* GameInstance = GetGameInstance();
		World = GameInstance ? GameInstance->GetWorld() : nullptr;
	}
	if (!World)
	{
		return;
	}
	ClearPendingSession();
	ACareerSessionDirector::EndAllInWorld(World);
	// The map is a screen of the main menu's level: the menu opens it when it comes up.
	bMapRequested = true;
	UE_LOG(LogKiteCareer, Display, TEXT("Career: MAP"));
	if (bTravelEnabled && World->IsGameWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		UGameplayStatics::OpenLevel(World, FName(TEXT("L_MainMenu")));
	}
}

bool UCareerSubsystem::ResolveSession(FName StopId, FName SessionId, const FCareerStopDef*& OutStop, FCareerSessionDef& OutSession)
{
	const FCareerData& Data = CareerCatalog::Get();
	const FCareerStopDef* Stop = nullptr;
	if (const FCareerSessionDef* Session = Data.FindSession(SessionId, &Stop))
	{
		if (Stop && Stop->Id == StopId && Session->Goals.Num() > 0)
		{
			OutStop = Stop;
			OutSession = *Session;
			return true;
		}
		return false;
	}
	// A stop's signature challenge, run as a session of its own (CR9).
	Stop = Data.FindStop(StopId);
	if (Stop && SessionId == CareerCatalog::ChallengeSessionId(*Stop) && CareerCatalog::ChallengeSession(*Stop, OutSession))
	{
		OutStop = Stop;
		return true;
	}
	return false;
}

bool UCareerSubsystem::CanStartChallenge(FName StopId) const
{
	const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(StopId);
	return Stop && Stop->IsPlayable() && CareerCatalog::CanRunChallenge(*Stop) && IsChallengeOpen(StopId);
}

bool UCareerSubsystem::StartChallenge(FName StopId, bool bIgnoreLocks)
{
	const FCareerStopDef* Stop = CareerCatalog::Get().FindStop(StopId);
	if (!Stop || !CareerCatalog::CanRunChallenge(*Stop))
	{
		UE_LOG(LogKiteCareer, Log, TEXT("StartChallenge: %s has no challenge the director runs"), *StopId.ToString());
		return false;
	}
	if (!bIgnoreLocks && !CanStartChallenge(StopId))
	{
		UE_LOG(LogKiteCareer, Log, TEXT("StartChallenge: the challenge at %s is not open"), *StopId.ToString());
		return false;
	}
	return StartSession(StopId, CareerCatalog::ChallengeSessionId(*Stop), true);
}

bool UCareerSubsystem::StartSession(FName StopId, FName SessionId, bool bIgnoreLocks)
{
	const FCareerStopDef* Stop = nullptr;
	FCareerSessionDef Resolved;
	if (!ResolveSession(StopId, SessionId, Stop, Resolved))
	{
		UE_LOG(LogKiteCareer, Log, TEXT("StartSession: no session %s at %s in the catalogue"), *SessionId.ToString(), *StopId.ToString());
		return false;
	}
	if (!bIgnoreLocks && !IsStopOpen(StopId))
	{
		UE_LOG(LogKiteCareer, Log, TEXT("StartSession: %s is not open"), *StopId.ToString());
		return false;
	}
	PendingStopId = StopId;
	PendingSessionId = SessionId;
	// One mode at a time: a lesson waiting for the same rider would start on top of the session.
	if (ULessonSubsystem* Lessons = GetGameInstance() ? GetGameInstance()->GetSubsystem<ULessonSubsystem>() : nullptr)
	{
		Lessons->ClearPendingLesson();
	}

	UGameInstance* GameInstance = GetGameInstance();
	UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld())
	{
		UE_LOG(LogKiteCareer, Log, TEXT("StartSession: %s is pending (no game world yet)"), *SessionId.ToString());
		return true;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	APawn* Rider = PC ? Cast<AKiteRiderPawn>(PC->GetPawn()) : nullptr;
	const bool bOnStopMap = UGameplayStatics::GetCurrentLevelName(World, true).Equals(Stop->Map.ToString(), ESearchCase::IgnoreCase);
	const bool bCanTravel = bTravelEnabled && Stop->bMapExists;
	if (Rider && (bOnStopMap || !bCanTravel))
	{
		// Already riding there (or there is nowhere else to go): run it here and now.
		UE_LOG(LogKiteCareer, Log, TEXT("StartSession: %s starts in the ride in %s"), *SessionId.ToString(), *World->GetMapName());
		StartPendingSession(Rider);
		return true;
	}
	if (!bCanTravel)
	{
		UE_LOG(LogKiteCareer, Log, TEXT("StartSession: %s is pending (%s)"), *SessionId.ToString(), bTravelEnabled ? TEXT("the stop's map does not exist yet") : TEXT("travel off"));
		return true;
	}
	UE_LOG(LogKiteCareer, Log, TEXT("StartSession: %s is pending; opening %s"), *SessionId.ToString(), *Stop->Map.ToString());
	UGameplayStatics::OpenLevel(World, Stop->Map);
	return true;
}

ACareerSessionDirector* UCareerSubsystem::StartPendingSession(APawn* Rider)
{
	const FCareerStopDef* Stop = nullptr;
	FCareerSessionDef Session;
	if (!Rider || !ResolveSession(PendingStopId, PendingSessionId, Stop, Session))
	{
		return nullptr;
	}
	ClearPendingSession();
	return ACareerSessionDirector::StartInWorld(Rider->GetWorld(), *Stop, Session, Rider, this);
}

// Named, not anonymous, so a unity build cannot merge these with another file's.
namespace CareerConsole
{
	/** The career subsystem of the world being played (ride or menu). */
	UCareerSubsystem* FindPlayedCareer(UWorld* Preferred)
	{
		if (Preferred && Preferred->IsGameWorld() && Preferred->GetGameInstance())
		{
			if (UCareerSubsystem* Career = Preferred->GetGameInstance()->GetSubsystem<UCareerSubsystem>())
			{
				return Career;
			}
		}
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				const UWorld* World = Context.World();
				if (World && World->IsGameWorld() && World->GetGameInstance())
				{
					if (UCareerSubsystem* Career = World->GetGameInstance()->GetSubsystem<UCareerSubsystem>())
					{
						return Career;
					}
				}
			}
		}
		return nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs CareerCommand(
		TEXT("kitesurf.Career"),
		TEXT("Starts a career session (UCareerSubsystem::StartSession): in the ride if it is on the stop's map, else it opens the stop's map. 'force' skips the road's locks. 'retry' restarts the session on the water, 'exit' leaves it for the free ride, 'status' logs its phase, battery and status line. Usage: kitesurf.Career <stop id or number, e.g. MirrorLagoon> <session id or 1..3 | challenge> [force] | kitesurf.Career retry | exit | status"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UCareerSubsystem* Career = FindPlayedCareer(World);
			if (!Career || !Args.IsValidIndex(0))
			{
				UE_LOG(LogKiteCareer, Warning, TEXT("%s"), Career ? TEXT("Usage: kitesurf.Career <stop> <session> [force] | retry | exit | status | battery <s> | map | card <id>") : TEXT("kitesurf.Career: no game running"));
				return;
			}
			const FString Verb = Args[0].ToLower();
			if (Verb == TEXT("card"))
			{
				// A card by id, seen or not, to look at it on the water: kitesurf.Career card Arrive.MirrorLagoon.Coco
				const FName CardId(Args.IsValidIndex(1) ? *Args[1] : TEXT(""));
				const bool bQueued = Career->QueueCardAgain(CardId);
				UE_LOG(LogKiteCareer, Display, TEXT("kitesurf.Career card %s: %s"), *CardId.ToString(), bQueued ? TEXT("queued") : TEXT("no such card, or the queue is full"));
				return;
			}
			if (Verb == TEXT("retry") || Verb == TEXT("exit") || Verb == TEXT("status") || Verb == TEXT("battery") || Verb == TEXT("map"))
			{
				ACareerSessionDirector* Director = ACareerSessionDirector::FindInWorld(Career->GetGameInstance() ? Career->GetGameInstance()->GetWorld() : nullptr);
				if (!Director)
				{
					UE_LOG(LogKiteCareer, Warning, TEXT("kitesurf.Career %s: no session on the water"), *Verb);
				}
				else if (Verb == TEXT("status"))
				{
					UE_LOG(LogKiteCareer, Display, TEXT("kitesurf.Career status: %s, %.2f s of battery left, '%s'"), *UEnum::GetValueAsString(Director->GetPhase()),
						Director->GetBatterySecondsLeft(), *Director->GetStatusLine());
				}
				else if (Verb == TEXT("retry"))
				{
					Director->Retry();
				}
				else if (Verb == TEXT("battery"))
				{
					// A short battery, to look at the results card.
					Director->RestartWithBattery(Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 20.0f);
				}
				else if (Verb == TEXT("map"))
				{
					Career->OpenMap();
				}
				else
				{
					Director->ExitToFreeRide();
				}
				return;
			}
			const FCareerStopDef* Stop = UCareerSubsystem::FindStopByText(Args[0]);
			if (Stop && Args.IsValidIndex(1) && Args[1].Equals(TEXT("challenge"), ESearchCase::IgnoreCase))
			{
				const bool bForceChallenge = Args.IsValidIndex(2) && Args[2].Equals(TEXT("force"), ESearchCase::IgnoreCase);
				const bool bStartedChallenge = Career->StartChallenge(Stop->Id, bForceChallenge);
				UE_LOG(LogKiteCareer, Display, TEXT("kitesurf.Career %s challenge%s: %s"), *Stop->Id.ToString(), bForceChallenge ? TEXT(" force") : TEXT(""),
					bStartedChallenge ? TEXT("started") : TEXT("not started (not open, or not a challenge the director runs; 'force' skips the locks)"));
				return;
			}
			const FCareerSessionDef* Session = Stop ? UCareerSubsystem::FindSessionByText(*Stop, Args.IsValidIndex(1) ? Args[1] : FString(TEXT("1"))) : nullptr;
			if (!Stop || !Session)
			{
				UE_LOG(LogKiteCareer, Warning, TEXT("kitesurf.Career: no %s in the catalogue"), Stop ? TEXT("such session at that stop") : TEXT("such stop"));
				return;
			}
			const bool bForce = Args.IsValidIndex(2) && Args[2].Equals(TEXT("force"), ESearchCase::IgnoreCase);
			const bool bStarted = Career->StartSession(Stop->Id, Session->Id, bForce);
			UE_LOG(LogKiteCareer, Display, TEXT("kitesurf.Career %s %s%s: %s"), *Stop->Id.ToString(), *Session->Id.ToString(), bForce ? TEXT(" force") : TEXT(""),
				bStarted ? TEXT("started") : TEXT("not started (the stop is not open; 'force' skips the locks)"));
		}));
}
