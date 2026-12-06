#include "UI/KiteSurfMainMenuGameMode.h"
#include "Audio/MusicPlaylistComponent.h"
#include "Sound/SoundBase.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/PlayerController.h"

AKiteSurfMainMenuGameMode::AKiteSurfMainMenuGameMode()
{
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;

	// Music for the menus: one track, so it loops rather than shuffles.
	MenuMusic = CreateDefaultSubobject<UMusicPlaylistComponent>(TEXT("MenuMusic"));
	MenuMusic->BaseLevel = 0.9f;
}

void AKiteSurfMainMenuGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Music for the menus, at the saved music volume.
	if (USoundBase* Track = LoadObject<USoundBase>(nullptr, *KiteSurfMusic::MenuTrackPath()))
	{
		const UKiteSurfGameInstance* GI = Cast<UKiteSurfGameInstance>(World->GetGameInstance());
		MenuMusic->Tracks = { Track };
		MenuMusic->SetAirAmount(1.0f);
		SetMusicVolume(GI ? GI->MusicVolume : 0.6f);
		MenuMusic->Play();
	}

	TSubclassOf<UUserWidget> ClassToSpawn = MainMenuWidgetClass ? MainMenuWidgetClass : TSubclassOf<UUserWidget>(UKiteSurfMainMenuWidget::StaticClass());
	ActiveMainMenuWidget = CreateWidget<UUserWidget>(World, ClassToSpawn);
	if (ActiveMainMenuWidget)
	{
		ActiveMainMenuWidget->AddToViewport(0);
	}

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->bShowMouseCursor = true;
		if (ActiveMainMenuWidget)
		{
			FInputModeGameAndUI InputMode;
			InputMode.SetWidgetToFocus(ActiveMainMenuWidget->TakeWidget());
			InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(InputMode);
			if (UKiteSurfMainMenuWidget* MainMenu = Cast<UKiteSurfMainMenuWidget>(ActiveMainMenuWidget))
			{
				MainMenu->FocusFirst();
			}
		}
	}
}

void AKiteSurfMainMenuGameMode::SetMusicVolume(float Volume)
{
	if (MenuMusic)
	{
		MenuMusic->SetVolume(Volume);
	}
}
