#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MusicPlaylistComponent.generated.h"

class UAudioComponent;
class USoundBase;

/** Where the game's music lives: recorded tracks imported by scripts/editor/import_music.py (art/music/LICENSES.md). */
namespace KiteSurfMusic
{
	/** How many ride tracks there are: /Game/Audio/MU_Ride1 .. MU_Ride<N>. */
	inline constexpr int32 RideTrackCount = 4;

	/** The calm track the menus loop. */
	KITESURF_API FString MenuTrackPath();

	/** The tracks the ride shuffles through. The menu track is not one of them. */
	KITESURF_API TArray<FString> RideTrackPaths();
}

/**
 * Which track is playing, which one is fading out under it, and what comes next. Plain data and
 * arithmetic, so the shuffle and the cross-fade can be tested without an audio device.
 *
 * The tracks are played in shuffled rounds: every track once per round, and a new round never
 * opens with the track that closed the last one, so no track is heard twice in a row. A playlist
 * of one track has nothing to fade to: its sound wave loops.
 */
struct KITESURF_API FMusicPlaylist
{
	/** Sets the track lengths in seconds and starts on a random track. */
	void Start(const TArray<float>& InDurations, float InCrossFadeSeconds, int32 Seed);

	/** Moves time on. Returns true when a new track started on this step (a cross-fade began). */
	bool Advance(float DeltaSeconds);

	/** Starts the cross-fade to the next track now. Does nothing mid-fade or with one track. */
	bool Skip();

	int32 Num() const { return Durations.Num(); }
	int32 GetCurrent() const { return Current; }
	/** The track fading out, or INDEX_NONE when there is no cross-fade. */
	int32 GetOutgoing() const { return Outgoing; }
	bool IsCrossFading() const { return Outgoing != INDEX_NONE; }
	float GetPosition() const { return Position; }
	float GetCrossFadeSeconds() const { return CrossFadeSeconds; }

	/** Equal-power gains, so the level stays even through the fade: 1 and 0 outside one. */
	float GetCurrentGain() const;
	float GetOutgoingGain() const;

private:
	int32 PickNext();
	bool BeginCrossFade();

	TArray<float> Durations;
	TArray<int32> Round;
	FRandomStream Random;
	float CrossFadeSeconds = 3.0f;
	int32 Current = INDEX_NONE;
	int32 Outgoing = INDEX_NONE;
	float Position = 0.0f;
	float FadeElapsed = 0.0f;
};

/**
 * Plays a list of music tracks: one looping (the menus), or several shuffled with soft cross-fades
 * (the ride). Two audio components take turns so that one track can fade in over the other.
 *
 * Found music has no in-step second layer, so being in the air is an effect on whatever is
 * playing (SetAirAmount): on the water the music sits a little back behind a low-pass filter, and
 * in the air the filter opens and the level swells.
 *
 * The playlist runs on real time and ticks through a pause, as the music itself does.
 */
UCLASS(ClassGroup = (Audio), meta = (BlueprintSpawnableComponent))
class KITESURF_API UMusicPlaylistComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMusicPlaylistComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The tracks to play. One track loops; several are shuffled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TArray<TObjectPtr<USoundBase>> Tracks;

	/** How long one track takes to fade into the next. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "0.1", Units = "s"))
	float CrossFadeSeconds = 3.0f;

	/** Level of the music at full music volume, in the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseLevel = 0.85f;

	/** Starts the playlist on a random track. Seed 0 picks a different order every time. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void Play(int32 Seed = 0);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void Stop();

	/** Music volume setting, 0..1. Heard at once. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void SetVolume(float InVolume);

	/** 0 on the water, 1 in the air: opens the filter and lifts the level. Heard at once. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void SetAirAmount(float InAirAmount);

	/** Moves the playlist on by real seconds: the tick calls this, and so do tests. */
	void AdvancePlaylist(float DeltaSeconds);

	/** Cross-fades to the next track now. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void SkipTrack();

	/** The air effect: how much of the level and what filter cut-off for an air amount of 0..1. */
	static float AirGain(float AirAmount);
	static float AirLowPassHz(float AirAmount);

	/** On the water the music is this much quieter and filtered above this frequency. */
	static constexpr float WaterGain = 0.8f;
	static constexpr float WaterLowPassHz = 5000.0f;
	static constexpr float OpenLowPassHz = 20000.0f;

	const FMusicPlaylist& GetPlaylist() const { return Playlist; }
	bool IsPlaying() const { return bPlaying; }
	float GetVolume() const { return Volume; }
	float GetAirAmount() const { return AirAmount; }
	/** What the listener gets from the current track and from the one fading out: level and filter. */
	float GetCurrentTrackLevel() const;
	float GetOutgoingTrackLevel() const;
	float GetLowPassHz() const { return AirLowPassHz(AirAmount); }
	USoundBase* GetCurrentTrack() const;
	/** The audio component playing the current track, and the one fading out (or idle). */
	UAudioComponent* GetCurrentDeck() const { return Decks[CurrentDeck].Get(); }
	UAudioComponent* GetOtherDeck() const { return Decks[1 - CurrentDeck].Get(); }

private:
	void EnsureDecks();
	void StartCurrentTrackOnDeck(int32 DeckIndex);
	void ApplyMix();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Decks[2];

	FMusicPlaylist Playlist;
	int32 CurrentDeck = 0;
	bool bPlaying = false;
	float Volume = 0.6f;
	float AirAmount = 1.0f;
};
