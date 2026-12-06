#include "Audio/MusicPlaylistComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"
#include "Sound/SoundBase.h"

FString KiteSurfMusic::MenuTrackPath()
{
	return TEXT("/Game/Audio/MU_Menu");
}

TArray<FString> KiteSurfMusic::RideTrackPaths()
{
	TArray<FString> Paths;
	for (int32 Index = 1; Index <= RideTrackCount; ++Index)
	{
		Paths.Add(FString::Printf(TEXT("/Game/Audio/MU_Ride%d"), Index));
	}
	return Paths;
}

void FMusicPlaylist::Start(const TArray<float>& InDurations, float InCrossFadeSeconds, int32 Seed)
{
	Durations = InDurations;
	Random.Initialize(Seed);
	Round.Reset();
	Outgoing = INDEX_NONE;
	Position = 0.0f;
	FadeElapsed = 0.0f;
	// A fade never takes more than a quarter of the shortest track, so fades cannot overlap.
	CrossFadeSeconds = FMath::Max(InCrossFadeSeconds, 0.01f);
	for (const float Duration : Durations)
	{
		CrossFadeSeconds = FMath::Min(CrossFadeSeconds, FMath::Max(0.25f * Duration, 0.01f));
	}
	Current = INDEX_NONE;
	Current = Durations.Num() > 0 ? PickNext() : INDEX_NONE;
}

int32 FMusicPlaylist::PickNext()
{
	if (Durations.Num() <= 1)
	{
		return Durations.Num() - 1;
	}
	if (Round.Num() == 0)
	{
		// A new round: every track, shuffled (Fisher-Yates). Tracks are taken from the end.
		for (int32 Index = 0; Index < Durations.Num(); ++Index)
		{
			Round.Add(Index);
		}
		for (int32 Index = Round.Num() - 1; Index > 0; --Index)
		{
			Round.Swap(Index, Random.RandRange(0, Index));
		}
		// It must not open with the track that is playing now.
		if (Round.Last() == Current)
		{
			Round.Swap(Round.Num() - 1, Random.RandRange(0, Round.Num() - 2));
		}
	}
	return Round.Pop();
}

bool FMusicPlaylist::BeginCrossFade()
{
	if (Durations.Num() <= 1 || IsCrossFading())
	{
		return false;
	}
	Outgoing = Current;
	Current = PickNext();
	Position = 0.0f;
	FadeElapsed = 0.0f;
	return true;
}

bool FMusicPlaylist::Skip()
{
	return BeginCrossFade();
}

bool FMusicPlaylist::Advance(float DeltaSeconds)
{
	if (Current == INDEX_NONE || DeltaSeconds <= 0.0f)
	{
		return false;
	}
	Position += DeltaSeconds;
	if (IsCrossFading())
	{
		FadeElapsed += DeltaSeconds;
		if (FadeElapsed >= CrossFadeSeconds)
		{
			Outgoing = INDEX_NONE;
		}
	}
	if (Durations.Num() <= 1)
	{
		// One track loops on its own.
		Position = Durations[0] > 0.0f ? FMath::Fmod(Position, Durations[0]) : 0.0f;
		return false;
	}
	// The next track comes in as this one reaches its last few seconds.
	if (!IsCrossFading() && Position >= Durations[Current] - CrossFadeSeconds)
	{
		return BeginCrossFade();
	}
	return false;
}

float FMusicPlaylist::GetCurrentGain() const
{
	if (Current == INDEX_NONE)
	{
		return 0.0f;
	}
	return IsCrossFading() ? FMath::Sin(0.5f * PI * FMath::Clamp(FadeElapsed / CrossFadeSeconds, 0.0f, 1.0f)) : 1.0f;
}

float FMusicPlaylist::GetOutgoingGain() const
{
	return IsCrossFading() ? FMath::Cos(0.5f * PI * FMath::Clamp(FadeElapsed / CrossFadeSeconds, 0.0f, 1.0f)) : 0.0f;
}

UMusicPlaylistComponent::UMusicPlaylistComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// Music plays through a pause, so the playlist has to keep time through one too.
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

void UMusicPlaylistComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Real time, not the world's: slow motion and hit-stop do not slow the music down.
	AdvancePlaylist(static_cast<float>(FApp::GetDeltaTime()));
}

void UMusicPlaylistComponent::EnsureDecks()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (Decks[Index])
		{
			continue;
		}
		UAudioComponent* Deck = NewObject<UAudioComponent>(Owner, *FString::Printf(TEXT("%s_Deck%d"), *GetName(), Index));
		Deck->bAutoActivate = false;
		Deck->bAllowSpatialization = false;
		Deck->bIsUISound = true; // plays through a pause
		Deck->bAutoDestroy = false;
		Deck->VolumeMultiplier = 0.0f;
		if (Owner->GetRootComponent())
		{
			Deck->SetupAttachment(Owner->GetRootComponent());
		}
		if (Owner->GetWorld())
		{
			Deck->RegisterComponent();
		}
		Decks[Index] = Deck;
	}
}

void UMusicPlaylistComponent::Play(int32 Seed)
{
	Stop();
	Tracks.RemoveAll([](const TObjectPtr<USoundBase>& Track) { return Track == nullptr; });
	if (Tracks.Num() == 0)
	{
		return;
	}
	TArray<float> Durations;
	for (const USoundBase* Track : Tracks)
	{
		Durations.Add(Track->GetDuration());
	}
	Playlist.Start(Durations, CrossFadeSeconds, Seed != 0 ? Seed : static_cast<int32>(FPlatformTime::Cycles()));
	EnsureDecks();
	CurrentDeck = 0;
	bPlaying = true;
	StartCurrentTrackOnDeck(CurrentDeck);
	ApplyMix();
}

void UMusicPlaylistComponent::Stop()
{
	bPlaying = false;
	for (UAudioComponent* Deck : Decks)
	{
		if (Deck)
		{
			Deck->Stop();
		}
	}
}

void UMusicPlaylistComponent::StartCurrentTrackOnDeck(int32 DeckIndex)
{
	if (UAudioComponent* Deck = Decks[DeckIndex])
	{
		Deck->Stop();
		Deck->SetSound(GetCurrentTrack());
		Deck->Play();
	}
}

void UMusicPlaylistComponent::AdvancePlaylist(float DeltaSeconds)
{
	if (!bPlaying)
	{
		return;
	}
	const bool bWasFading = Playlist.IsCrossFading();
	if (Playlist.Advance(DeltaSeconds))
	{
		CurrentDeck = 1 - CurrentDeck;
		StartCurrentTrackOnDeck(CurrentDeck);
	}
	else if (bWasFading && !Playlist.IsCrossFading())
	{
		if (UAudioComponent* Faded = Decks[1 - CurrentDeck])
		{
			Faded->Stop();
		}
	}
	ApplyMix();
}

void UMusicPlaylistComponent::SkipTrack()
{
	if (bPlaying && Playlist.Skip())
	{
		CurrentDeck = 1 - CurrentDeck;
		StartCurrentTrackOnDeck(CurrentDeck);
		ApplyMix();
	}
}

void UMusicPlaylistComponent::SetVolume(float InVolume)
{
	Volume = FMath::Clamp(InVolume, 0.0f, 1.0f);
	ApplyMix();
}

void UMusicPlaylistComponent::SetAirAmount(float InAirAmount)
{
	AirAmount = FMath::Clamp(InAirAmount, 0.0f, 1.0f);
	ApplyMix();
}

float UMusicPlaylistComponent::AirGain(float InAirAmount)
{
	return FMath::Lerp(WaterGain, 1.0f, FMath::Clamp(InAirAmount, 0.0f, 1.0f));
}

float UMusicPlaylistComponent::AirLowPassHz(float InAirAmount)
{
	// Evenly in octaves, which is how a filter sweep is heard.
	return WaterLowPassHz * FMath::Pow(OpenLowPassHz / WaterLowPassHz, FMath::Clamp(InAirAmount, 0.0f, 1.0f));
}

float UMusicPlaylistComponent::GetCurrentTrackLevel() const
{
	return bPlaying ? BaseLevel * Volume * AirGain(AirAmount) * Playlist.GetCurrentGain() : 0.0f;
}

float UMusicPlaylistComponent::GetOutgoingTrackLevel() const
{
	return bPlaying ? BaseLevel * Volume * AirGain(AirAmount) * Playlist.GetOutgoingGain() : 0.0f;
}

USoundBase* UMusicPlaylistComponent::GetCurrentTrack() const
{
	return Tracks.IsValidIndex(Playlist.GetCurrent()) ? Tracks[Playlist.GetCurrent()].Get() : nullptr;
}

void UMusicPlaylistComponent::ApplyMix()
{
	// The filter stays switched on and is opened to 20 kHz, where it does nothing audible:
	// switching it in and out could click. The setters only reach a sound that is already
	// playing, so the properties are set too, for the next track to start with.
	const float LowPassHz = GetLowPassHz();
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (UAudioComponent* Deck = Decks[Index])
		{
			Deck->SetVolumeMultiplier(Index == CurrentDeck ? GetCurrentTrackLevel() : GetOutgoingTrackLevel());
			Deck->bEnableLowPassFilter = true;
			Deck->LowPassFilterFrequency = LowPassHz;
			Deck->SetLowPassFilterEnabled(true);
			Deck->SetLowPassFilterFrequency(LowPassHz);
		}
	}
}
