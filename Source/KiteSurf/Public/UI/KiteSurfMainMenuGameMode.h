#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KiteSurfMainMenuGameMode.generated.h"

class UUserWidget;

UCLASS()
class KITESURF_API AKiteSurfMainMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKiteSurfMainMenuGameMode();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TSubclassOf<UUserWidget> MainMenuWidgetClass;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "UI")
	TObjectPtr<UUserWidget> ActiveMainMenuWidget;

	/** The menu music follows the music volume at once. */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetMusicVolume(float Volume);

	/** The menus' one calm track, looping, with the filter open. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Audio")
	TObjectPtr<class UMusicPlaylistComponent> MenuMusic;

protected:
	virtual void BeginPlay() override;
};
