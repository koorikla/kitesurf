#include "UI/KiteSurfInputHints.h"
#include "UI/KiteSurfTouchControls.h"
#include "Engine/World.h"

namespace KiteInputHintsPrivate
{
	/** One action's words per device. Touch has the tilt bar's and the drag stick's (they differ for the kite only), and the JUMP power stick's. */
	struct FActionWords
	{
		const TCHAR* Action;
		const TCHAR* Keys;
		const TCHAR* Pad;
		const TCHAR* TouchTilt;
		const TCHAR* TouchDrag;
		/** The step line's words on touch, when they differ from the control's name (a hold). Null: the same. */
		const TCHAR* TouchGlyphTilt;
		const TCHAR* TouchGlyphDrag;
		/**
		 * With JUMP as the power stick (EKiteTouchPowerMode::Stick, the default): the control's name while the
		 * phone is tilted to steer (the drag stick keeps its own words for the bar), and the step line's words
		 * in either kite mode. Null: as above.
		 */
		const TCHAR* TouchPowerStick;
		const TCHAR* TouchGlyphPowerStick;
	};

	// Keys and pad from Config/Input (IMC_KiteRider) and the controls legend; touch from UKiteSurfTouchControls.
	const FActionWords Words[] = {
		{ TEXT("IA_Steer"), TEXT("Left/Right"), TEXT("R stick left/right"), TEXT("tilt the phone"), TEXT("drag right side"), nullptr, nullptr, nullptr, nullptr },
		{ TEXT("IA_Sheet"), TEXT("Up/Down"), TEXT("R stick up/down"), TEXT("tip the phone towards you or away"), TEXT("drag right side down/up"), nullptr, nullptr, TEXT("pull JUMP down or push it up"), nullptr },
		{ TEXT("IA_Edge"), TEXT("A/D"), TEXT("L stick left/right"), TEXT("BOARD stick left/right"), TEXT("BOARD stick left/right"), nullptr, nullptr, nullptr, nullptr },
		{ TEXT("IA_WeightShift"), TEXT("W/S"), TEXT("L stick up/down"), TEXT("BOARD stick up/down"), TEXT("BOARD stick up/down"), nullptr, nullptr, nullptr, nullptr },
		{ TEXT("IA_Jump"), TEXT("Space"), TEXT("A"), TEXT("JUMP"), TEXT("JUMP"), TEXT("hold JUMP"), TEXT("hold JUMP"), nullptr, TEXT("pull JUMP down, let go to pop") },
		// No reset on the touch controls.
		{ TEXT("IA_Reset"), TEXT("R"), TEXT("B"), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr },
		{ TEXT("IA_Pause"), TEXT("Esc"), TEXT("Start"), TEXT("II"), TEXT("II"), TEXT("tap II"), TEXT("tap II"), nullptr, nullptr },
		// Hook in / unhook; the kite school's result card also takes it for EASIER. No touch control.
		{ TEXT("IA_Hook"), TEXT("F"), TEXT("Y"), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr },
		// The tilt bar's recentre: LEVEL on touch; the drag stick has nothing to recentre.
		{ TEXT("Recentre"), TEXT("Home"), TEXT("R3"), TEXT("LEVEL"), nullptr, TEXT("tap LEVEL"), nullptr, nullptr, nullptr },
	};

	/** The steer and sheet glyphs Unknown has always shown: one stick for both on the pad. */
	const TCHAR* CombinedPad(const FActionWords& W)
	{
		const FString Action(W.Action);
		if (Action == TEXT("IA_Steer") || Action == TEXT("IA_Sheet"))
		{
			return TEXT("R stick");
		}
		if (Action == TEXT("IA_Edge") || Action == TEXT("IA_WeightShift"))
		{
			return TEXT("L stick");
		}
		return W.Pad;
	}

	const FActionWords* Find(FName Action)
	{
		for (const FActionWords& W : Words)
		{
			if (Action == FName(W.Action))
			{
				return &W;
			}
		}
		return nullptr;
	}

	/** The words, without brackets; empty when the device has none. bGlyph: the step line's (a hold says so). */
	FString Text(FName Action, const FKiteInputHintContext& Context, bool bGlyph)
	{
		const FActionWords* W = Action.IsNone() ? nullptr : Find(Action);
		if (!W)
		{
			return FString();
		}
		const bool bDrag = Context.TouchKiteMode == EKiteTouchKiteMode::Drag;
		switch (Context.Device)
		{
		case EKiteInputDevice::KeyboardMouse:
			return W->Keys;
		case EKiteInputDevice::Gamepad:
			return W->Pad;
		case EKiteInputDevice::Touch:
		{
			const bool bPowerStick = Context.TouchPowerMode == EKiteTouchPowerMode::Stick;
			const TCHAR* HoldWords = (bPowerStick && W->TouchGlyphPowerStick) ? W->TouchGlyphPowerStick : (bDrag ? W->TouchGlyphDrag : W->TouchGlyphTilt);
			const TCHAR* Name = (bPowerStick && !bDrag && W->TouchPowerStick) ? W->TouchPowerStick : (bDrag ? W->TouchDrag : W->TouchTilt);
			const TCHAR* Chosen = (bGlyph && HoldWords) ? HoldWords : Name;
			return Chosen ? FString(Chosen) : FString();
		}
		default:
			return FString::Printf(TEXT("%s | %s"), W->Keys, CombinedPad(*W));
		}
	}

	FString Bracket(const FString& Phrase)
	{
		return Phrase.IsEmpty() ? FString() : FString::Printf(TEXT("[%s]"), *Phrase);
	}
}

FKiteInputHintContext KiteInputHints::Get(const UWorld* World)
{
	FKiteInputHintContext Context;
	if (const UKiteSurfTouchControls* Controls = UKiteSurfTouchControls::Find(World))
	{
		Context.Device = Controls->GetActiveInputDevice();
		Context.TouchKiteMode = Controls->GetKiteMode();
		Context.TouchPowerMode = Controls->GetPowerMode();
	}
	return Context;
}

FString KiteInputHints::Glyph(FName InputAction, const FKiteInputHintContext& Context)
{
	return KiteInputHintsPrivate::Bracket(KiteInputHintsPrivate::Text(InputAction, Context, true));
}

FString KiteInputHints::Control(FName InputAction, const FKiteInputHintContext& Context)
{
	return KiteInputHintsPrivate::Bracket(KiteInputHintsPrivate::Text(InputAction, Context, false));
}

FString KiteInputHints::ThroughPauseMenu(const FString& Item, const FKiteInputHintContext& Context)
{
	if (Context.IsTouch())
	{
		return FString::Printf(TEXT("tap II, then %s"), *Item);
	}
	return FString::Printf(TEXT("%s, then %s"), *Control(TEXT("IA_Pause"), Context), *Item);
}
