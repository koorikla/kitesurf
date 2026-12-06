#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Audio/MusicPlaylistComponent.h"
#include "BoardMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "KiteRiderPawn.h"
#include "Sound/SoundWave.h"
#include "UI/KiteSurfMainMenuGameMode.h"

#if WITH_DEV_AUTOMATION_TESTS

// The shuffle: every track once a round, and never the same track twice in a row.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAudioMusicPlaylistShuffle, "KiteSurf.Audio.MusicPlaylistShuffle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfAudioMusicPlaylistShuffle::RunTest(const FString& Parameters)
{
	const TArray<float> Durations = { 100.0f, 120.0f, 90.0f, 150.0f };
	TSet<int32> FirstTracks;
	bool bRepeated = false;
	bool bRoundsComplete = true;
	for (int32 Seed = 1; Seed <= 50; ++Seed)
	{
		FMusicPlaylist Playlist;
		Playlist.Start(Durations, 3.0f, Seed);
		FirstTracks.Add(Playlist.GetCurrent());
		TArray<int32> Played = { Playlist.GetCurrent() };
		for (int32 Track = 1; Track < 40; ++Track)
		{
			// Skip while a fade is running is refused, so let each fade finish first.
			Playlist.Advance(5.0f);
			const int32 Before = Playlist.GetCurrent();
			if (!Playlist.Skip())
			{
				AddError(TEXT("A playlist of four tracks refused to move on"));
				return false;
			}
			bRepeated |= Playlist.GetCurrent() == Before;
			Played.Add(Playlist.GetCurrent());
		}
		// Every round of four plays each track exactly once.
		for (int32 RoundStart = 0; RoundStart + 4 <= Played.Num(); RoundStart += 4)
		{
			TSet<int32> Round;
			for (int32 Index = 0; Index < 4; ++Index)
			{
				Round.Add(Played[RoundStart + Index]);
			}
			bRoundsComplete &= Round.Num() == 4;
		}
	}
	TestFalse(TEXT("No track is played twice in a row, across round boundaries too"), bRepeated);
	TestTrue(TEXT("Every round plays every track once"), bRoundsComplete);
	TestEqual(TEXT("Over fifty seeds the playlist has opened on every track"), FirstTracks.Num(), 4);

	FMusicPlaylist Two;
	Two.Start({ 60.0f, 60.0f }, 3.0f, 3);
	bool bAlternates = true;
	for (int32 Track = 0; Track < 10; ++Track)
	{
		const int32 Before = Two.GetCurrent();
		Two.Advance(5.0f);
		Two.Skip();
		bAlternates &= Two.GetCurrent() != Before;
	}
	TestTrue(TEXT("Two tracks take turns"), bAlternates);

	FMusicPlaylist Empty;
	Empty.Start({}, 3.0f, 1);
	TestEqual(TEXT("An empty playlist plays nothing"), Empty.GetCurrent(), static_cast<int32>(INDEX_NONE));
	TestFalse(TEXT("and does not fall over when time passes"), Empty.Advance(1.0f));
	return true;
}

// The cross-fade: the next track comes in under the end of this one, at an even level.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAudioMusicPlaylistCrossFade, "KiteSurf.Audio.MusicPlaylistCrossFade", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfAudioMusicPlaylistCrossFade::RunTest(const FString& Parameters)
{
	FMusicPlaylist Playlist;
	Playlist.Start({ 60.0f, 60.0f, 60.0f }, 4.0f, 11);
	const int32 First = Playlist.GetCurrent();
	TestEqual(TEXT("A track starts at full level"), Playlist.GetCurrentGain(), 1.0f);
	TestEqual(TEXT("with nothing under it"), Playlist.GetOutgoingGain(), 0.0f);

	bool bStartedEarly = false;
	for (int32 Step = 0; Step < 55 * 10; ++Step)
	{
		bStartedEarly |= Playlist.Advance(0.1f);
	}
	TestFalse(TEXT("55 seconds into a minute-long track nothing has changed"), bStartedEarly || Playlist.IsCrossFading() || Playlist.GetCurrent() != First);

	bool bStarted = false;
	for (int32 Step = 0; Step < 15 && !bStarted; ++Step)
	{
		bStarted = Playlist.Advance(0.1f);
	}
	TestTrue(TEXT("Four seconds from its end the next track starts"), bStarted && Playlist.IsCrossFading());
	TestEqual(TEXT("The first track is the one fading out"), Playlist.GetOutgoing(), First);
	TestTrue(TEXT("and the new one is a different track, from its beginning"), Playlist.GetCurrent() != First && Playlist.GetPosition() < 0.2f);
	TestTrue(TEXT("The new track starts from silence"), Playlist.GetCurrentGain() < 0.05f && Playlist.GetOutgoingGain() > 0.95f);

	Playlist.Advance(2.0f);
	const float In = Playlist.GetCurrentGain();
	const float Out = Playlist.GetOutgoingGain();
	TestTrue(FString::Printf(TEXT("Half way both are heard (%.2f in, %.2f out)"), In, Out), In > 0.6f && Out > 0.6f && In < 0.8f && Out < 0.8f);
	TestNearlyEqual(TEXT("at equal power, so the level does not dip"), In * In + Out * Out, 1.0f, 0.01f);

	Playlist.Advance(2.1f);
	TestFalse(TEXT("After four seconds the fade is over"), Playlist.IsCrossFading());
	TestTrue(TEXT("and the new track has the floor"), Playlist.GetCurrentGain() == 1.0f && Playlist.GetOutgoingGain() == 0.0f && Playlist.GetOutgoing() == INDEX_NONE);

	// One track: it loops, and nothing ever fades.
	FMusicPlaylist Single;
	Single.Start({ 30.0f }, 4.0f, 5);
	bool bSingleChanged = false;
	for (int32 Step = 0; Step < 100; ++Step)
	{
		bSingleChanged |= Single.Advance(1.0f) || Single.IsCrossFading() || Single.GetCurrent() != 0 || Single.GetCurrentGain() != 1.0f;
	}
	TestFalse(TEXT("A playlist of one track never cross-fades"), bSingleChanged);
	TestFalse(TEXT("and cannot be skipped"), Single.Skip());

	// A fade is never longer than a quarter of the shortest track.
	FMusicPlaylist Short;
	Short.Start({ 8.0f, 60.0f }, 4.0f, 5);
	TestEqual(TEXT("Short tracks shorten the fade"), Short.GetCrossFadeSeconds(), 2.0f);

	// The component drives two audio components through the same fade.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	UMusicPlaylistComponent* Music = Pawn ? Pawn->GetMusic() : nullptr;
	TestNotNull(TEXT("The pawn has a music playlist"), Music);
	if (Music && Music->Tracks.Num() >= 2)
	{
		Music->SetVolume(1.0f);
		Music->SetAirAmount(1.0f);
		Music->Play(21);
		UAudioComponent* FirstDeck = Music->GetCurrentDeck();
		USoundBase* FirstTrack = Music->GetCurrentTrack();
		TestTrue(TEXT("Playing puts the first track on a component that plays through a pause"), FirstDeck && FirstTrack && FirstDeck->GetSound() == FirstTrack && FirstDeck->bIsUISound && !FirstDeck->bAllowSpatialization);
		TestEqual(TEXT("at the full music level"), Music->GetCurrentTrackLevel(), Music->BaseLevel);

		Music->SkipTrack();
		Music->AdvancePlaylist(0.5f * Music->GetPlaylist().GetCrossFadeSeconds());
		UAudioComponent* SecondDeck = Music->GetCurrentDeck();
		TestTrue(TEXT("The next track comes in on the other component"), SecondDeck && SecondDeck != FirstDeck && Music->GetOtherDeck() == FirstDeck && SecondDeck->GetSound() == Music->GetCurrentTrack() && Music->GetCurrentTrack() != FirstTrack);
		TestTrue(FString::Printf(TEXT("Mid-fade both components are up (%.2f and %.2f)"), SecondDeck ? SecondDeck->VolumeMultiplier : 0.0f, FirstDeck ? FirstDeck->VolumeMultiplier : 0.0f),
			SecondDeck && FirstDeck && SecondDeck->VolumeMultiplier > 0.5f && FirstDeck->VolumeMultiplier > 0.5f && SecondDeck->VolumeMultiplier < Music->BaseLevel && FirstDeck->VolumeMultiplier < Music->BaseLevel);
		Music->AdvancePlaylist(Music->GetPlaylist().GetCrossFadeSeconds());
		TestTrue(TEXT("After the fade the old component is silent and the new one is at full level"), FirstDeck && SecondDeck && FirstDeck->VolumeMultiplier == 0.0f && FMath::IsNearlyEqual(SecondDeck->VolumeMultiplier, Music->BaseLevel, 0.001f));

		// Left alone, the playlist moves on by itself near the end of the track.
		const USoundBase* Before = Music->GetCurrentTrack();
		Music->AdvancePlaylist(Before->GetDuration());
		TestTrue(TEXT("At the end of a track the next one starts by itself"), Music->GetCurrentTrack() != Before && Music->GetCurrentDeck() == FirstDeck);

		Music->Stop();
		TestEqual(TEXT("Stopped, nothing is heard"), Music->GetCurrentTrackLevel(), 0.0f);
	}
	if (World)
	{
		World->DestroyWorld(false);
	}
	return true;
}

// Which music plays where: one calm looping track in the menus, a shuffled set on the water.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAudioMusicPlaylistSelection, "KiteSurf.Audio.MusicPlaylistSelection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfAudioMusicPlaylistSelection::RunTest(const FString& Parameters)
{
	const TArray<FString> RidePaths = KiteSurfMusic::RideTrackPaths();
	TestTrue(FString::Printf(TEXT("The ride has three to five tracks (%d)"), RidePaths.Num()), RidePaths.Num() >= 3 && RidePaths.Num() <= 5);
	TestFalse(TEXT("The menu track is not one of them"), RidePaths.Contains(KiteSurfMusic::MenuTrackPath()));

	const USoundWave* Menu = LoadObject<USoundWave>(nullptr, *KiteSurfMusic::MenuTrackPath());
	TestNotNull(TEXT("The menu track is a sound wave"), Menu);
	if (Menu)
	{
		TestTrue(FString::Printf(TEXT("The menu track is a real piece of music (%.0f s) that loops"), Menu->Duration), Menu->Duration >= 30.0f && Menu->bLooping);
	}
	float TotalSeconds = Menu ? Menu->Duration : 0.0f;
	TArray<const USoundWave*> AllTracks = { Menu };
	for (const FString& Path : RidePaths)
	{
		const USoundWave* Track = LoadObject<USoundWave>(nullptr, *Path);
		TestNotNull(FString::Printf(TEXT("%s is a sound wave"), *Path), Track);
		if (Track)
		{
			TestTrue(FString::Printf(TEXT("%s is at least a minute long (%.0f s) and plays once: the playlist moves on"), *Path, Track->Duration), Track->Duration >= 60.0f && !Track->bLooping);
			TotalSeconds += Track->Duration;
			AllTracks.Add(Track);
		}
	}
	for (const USoundWave* Track : AllTracks)
	{
		if (!Track)
		{
			continue;
		}
		const FString Name = Track->GetName();
		TestEqual(FString::Printf(TEXT("%s is stereo"), *Name), static_cast<int32>(Track->NumChannels), 2);
		TestTrue(FString::Printf(TEXT("%s keeps playing at music volume zero, so it is still there when the volume comes back"), *Name), Track->VirtualizationMode == EVirtualizationMode::PlayWhenSilent);
		// Size on a phone: compressed, not PCM, and streamed rather than held in memory whole.
		TestTrue(FString::Printf(TEXT("%s is compressed for the cooked game (quality %d)"), *Name, Track->GetCompressionQuality()), Track->GetCompressionQuality() <= 50
			&& Track->GetSoundAssetCompressionType() != ESoundAssetCompressionType::PCM && Track->GetSoundAssetCompressionType() != ESoundAssetCompressionType::ADPCM);
	}
	// 25 MB in the cooked game at well under 128 kbit/s is some 26 minutes of music.
	TestTrue(FString::Printf(TEXT("All the music together is short enough for a phone (%.1f min)"), TotalSeconds / 60.0f), TotalSeconds <= 20.0f * 60.0f);

	// The retired synthesised loops are gone.
	TestNull(TEXT("MU_RideBase is retired"), LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/MU_RideBase"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	TestNull(TEXT("MU_RideAir is retired"), LoadObject<USoundWave>(nullptr, TEXT("/Game/Audio/MU_RideAir"), nullptr, LOAD_NoWarn | LOAD_Quiet));

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (World)
	{
		// On the water: the ride tracks, all of them, and not the menu's.
		const AKiteRiderPawn* Pawn = World->SpawnActor<AKiteRiderPawn>();
		const UMusicPlaylistComponent* RideMusic = Pawn ? Pawn->GetMusic() : nullptr;
		TestNotNull(TEXT("The pawn has a music playlist"), RideMusic);
		if (RideMusic)
		{
			TestEqual(TEXT("The ride plays every ride track"), RideMusic->Tracks.Num(), RidePaths.Num());
			bool bAllRide = true;
			for (const USoundBase* Track : RideMusic->Tracks)
			{
				bAllRide &= Track && RidePaths.Contains(Track->GetPackage()->GetName());
			}
			TestTrue(TEXT("and nothing else"), bAllRide);
			TestTrue(TEXT("The playlist keeps time through a pause, as the music plays through one"), RideMusic->PrimaryComponentTick.bTickEvenWhenPaused);
			TestEqual(TEXT("The ride starts on the water, with the music sitting back"), RideMusic->GetAirAmount(), 0.0f);
		}

		// In the menus: the one menu track.
		const AKiteSurfMainMenuGameMode* MenuMode = World->SpawnActor<AKiteSurfMainMenuGameMode>();
		TestTrue(TEXT("The menu game mode has its own music player"), MenuMode && MenuMode->MenuMusic);
		World->DestroyWorld(false);
	}
	return true;
}

// The in-the-air effect: quieter and filtered on the water, open and lifted in the air, and subtle.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAudioMusicPlaylistAirEffect, "KiteSurf.Audio.MusicPlaylistAirEffect", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfAudioMusicPlaylistAirEffect::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("In the air the music is at its full level"), UMusicPlaylistComponent::AirGain(1.0f), 1.0f);
	TestEqual(TEXT("and unfiltered"), UMusicPlaylistComponent::AirLowPassHz(1.0f), UMusicPlaylistComponent::OpenLowPassHz);
	const float WaterDb = 20.0f * FMath::LogX(10.0f, UMusicPlaylistComponent::AirGain(0.0f));
	TestTrue(FString::Printf(TEXT("On the water it is a little quieter, but only a little (%.1f dB)"), WaterDb), WaterDb < -1.0f && WaterDb > -4.0f);
	TestTrue(FString::Printf(TEXT("and the filter takes the top off without muffling it (%.0f Hz)"), UMusicPlaylistComponent::AirLowPassHz(0.0f)),
		UMusicPlaylistComponent::AirLowPassHz(0.0f) >= 3500.0f && UMusicPlaylistComponent::AirLowPassHz(0.0f) <= 8000.0f);
	bool bMonotonic = true;
	for (int32 Step = 1; Step <= 10; ++Step)
	{
		bMonotonic &= UMusicPlaylistComponent::AirGain(0.1f * Step) > UMusicPlaylistComponent::AirGain(0.1f * (Step - 1))
			&& UMusicPlaylistComponent::AirLowPassHz(0.1f * Step) > UMusicPlaylistComponent::AirLowPassHz(0.1f * (Step - 1));
	}
	TestTrue(TEXT("Both open steadily in between"), bMonotonic);
	TestNearlyEqual(TEXT("The filter sweeps evenly in octaves: half way is the geometric mean"), UMusicPlaylistComponent::AirLowPassHz(0.5f), 10000.0f, 1.0f);

	// What the ride asks for.
	FRideAudioState State;
	State.bAirborne = false;
	TestEqual(TEXT("Riding, the ride asks for the music to sit back"), AKiteRiderPawn::ComputeAudioMix(State).AirMusic, 0.0f);
	State.bAirborne = true;
	TestEqual(TEXT("In the air it asks for the music to open up"), AKiteRiderPawn::ComputeAudioMix(State).AirMusic, 1.0f);

	// And what the pawn does about it, on both tracks of a cross-fade.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	UMusicPlaylistComponent* Music = Pawn ? Pawn->GetMusic() : nullptr;
	if (Music && Pawn->GetBoardMovement() && Music->Tracks.Num() >= 2)
	{
		Pawn->bStepSimulation = false;
		Pawn->SetMusicVolume(1.0f);
		Music->Play(5);
		Pawn->Tick(1.0f / 60.0f);
		TestEqual(TEXT("On the water the filter is at its closed setting"), Music->GetLowPassHz(), UMusicPlaylistComponent::WaterLowPassHz);
		TestTrue(TEXT("and switched on"), Music->GetCurrentDeck() && Music->GetCurrentDeck()->bEnableLowPassFilter);
		const float WaterLevel = Music->GetCurrentTrackLevel();

		Pawn->GetBoardMovement()->SetBoardState(EBoardState::Airborne);
		Pawn->Tick(0.1f);
		TestTrue(FString::Printf(TEXT("A tenth of a second after take-off it has started to open (%.0f Hz)"), Music->GetLowPassHz()), Music->GetLowPassHz() > UMusicPlaylistComponent::WaterLowPassHz && Music->GetLowPassHz() < UMusicPlaylistComponent::OpenLowPassHz);
		for (int32 Step = 0; Step < 30; ++Step)
		{
			Pawn->Tick(1.0f / 60.0f);
		}
		TestEqual(TEXT("Half a second later it is fully open"), Music->GetAirAmount(), 1.0f);
		TestTrue(FString::Printf(TEXT("and louder than on the water (%.2f against %.2f)"), Music->GetCurrentTrackLevel(), WaterLevel), Music->GetCurrentTrackLevel() > WaterLevel);

		Music->SkipTrack();
		Music->AdvancePlaylist(0.5f * Music->GetPlaylist().GetCrossFadeSeconds());
		Pawn->GetBoardMovement()->SetBoardState(EBoardState::Planing);
		for (int32 Step = 0; Step < 180; ++Step)
		{
			Pawn->Tick(1.0f / 60.0f);
		}
		const UAudioComponent* Current = Music->GetCurrentDeck();
		const UAudioComponent* Other = Music->GetOtherDeck();
		TestTrue(TEXT("Three seconds after landing the filter has closed again, on both tracks of a cross-fade"), Current && Other && Current->bEnableLowPassFilter && Other->bEnableLowPassFilter
			&& Current->LowPassFilterFrequency == UMusicPlaylistComponent::WaterLowPassHz && Other->LowPassFilterFrequency == UMusicPlaylistComponent::WaterLowPassHz);
	}
	else
	{
		AddError(TEXT("No pawn with a music playlist of two or more tracks to test the air effect on"));
	}
	if (World)
	{
		World->DestroyWorld(false);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
