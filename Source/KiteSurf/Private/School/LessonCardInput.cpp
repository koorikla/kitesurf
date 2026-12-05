#include "School/LessonCardInput.h"

#include "KiteSurf.h"
#include "KiteSurfHUD.h"
#include "School/LessonHUD.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Styling/SlateTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace LessonCardInputPrivate
{
	/** A button that draws nothing: the HUD draws the pill under it. */
	const FButtonStyle& InvisibleStyle()
	{
		static const FButtonStyle Style = []()
		{
			FButtonStyle S;
			S.SetNormal(FSlateNoResource());
			S.SetHovered(FSlateNoResource());
			S.SetPressed(FSlateNoResource());
			S.SetDisabled(FSlateNoResource());
			S.SetNormalPadding(FMargin(0.0f));
			S.SetPressedPadding(FMargin(0.0f));
			return S;
		}();
		return Style;
	}
}

void SKiteLessonCardInput::Construct(const FArguments& InArgs, AKiteSurfHUD* InHUD)
{
	HUD = InHUD;
	TSharedRef<SConstraintCanvas> Canvas = SNew(SConstraintCanvas);
	for (int32 Index = 0; Index < MaxButtons; ++Index)
	{
		TSharedPtr<SButton> Button;
		Canvas->AddSlot()
			.Anchors(TAttribute<FAnchors>::CreateLambda([this, Index]()
			{
				// The pill's place as fractions of the viewport: the slot stretches across it.
				const AKiteSurfHUD* H = HUD.Get();
				const FBox2D Box = H ? H->GetLessonCardButtonViewBox(Index) : FBox2D(ForceInit);
				return Box.bIsValid
					? FAnchors(static_cast<float>(Box.Min.X), static_cast<float>(Box.Min.Y), static_cast<float>(Box.Max.X), static_cast<float>(Box.Max.Y))
					: FAnchors(0.0f, 0.0f, 0.0f, 0.0f);
			}))
			.Offset(FMargin(0.0f))
			.Alignment(FVector2D::ZeroVector)
			[
				SAssignNew(Button, SButton)
				.ButtonStyle(&LessonCardInputPrivate::InvisibleStyle())
				.IsFocusable(false)
				.ClickMethod(EButtonClickMethod::DownAndUp)
				.TouchMethod(EButtonTouchMethod::DownAndUp)
				.Visibility_Lambda([this, Index]() { return IsButtonLive(Index) ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked_Lambda([this, Index]()
				{
					if (AKiteSurfHUD* H = HUD.Get())
					{
						H->PressLessonCardButton(Index);
					}
					return FReply::Handled();
				})
			];
		Buttons.Add(Button);
	}
	ChildSlot
	[
		Canvas
	];
	// Only the buttons take hits; the rest of the screen stays the game's and the touch controls'.
	SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
	{
		const AKiteSurfHUD* H = HUD.Get();
		return H && H->IsLessonCardInputLive() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
	}));
}

bool SKiteLessonCardInput::IsButtonPressed(int32 Index) const
{
	return Buttons.IsValidIndex(Index) && Buttons[Index].IsValid() && Buttons[Index]->IsPressed();
}

bool SKiteLessonCardInput::IsButtonLive(int32 Index) const
{
	const AKiteSurfHUD* H = HUD.Get();
	return H && H->IsLessonCardInputLive() && H->GetLessonCardButtonViewBox(Index).bIsValid;
}

namespace LessonCardInputPrivate
{
	AKiteSurfHUD* FindGameHUD()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			const UWorld* World = Context.World();
			const APlayerController* PC = World && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
			if (AKiteSurfHUD* HUD = PC ? Cast<AKiteSurfHUD>(PC->GetHUD()) : nullptr)
			{
				return HUD;
			}
		}
		return nullptr;
	}

	FAutoConsoleCommand LessonCardCommand(
		TEXT("kitesurf.LessonCard"),
		TEXT("Logs the kite school result card's buttons: each one's label, key, action and centre as fractions of the game view (as kitesurf.Touch takes them), and whether it can be tapped now. 'press <index>' presses one as a tap would. Usage: kitesurf.LessonCard [press <index>]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			AKiteSurfHUD* HUD = FindGameHUD();
			if (!HUD)
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.LessonCard: no ride HUD"));
				return;
			}
			if (Args.IsValidIndex(1) && Args[0].Equals(TEXT("press"), ESearchCase::IgnoreCase))
			{
				const int32 Index = FCString::Atoi(*Args[1]);
				const bool bDone = HUD->PressLessonCardButton(Index);
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.LessonCard press %d: %s"), Index, bDone ? TEXT("done") : TEXT("not possible now"));
				return;
			}
			const TArray<FLessonCardButton>& Buttons = HUD->GetLessonView().CardButtons;
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.LessonCard: card %d, %d button(s), input live %d"),
				HUD->GetLessonView().bResultCard ? 1 : 0, Buttons.Num(), HUD->IsLessonCardInputLive() ? 1 : 0);
			for (int32 I = 0; I < Buttons.Num(); ++I)
			{
				const FBox2D View = HUD->GetLessonCardButtonViewBox(I);
				const FVector2D C = View.bIsValid ? View.GetCenter() : FVector2D::ZeroVector;
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.LessonCard [%d] \"%s\" key \"%s\" action %d at (%.3f, %.3f) size (%.3f x %.3f)"),
					I, *Buttons[I].Label, *Buttons[I].KeyHint, static_cast<int32>(Buttons[I].Action), C.X, C.Y,
					View.bIsValid ? View.GetSize().X : 0.0, View.bIsValid ? View.GetSize().Y : 0.0);
			}
		}));
}
