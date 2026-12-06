#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "KiteSurfShackWidget.generated.h"

class SButton;
class SScrollBox;
class SWidgetSwitcher;
class UCareerSubsystem;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShackClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShackTips);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShackGear);

/**
 * The kite shack (docs/story.md section 6, CR4): Mags's place, a hub over screens that exist. TIPS
 * is the kite school's lesson menu and GEAR the gear screen, both unchanged; the menu that opened
 * the shack opens them and comes back here when they close. The trick book has no screen yet.
 *
 * Under GEAR, POSTCARDS (CR5) turns the panel to the album: the Storm Pass's stamp slots and the postcards
 * the Rookie has sent home, each kept once it has been shown on the map, the rest as empty places. BACK (or
 * Escape) on the album comes back to the hub.
 *
 * Under those, the sponsor tier cards (CR6), read-only. The navigator's items, top to bottom: TIPS, GEAR,
 * POSTCARDS, BACK; on the album, BACK alone (up and down scroll it).
 */
UCLASS()
class KITESURF_API UKiteSurfShackWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UKiteSurfShackWidget(const FObjectInitializer& ObjectInitializer);

	/** BACK or Escape: the shack has left the screen. */
	UPROPERTY(BlueprintAssignable, Category = "Shack")
	FOnShackClosed OnClosedDelegate;

	/** TIPS was chosen: the owner opens the lesson menu over the shack. */
	UPROPERTY(BlueprintAssignable, Category = "Shack")
	FOnShackTips OnTipsDelegate;

	/** GEAR was chosen: the owner opens the gear screen over the shack. */
	UPROPERTY(BlueprintAssignable, Category = "Shack")
	FOnShackGear OnGearDelegate;

	UFUNCTION(BlueprintCallable, Category = "Shack")
	void OnTipsClicked();

	UFUNCTION(BlueprintCallable, Category = "Shack")
	void OnGearClicked();

	/** POSTCARDS: the album in place of the hub. */
	UFUNCTION(BlueprintCallable, Category = "Shack")
	void OpenAlbum();
	/** Back from the album to the hub. */
	UFUNCTION(BlueprintCallable, Category = "Shack")
	void CloseAlbum();
	UFUNCTION(BlueprintPure, Category = "Shack")
	bool IsAlbumOpen() const { return bAlbumOpen; }
	/** "POSTCARDS 2 / 6" (CareerCards::AlbumText). */
	FText GetAlbumText() const;

	/** Uses this subsystem instead of the game instance's (tests). */
	void SetCareerSubsystem(UCareerSubsystem* InCareer) { CareerOverride = InCareer; }

	/** BACK: on the album, back to the hub; on the hub, broadcasts OnClosed and leaves. */
	UFUNCTION(BlueprintCallable, Category = "Shack")
	void Close();

	UFUNCTION(BlueprintCallable, Category = "Shack")
	void FocusFirst();

	/** Keyboard and gamepad navigation. Public so tests can drive it. */
	FKiteMenuNavigator& GetNavigator();

	/** The navigator's items by name, in order: TIPS, GEAR, POSTCARDS, BACK; on the album, BACK. */
	const TArray<FString>& GetMenuItemNames() { GetNavigator(); return MenuItemNames; }

protected:
	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildNavigation();
	const UCareerSubsystem* GetCareer() const;
	TSharedRef<SWidget> BuildAlbum();

	UPROPERTY(Transient)
	TObjectPtr<UCareerSubsystem> CareerOverride;
	/** The postcards' pictures, kept loaded while the album is built. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> AlbumTextures;
	bool bAlbumOpen = false;
	TSharedPtr<SWidgetSwitcher> Pages;
	TSharedPtr<SScrollBox> AlbumScroll;
	TSharedPtr<SButton> AlbumButton;

	FKiteMenuNavigator Navigator;
	TArray<FString> MenuItemNames;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> BackgroundTexture;
	FSlateBrush BackgroundBrush;

	TSharedPtr<SButton> BackButton;
	TSharedPtr<SButton> TipsButton;
	TSharedPtr<SButton> GearButton;
};
