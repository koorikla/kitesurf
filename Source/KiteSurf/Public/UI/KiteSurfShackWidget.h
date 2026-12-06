#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "KiteSurfShackWidget.generated.h"

class SButton;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShackClosed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShackTips);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnShackGear);

/**
 * The kite shack (docs/story.md section 6, CR4): Mags's place, a hub over screens that exist. TIPS
 * is the kite school's lesson menu and GEAR the gear screen, both unchanged; the menu that opened
 * the shack opens them and comes back here when they close. The trick book has no screen yet.
 *
 * Under GEAR, the sponsor tier cards (CR6), read-only. The navigator's items, top to bottom: TIPS, GEAR, BACK.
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

	/** BACK: broadcasts OnClosed and leaves. */
	UFUNCTION(BlueprintCallable, Category = "Shack")
	void Close();

	UFUNCTION(BlueprintCallable, Category = "Shack")
	void FocusFirst();

	/** Keyboard and gamepad navigation. Public so tests can drive it. */
	FKiteMenuNavigator& GetNavigator();

	/** The navigator's items by name, in order: TIPS, GEAR, BACK. */
	const TArray<FString>& GetMenuItemNames() { GetNavigator(); return MenuItemNames; }

protected:
	virtual void NativeConstruct() override;
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildNavigation();

	FKiteMenuNavigator Navigator;
	TArray<FString> MenuItemNames;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> BackgroundTexture;
	FSlateBrush BackgroundBrush;

	TSharedPtr<SButton> BackButton;
	TSharedPtr<SButton> TipsButton;
	TSharedPtr<SButton> GearButton;
};
