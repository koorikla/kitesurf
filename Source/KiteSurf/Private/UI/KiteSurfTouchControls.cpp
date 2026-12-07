#include "UI/KiteSurfTouchControls.h"
#include "KiteSurf.h"
#include "KiteRiderPawn.h"
#include "KiteSurfHUD.h"
#include "UI/KiteSurfHUDStyle.h"
#include "BoardMovementComponent.h"
#include "UI/KiteSurfGameInstance.h"
#include "EnhancedPlayerInput.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/InputSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "Widgets/SLeafWidget.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Widgets/SWindow.h"

namespace
{
	TAutoConsoleVariable<int32> CVarTouchShow(
		TEXT("kitesurf.Touch.Show"),
		0,
		TEXT("The on-screen touch controls: 0 auto (on a touch screen, or a desktop with mouse-as-touch, until a gamepad is used), 1 always, 2 never."));

	TAutoConsoleVariable<float> CVarTouchScreenWidthMm(
		TEXT("kitesurf.Touch.ScreenWidthMm"),
		0.0f,
		TEXT("Simulates the physical width of the screen (mm) to size the touch controls on a desktop: 145 is an iPhone 17 Pro in landscape. 0 uses the platform's screen density."));

	TAutoConsoleVariable<FString> CVarTouchSafeInsetsMm(
		TEXT("kitesurf.Touch.SafeInsetsMm"),
		TEXT(""),
		TEXT("Simulates the safe-area insets \"left top right bottom\" (mm) on a desktop: \"10 0 10 3.5\" is an iPhone with the Dynamic Island on the left. Empty: the device's own."));

	TAutoConsoleVariable<int32> CVarTouchTrickButtons(
		TEXT("kitesurf.Touch.TrickButtons"),
		1,
		TEXT("The touch controls' tricks (1, the default): the contextual buttons round JUMP (GRAB F, GRAB B and both at once, 1 FOOT and PASS in the air; HOOK held on the water; PASS riding blind or toeside) and the board stick touched down while loading or in the air holding the rotation modifier. 0 hides them."));

	/** The mouse's pointer index when it stands in for a finger (touches count up from 0). */
	constexpr int32 MousePointerIndex = 100;

	int32 GetUnifyMotionSpace()
	{
		const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("ios.UnifyMotionSpace"));
		return Var ? Var->GetInt() : 1;
	}
}

// ---------------------------------------------------------------------------------------------
// Which device the player used last

class FKiteInputDeviceTracker : public IInputProcessor
{
public:
	explicit FKiteInputDeviceTracker(UKiteSurfTouchControls* InOwner) : Owner(InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		Note(KiteTouch::DeviceForKey(InKeyEvent.GetKey()));
		return false;
	}

	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override
	{
		// A resting stick drifts a little: only a real push counts as using the gamepad.
		if (InAnalogInputEvent.GetKey().IsGamepadKey() && FMath::Abs(InAnalogInputEvent.GetAnalogValue()) > 0.35f)
		{
			Note(EKiteInputDevice::Gamepad);
		}
		return false;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		const bool bTouch = MouseEvent.IsTouchEvent() || GetDefault<UInputSettings>()->bUseMouseForTouch;
		Note(bTouch ? EKiteInputDevice::Touch : EKiteInputDevice::KeyboardMouse);
		return false;
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("KiteSurfInputDeviceTracker"); }

private:
	void Note(EKiteInputDevice Device)
	{
		if (UKiteSurfTouchControls* Controls = Owner.Get())
		{
			Controls->NoteInputDevice(Device);
		}
	}

	TWeakObjectPtr<UKiteSurfTouchControls> Owner;
};

// ---------------------------------------------------------------------------------------------
// The overlay: draws the model and sends it the pointer events

class SKiteSurfTouchOverlay : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKiteSurfTouchOverlay) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UKiteSurfTouchControls* InOwner)
	{
		Owner = InOwner;
		const FLinearColor Outline(1.0f, 1.0f, 1.0f, 0.75f);
		IdleBrush = FSlateRoundedBoxBrush(FLinearColor(0.0f, 0.0f, 0.0f, 0.35f), Outline, 2.0f);
		// Held: the HUD's glass with an accent glow, so a held JUMP reads as pressed without a
		// saturated block of colour over the water.
		HeldBrush = FSlateRoundedBoxBrush(KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.22f), KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.95f), 3.0f);
		RingBrush = FSlateRoundedBoxBrush(FLinearColor(0.0f, 0.0f, 0.0f, 0.2f), FLinearColor(1.0f, 1.0f, 1.0f, 0.5f), 2.0f);
		KnobBrush = FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.55f), FLinearColor(1.0f, 1.0f, 1.0f, 0.9f), 2.0f);
		HintBrush = FSlateRoundedBoxBrush(FLinearColor(0.0f, 0.0f, 0.0f, 0.12f), FLinearColor(1.0f, 1.0f, 1.0f, 0.25f), 1.5f);
		// JUMP, the main action: a solid dark disc with an accent rim and white type, readable over bright water
		// and sky alike; held, it fills with the accent and the type goes dark (FKiteHUDPalette's colours).
		JumpBrush = FSlateRoundedBoxBrush(FLinearColor(0.012f, 0.05f, 0.1f, 0.78f), KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.95f), 3.0f);
		JumpHeldBrush = FSlateRoundedBoxBrush(KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.94f), FLinearColor(1.0f, 1.0f, 1.0f, 0.95f), 3.0f);
		ShadowBrush = FSlateRoundedBoxBrush(FLinearColor(0.0f, 0.02f, 0.05f, 0.22f));
		// II and LEVEL: small round icons on the HUD's dark glass.
		IconBrush = FSlateRoundedBoxBrush(FLinearColor(0.012f, 0.04f, 0.08f, 0.5f), FLinearColor(1.0f, 1.0f, 1.0f, 0.6f), 1.5f);
		GlyphBrush = FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.95f), 1.0f);
		// The bar's mark on the board stick's power line: a white dot with a dark rim.
		MarkBrush = FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.98f), FLinearColor(0.01f, 0.06f, 0.11f, 0.9f), 1.5f);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(100.0f, 100.0f); }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
	{
		if (UKiteSurfTouchControls* Controls = Owner.Get())
		{
			Controls->SetOverlayGeometry(AllottedGeometry);
			Controls->UpdateLayout(FVector2D(AllottedGeometry.GetLocalSize()), AllottedGeometry.Scale);
		}
	}

	virtual FReply OnTouchStarted(const FGeometry& MyGeometry, const FPointerEvent& Event) override
	{
		UKiteSurfTouchControls* Controls = Owner.Get();
		if (!Controls)
		{
			return FReply::Unhandled();
		}
		Controls->NoteInputDevice(EKiteInputDevice::Touch);
		return Controls->GetModel().PointerDown(Event.GetPointerIndex(), Local(MyGeometry, Event)) ? FReply::Handled() : FReply::Unhandled();
	}

	virtual FReply OnTouchMoved(const FGeometry& MyGeometry, const FPointerEvent& Event) override
	{
		UKiteSurfTouchControls* Controls = Owner.Get();
		return Controls && Controls->GetModel().PointerMove(Event.GetPointerIndex(), Local(MyGeometry, Event)) ? FReply::Handled() : FReply::Unhandled();
	}

	virtual FReply OnTouchEnded(const FGeometry& MyGeometry, const FPointerEvent& Event) override
	{
		UKiteSurfTouchControls* Controls = Owner.Get();
		return Controls && Controls->GetModel().PointerUp(Event.GetPointerIndex(), Local(MyGeometry, Event)) ? FReply::Handled() : FReply::Unhandled();
	}

	// The mouse stands in for one finger on a desktop (an unhandled touch falls back here too, so those are skipped).
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& Event) override
	{
		UKiteSurfTouchControls* Controls = Owner.Get();
		if (!Controls || Event.IsTouchEvent() || Event.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}
		return Controls->GetModel().PointerDown(MousePointerIndex, Local(MyGeometry, Event)) ? FReply::Handled().CaptureMouse(SharedThis(this)) : FReply::Unhandled();
	}

	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& Event) override
	{
		UKiteSurfTouchControls* Controls = Owner.Get();
		if (!Controls || Event.IsTouchEvent() || !HasMouseCapture())
		{
			return FReply::Unhandled();
		}
		Controls->GetModel().PointerMove(MousePointerIndex, Local(MyGeometry, Event));
		return FReply::Handled();
	}

	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& Event) override
	{
		UKiteSurfTouchControls* Controls = Owner.Get();
		if (!Controls || Event.IsTouchEvent() || Event.GetEffectingButton() != EKeys::LeftMouseButton)
		{
			return FReply::Unhandled();
		}
		Controls->GetModel().PointerUp(MousePointerIndex, Local(MyGeometry, Event));
		return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
	}

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
	{
		const UKiteSurfTouchControls* Controls = Owner.Get();
		if (!Controls)
		{
			return LayerId;
		}
		UKiteSurfTouchControls* MutableControls = const_cast<UKiteSurfTouchControls*>(Controls);
		const FKiteTouchModel& Model = MutableControls->GetModel();
		const FKiteTouchLayout& Layout = Model.GetLayout();
		if (!Layout.IsValid())
		{
			return LayerId;
		}

		const int32 ShapeLayer = LayerId;
		const int32 TextLayer = LayerId + 2;
		const float U = Layout.UnitsPerMm;
		auto Circle = [&](const FVector2D& Centre, float Radius, const FSlateBrush* Brush, int32 Layer)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, Layer,
				AllottedGeometry.ToPaintGeometry(FVector2f(2.0f * Radius, 2.0f * Radius), FSlateLayoutTransform(FVector2f(Centre - FVector2D(Radius, Radius)))),
				Brush, ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint() * Brush->GetTint(InWidgetStyle));
		};
		const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		auto Label = [&](const FVector2D& Centre, const FString& Text, float HeightMm, const FLinearColor& Color)
		{
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", KiteTouchLabel::FontSize(HeightMm, U));
			const FVector2D Size = FontMeasure->Measure(Text, Font);
			const FVector2D TopLeft = Centre - Size * 0.5;
			const float Shadow = FMath::Max(1.0f, 0.15f * U);
			FSlateDrawElement::MakeText(OutDrawElements, TextLayer, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(TopLeft + FVector2D(Shadow, Shadow)))), Text, Font, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.6f));
			FSlateDrawElement::MakeText(OutDrawElements, TextLayer + 1, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(TopLeft))), Text, Font, ESlateDrawEffect::None, Color);
		};
		const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 0.95f);
		const FLinearColor IdleHintColor(1.0f, 1.0f, 1.0f, 0.55f);
		// Outlines that are the same physical width on every screen.
		JumpBrush.OutlineSettings.Width = FMath::Max(2.0f, 0.4f * U);
		JumpHeldBrush.OutlineSettings.Width = FMath::Max(2.0f, 0.4f * U);
		IconBrush.OutlineSettings.Width = FMath::Max(1.0f, 0.2f * U);
		auto Polyline = [&](const TArray<FVector2f>& Points, float Thickness, const FLinearColor& Color, int32 Layer)
		{
			FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Color * InWidgetStyle.GetColorAndOpacityTint(), true, Thickness);
		};
		auto Ring = [&](const FVector2D& Centre, float Radius, float Fraction, float Thickness, const FLinearColor& Color, int32 Layer)
		{
			// Clockwise from the top, Fraction of the way round.
			const int32 Segments = FMath::Max(2, FMath::CeilToInt(48.0f * FMath::Clamp(Fraction, 0.0f, 1.0f)));
			TArray<FVector2f> Points;
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const float A = 2.0f * PI * FMath::Clamp(Fraction, 0.0f, 1.0f) * Index / Segments;
				Points.Add(FVector2f(Centre + Radius * FVector2D(FMath::Sin(A), -FMath::Cos(A))));
			}
			Polyline(Points, Thickness, Color, Layer);
		};

		// Idle in the air, the hint says what a touch there does now: rotate (or pick a grab's zone).
		const bool bTrickAir = Model.bTrickButtons && Model.GetRiderContext().bAirborne;
		{
			// The board stick: a fixed base drawn at its full throw, where the left thumb rests. The knob is
			// in the middle until a thumb lands anywhere in the left zone, then it is under the thumb (kept
			// inside the rim), so how far the stick is pushed can always be read off the base.
			const FKiteTouchStick& Stick = Model.GetBoardStick();
			const FVector2D Home = Layout.BoardStickHome;
			const float R = Layout.StickRadius;
			const bool bTrick = Model.IsBoardStickTrick();
			if (Stick.IsActive())
			{
				// A trick touch (the rotation modifier held) glows like a held button and says so.
				Circle(Home, R, bTrick ? &HeldBrush : &RingBrush, ShapeLayer);
				Circle(Stick.GetKnob(), 0.45f * R, &KnobBrush, ShapeLayer + 1);
				if (bTrick)
				{
					// Under the base with the power on the stick: POWER and its number are above it.
					Label(Home + FVector2D(0.0f, (Model.UsesPowerStick() ? 1.0f : -1.0f) * (R + 2.0f * U)), TEXT("TRICK"), KiteTouchLabel::TrickHeldMm, TextColor);
				}
			}
			else
			{
				Circle(Home, R, &HintBrush, ShapeLayer);
				Circle(Home, 0.45f * R, &HintBrush, ShapeLayer + 1);
				Label(Home, bTrickAir ? TEXT("TRICK") : TEXT("BOARD"), KiteTouchLabel::HintMm, IdleHintColor);
			}
			if (Model.UsesPowerStick())
			{
				// The stick's up and down is the bar: a line down the base, out at the top and in at the
				// bottom, lit from the riding power at the centre to where the bar is, with a mark there and
				// the bar's percentage above the base. Brighter while the thumb holds the power.
				const bool bPower = Model.IsPowerStickHeld();
				const float Bar = FMath::Clamp(Controls->GetBarPosition(), 0.0f, 1.0f);
				auto At = [&](float StickUp) { return Home + FVector2D(0.0f, -StickUp * 0.86f * R); };
				const float Thick = FMath::Max(2.0f, 0.5f * U);
				Polyline({ FVector2f(At(1.0f)), FVector2f(At(-1.0f)) }, Thick, FLinearColor(1.0f, 1.0f, 1.0f, bPower ? 0.35f : 0.2f), ShapeLayer + 1);
				const float BarUp = KiteTouch::PowerStickUpForBar(Bar);
				if (FMath::Abs(BarUp) > 0.02f)
				{
					Polyline({ FVector2f(At(0.0f)), FVector2f(At(BarUp)) }, Thick, KiteHUDPalette::Fade(KiteHUDPalette::Accent, bPower ? 0.95f : 0.6f), ShapeLayer + 1);
				}
				// At rest at the riding power the mark would sit on the base's label; the number says it.
				if (Stick.IsActive() || FMath::Abs(BarUp) > 0.02f)
				{
					Circle(At(BarUp), 0.8f * U, &MarkBrush, ShapeLayer + 2);
				}
				Label(Home + FVector2D(0.0f, -(R + 1.7f * U)), FString::Printf(TEXT("POWER %d"), FMath::RoundToInt(100.0f * Bar)), KiteTouchLabel::HintMm, bPower ? TextColor : IdleHintColor);
			}
		}
		if (Model.GetKiteMode() == EKiteTouchKiteMode::Drag)
		{
			// The kite stick floats: it centres wherever the thumb lands in the right half of the screen.
			const FKiteTouchStick& Stick = Model.GetKiteStick();
			if (Stick.IsActive())
			{
				Circle(Stick.GetOrigin(), Layout.StickRadius, &RingBrush, ShapeLayer);
				Circle(Stick.GetKnob(), 0.45f * Layout.StickRadius, &KnobBrush, ShapeLayer + 1);
			}
			else
			{
				const float IdleR = Layout.StickIdleRadius;
				Circle(Layout.KiteStickHome, IdleR, &HintBrush, ShapeLayer);
				Circle(Layout.KiteStickHome, 0.42f * IdleR, &HintBrush, ShapeLayer + 1);
				Label(Layout.KiteStickHome, TEXT("KITE"), KiteTouchLabel::HintMm, IdleHintColor);
			}
		}

		static const TCHAR* Names[] = { TEXT("JUMP"), TEXT("GRAB F"), TEXT("GRAB B"), TEXT("1 FOOT"), TEXT("PASS"), TEXT("HOOK"), TEXT("II"), TEXT("LEVEL") };
		static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(EKiteTouchButton::Count), "A name for every touch button");
		const bool bGrabsShown = Model.IsButtonShown(EKiteTouchButton::GrabFront) && Model.IsButtonShown(EKiteTouchButton::GrabBack);
		if (bGrabsShown)
		{
			// The spot between the grabs that presses both (the board-off), under the buttons: a link
			// that shows in the gap, lit while both are held.
			const bool bBoth = Model.IsHeld(EKiteTouchButton::GrabFront) && Model.IsHeld(EKiteTouchButton::GrabBack);
			Circle(Layout.GrabChordCentre, Layout.GrabChordRadius, bBoth ? &HeldBrush : &HintBrush, ShapeLayer);
		}
		for (int32 Index = 0; Index < static_cast<int32>(EKiteTouchButton::Count); ++Index)
		{
			const EKiteTouchButton Button = static_cast<EKiteTouchButton>(Index);
			if (!Model.IsButtonShown(Button))
			{
				continue;
			}
			const bool bHeld = Model.IsHeld(Button);
			const FVector2D Centre = Layout.Centre(Button);
			const float Radius = Layout.Radius(Button);
			if (Button == EKiteTouchButton::Jump)
			{
				// Held (loading, or tucked in the air), the disc sinks a little and fills; the ring round it
				// is the load building on the water, the tuck in the air.
				const bool bDown = bHeld;
				const float DrawR = bDown ? 0.94f * Radius : Radius;
				Circle(Centre, Radius + 0.6f * U, &ShadowBrush, ShapeLayer);
				Circle(Centre, DrawR, bDown ? &JumpHeldBrush : &JumpBrush, ShapeLayer + 1);
				const float Charge = Controls->GetJumpCharge();
				if (Charge > 0.01f)
				{
					const float RingR = Radius + 1.1f * U;
					const float Thick = FMath::Max(2.0f, 0.7f * U);
					Ring(Centre, RingR, 1.0f, Thick, FLinearColor(0.0f, 0.03f, 0.06f, 0.35f), ShapeLayer + 1);
					Ring(Centre, RingR, Charge, Thick, KiteHUDPalette::Fade(KiteHUDPalette::Accent, 0.95f), ShapeLayer + 2);
				}
				const FLinearColor Ink = bDown ? FLinearColor(0.01f, 0.06f, 0.11f, 1.0f) : TextColor;
				const float Stroke = FMath::Max(2.0f, 0.45f * U);
				// An up chevron over the word.
				const float Apex = 0.5f * DrawR;
				Polyline({ FVector2f(Centre + FVector2D(-0.2f * DrawR, -Apex + 0.16f * DrawR)), FVector2f(Centre + FVector2D(0.0f, -Apex)), FVector2f(Centre + FVector2D(0.2f * DrawR, -Apex + 0.16f * DrawR)) }, Stroke, Ink, TextLayer + 1);
				const FString Word = Controls->IsRiderAirborne() ? TEXT("TUCK") : (bDown ? TEXT("LOAD") : TEXT("JUMP"));
				const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", KiteTouchLabel::FontSize(KiteTouchLabel::JumpMm, U));
				const FVector2D Size = FontMeasure->Measure(Word, Font);
				FSlateDrawElement::MakeText(OutDrawElements, TextLayer + 1, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(Centre + FVector2D(0.0f, 0.12f * DrawR) - Size * 0.5))), Word, Font, ESlateDrawEffect::None, Ink);
				continue;
			}
			if (Button == EKiteTouchButton::Pause || Button == EKiteTouchButton::Recentre)
			{
				Circle(Centre, Radius, bHeld ? &HeldBrush : &IconBrush, ShapeLayer + 1);
				if (Button == EKiteTouchButton::Pause)
				{
					// The pause glyph: two bars.
					const FVector2D Bar(0.2f * Radius, 0.8f * Radius);
					for (const float Side : { -1.0f, 1.0f })
					{
						const FVector2D BarCentre = Centre + FVector2D(Side * 0.2f * Radius, 0.0f);
						FSlateDrawElement::MakeBox(OutDrawElements, TextLayer + 1,
							AllottedGeometry.ToPaintGeometry(FVector2f(Bar), FSlateLayoutTransform(FVector2f(BarCentre - 0.5 * Bar))),
							&GlyphBrush, ESlateDrawEffect::None, InWidgetStyle.GetColorAndOpacityTint() * GlyphBrush.GetTint(InWidgetStyle));
					}
				}
				else
				{
					Label(Centre, TEXT("LEVEL"), KiteTouchLabel::LevelMm, TextColor);
				}
				continue;
			}
			Circle(Centre, Radius, bHeld ? &HeldBrush : &IdleBrush, ShapeLayer + 1);
			if (Button == EKiteTouchButton::Hook && Model.GetHookHoldFraction() > 0.0f)
			{
				// HOOK is held to act: a disc grows to the rim, and it fires when it gets there.
				Circle(Layout.Centre(Button), Layout.Radius(Button) * Model.GetHookHoldFraction(), &HeldBrush, ShapeLayer + 1);
			}
			FString Name = Names[Index];
			float TextMm = KiteTouchLabel::ButtonMm;
			if (Button == EKiteTouchButton::Hook)
			{
				Name = Model.GetRiderContext().bHooked ? TEXT("UNHOOK") : TEXT("HOOK IN");
				TextMm = KiteTouchLabel::HookMm;
			}
			Label(Centre, Name, TextMm, TextColor);
		}
		if (bGrabsShown)
		{
			// "BOTH" just outside the spot, on the side away from JUMP, so it never sits under a label.
			const FVector2D Away = (Layout.GrabChordCentre - Layout.Centre(EKiteTouchButton::Jump)).GetSafeNormal();
			Label(Layout.GrabChordCentre + Away * (Layout.GrabChordRadius + 1.6f * U), TEXT("BOTH"), KiteTouchLabel::BothMm, IdleHintColor);
		}
		return TextLayer + 2;
	}

private:
	static FVector2D Local(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		return FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	}

	TWeakObjectPtr<UKiteSurfTouchControls> Owner;
	FSlateRoundedBoxBrush IdleBrush = FSlateRoundedBoxBrush(FLinearColor::Black, FLinearColor::White, 1.0f);
	FSlateRoundedBoxBrush HeldBrush = IdleBrush;
	FSlateRoundedBoxBrush RingBrush = IdleBrush;
	FSlateRoundedBoxBrush KnobBrush = IdleBrush;
	FSlateRoundedBoxBrush HintBrush = IdleBrush;
	mutable FSlateRoundedBoxBrush JumpBrush = IdleBrush;
	mutable FSlateRoundedBoxBrush JumpHeldBrush = IdleBrush;
	FSlateRoundedBoxBrush ShadowBrush = IdleBrush;
	mutable FSlateRoundedBoxBrush IconBrush = IdleBrush;
	FSlateRoundedBoxBrush GlyphBrush = IdleBrush;
	FSlateRoundedBoxBrush MarkBrush = IdleBrush;
};


// ---------------------------------------------------------------------------------------------
// Injection

void KiteTouch::InjectFrame(UEnhancedPlayerInput& PlayerInput, AKiteRiderPawn& Rider, const FKiteTouchFrame& Frame)
{
	// Only what is pushed or held is injected: an action that is not injected this frame is
	// released by Enhanced Input (Completed with zero), as a key let go.
	auto Axis = [&PlayerInput](const UInputAction* Action, double Value)
	{
		if (Action && !FMath::IsNearlyZero(Value))
		{
			PlayerInput.InjectInputForAction(Action, FInputActionValue(static_cast<float>(Value)));
		}
	};
	auto Button = [&PlayerInput](const UInputAction* Action, bool bDown)
	{
		if (Action && bDown)
		{
			PlayerInput.InjectInputForAction(Action, FInputActionValue(true));
		}
	};
	Axis(Rider.GetEdgeAction(), Frame.BoardStick.X);
	Axis(Rider.GetWeightShiftAction(), Frame.BoardStick.Y);
	// The rider shapes the steer action as a gamepad stick; the touch steering is shaped already, so
	// it goes in pre-unshaped and comes out as it is (one shaping, as the motion bar has).
	Axis(Rider.GetSteerAction(), KiteTouch::UnshapeStickSteer(Frame.Steer, Rider.StickSteerDeadZone, Rider.StickSteerFullBarAt));
	Axis(Rider.GetSheetAction(), Frame.Sheet);
	Button(Rider.GetJumpAction(), Frame.bJump);
	Button(Rider.GetRotateAction(), Frame.bRotate);
	Button(Rider.GetGrabFrontAction(), Frame.bGrabFront);
	Button(Rider.GetGrabBackAction(), Frame.bGrabBack);
	Button(Rider.GetOneFootAction(), Frame.bOneFoot);
	Button(Rider.GetHookAction(), Frame.bHookPressed);
	Button(Rider.GetPassAction(), Frame.bPassPressed);
	Button(Rider.GetPauseAction(), Frame.bPausePressed);
}

void KiteTouch::DrivePowerStick(FKiteTouchModel& Model, AKiteRiderPawn& Rider, float DeltaSeconds)
{
	if (!Model.UsesPowerStick())
	{
		return;
	}
	float Target = KiteTouchSizes::RidePower;
	float Rate = KiteTouchSizes::PowerStickReturnRatePerSec;
	const bool bHeld = Model.IsPowerStickHeld();
	if (bHeld)
	{
		Target = Model.GetPowerStickBar();
		Rate = KiteTouchSizes::PowerStickRatePerSec;
	}
	else if (!Model.HasPowerReturn() || Model.GetRiderContext().bAirborne)
	{
		// Nothing asked (a ride's start, a lesson or a key has the bar), or the bar holds: in the air with
		// the thumb off it stays where it was left, and eases back once the rider has landed.
		return;
	}
	// The bar goes there as a held position (AKiteRiderPawn::SheetKite): no sheet input is held, so the
	// BAR TO MIDDLE spring has nothing to return from.
	const float Bar = FMath::FInterpConstantTo(Rider.GetCurrentSheetInput(), Target, FMath::Max(DeltaSeconds, 0.0f), Rate);
	Rider.SheetKite(Bar);
	if (!bHeld && FMath::IsNearlyEqual(Bar, Target, 1.e-3f))
	{
		Model.PowerStickArrived();
	}
}

FKiteTouchRiderContext KiteTouch::RiderContextFor(const AKiteRiderPawn& Rider)
{
	FKiteTouchRiderContext Context;
	const UBoardMovementComponent* Board = Rider.GetBoardMovement();
	Context.bAirborne = Board && Board->GetBoardState() == EBoardState::Airborne;
	Context.bHooked = Rider.IsHooked();
	Context.bBarLost = Rider.IsBarLost();
	Context.bPassAvailable = !Context.bHooked && !Context.bBarLost && (Context.bAirborne || Rider.GetRidingStance() != ETrickStance::Heelside);
	Context.ScreenBackSign = Rider.GetScreenBackSign();
	return Context;
}

// ---------------------------------------------------------------------------------------------
// The subsystem

void UKiteSurfTouchControls::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (FSlateApplication::IsInitialized())
	{
		DeviceTracker = MakeShared<FKiteInputDeviceTracker>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(DeviceTracker);
	}
}

void UKiteSurfTouchControls::Deinitialize()
{
	RemoveOverlay();
	if (DeviceTracker.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(DeviceTracker);
	}
	DeviceTracker.Reset();
	Super::Deinitialize();
}

ETickableTickType UKiteSurfTouchControls::GetTickableTickType() const
{
	return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Conditional;
}

bool UKiteSurfTouchControls::IsTickable() const
{
	return !IsTemplate() && GetLocalPlayer() != nullptr;
}

TStatId UKiteSurfTouchControls::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKiteSurfTouchControls, STATGROUP_Tickables);
}

UWorld* UKiteSurfTouchControls::GetTickableGameObjectWorld() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	return LocalPlayer ? LocalPlayer->GetWorld() : nullptr;
}

bool UKiteSurfTouchControls::IsTouchCapable()
{
#if PLATFORM_IOS || PLATFORM_ANDROID
	return true;
#else
	if (GetDefault<UInputSettings>()->bUseMouseForTouch)
	{
		return true;
	}
	return FSlateApplication::IsInitialized() && FSlateApplication::Get().IsFakingTouchEvents();
#endif
}

UKiteSurfTouchControls* UKiteSurfTouchControls::Find(const UWorld* World)
{
	const ULocalPlayer* LocalPlayer = World ? World->GetFirstLocalPlayerFromController() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<UKiteSurfTouchControls>() : nullptr;
}

void UKiteSurfTouchControls::NoteInputDevice(EKiteInputDevice Device)
{
	if (Device != EKiteInputDevice::Unknown)
	{
		LastDevice = Device;
	}
}

EKiteInputDevice UKiteSurfTouchControls::GetActiveInputDevice() const
{
	return KiteTouch::ActiveInputDevice(IsTouchCapable(), LastDevice, CVarTouchShow.GetValueOnGameThread());
}

namespace
{
	/** Boxes in the touch controls' local units on the riding HUD's Canvas (pixels). */
	TArray<FBox2D> ViewBoxesToHUDCanvas(const TArray<FBox2D>& ViewBoxes, const FVector2D& CanvasSize, const FKiteTouchLayout& Layout, const FVector4f& Insets, float PixelsPerUnit)
	{
		TArray<FBox2D> Boxes;
		for (const FBox2D& Box : ViewBoxes)
		{
			Boxes.Add(FBox2D(
				KiteTouch::ViewToHUDCanvas(Box.Min, CanvasSize, Layout.ViewSize, Insets, PixelsPerUnit),
				KiteTouch::ViewToHUDCanvas(Box.Max, CanvasSize, Layout.ViewSize, Insets, PixelsPerUnit)));
		}
		return Boxes;
	}
}

TArray<FBox2D> UKiteSurfTouchControls::GetHUDReservedBoxes(const FVector2D& CanvasSize) const
{
	const FKiteTouchLayout& Layout = Model.GetLayout();
	if (!bShown || !Layout.IsValid() || CanvasSize.X < 1.0 || CanvasSize.Y < 1.0)
	{
		return TArray<FBox2D>();
	}
	return ViewBoxesToHUDCanvas(KiteTouch::ReservedBoxes(Model), CanvasSize, Layout, LayoutInsets, LayoutPixelsPerUnit);
}

TArray<FBox2D> UKiteSurfTouchControls::GetHUDKeepOutBoxes(const FVector2D& CanvasSize) const
{
	const FKiteTouchLayout& Layout = Model.GetLayout();
	if (!bShown || !Layout.IsValid() || CanvasSize.X < 1.0 || CanvasSize.Y < 1.0)
	{
		return TArray<FBox2D>();
	}
	return ViewBoxesToHUDCanvas(KiteTouch::GaugeKeepOutBoxes(Model), CanvasSize, Layout, LayoutInsets, LayoutPixelsPerUnit);
}

void UKiteSurfTouchControls::SetKiteMode(EKiteTouchKiteMode Mode)
{
	Model.SetKiteMode(Mode);
	RecentreTilt();
}

void UKiteSurfTouchControls::SetPowerMode(EKiteTouchPowerMode Mode)
{
	Model.SetPowerMode(Mode);
}

bool UKiteSurfTouchControls::UsesPowerStick() const
{
	return Model.GetPowerMode() == EKiteTouchPowerMode::Stick && KiteTouch::ShouldShowControls(IsTouchCapable(), LastDevice, CVarTouchShow.GetValueOnGameThread());
}

void UKiteSurfTouchControls::SetTiltSensitivity(float Sensitivity)
{
	TiltBar.Sensitivity = FMath::Clamp(Sensitivity, 0.25f, 4.0f);
}

void UKiteSurfTouchControls::RecentreTilt()
{
	bTiltRecentrePending = true;
}

void UKiteSurfTouchControls::SetSimulatedTilt(TOptional<FVector2D> RollPitchDeg)
{
	SimulatedTiltDeg = RollPitchDeg;
}

void UKiteSurfTouchControls::ApplySettingsFromGameInstance()
{
	const UWorld* World = GetTickableGameObjectWorld();
	if (const UKiteSurfGameInstance* GI = World ? Cast<UKiteSurfGameInstance>(World->GetGameInstance()) : nullptr)
	{
		Model.SetKiteMode(GI->TouchKiteMode);
		Model.SetPowerMode(GI->TouchPowerMode);
		SetTiltSensitivity(GI->TiltSensitivity);
	}
	bSettingsApplied = true;
}

void UKiteSurfTouchControls::UpdateLayout(const FVector2D& LocalSize, float PixelsPerUnit)
{
	const float Scale = FMath::Max(PixelsPerUnit, 0.01f);
	const FVector2D Pixels = LocalSize * Scale;
	float PixelsPerInch = 160.0f * Scale;
	const float WidthMm = CVarTouchScreenWidthMm.GetValueOnGameThread();
	if (WidthMm > 1.0f)
	{
		PixelsPerInch = static_cast<float>(Pixels.X) / (WidthMm / 25.4f);
	}
	else
	{
#if PLATFORM_IOS || PLATFORM_ANDROID
		// The density of the view's own pixels (the engine scales it by the content scale factor).
		int32 Density = 0;
		if (FPlatformApplicationMisc::GetPhysicalScreenDensity(Density) != EScreenPhysicalAccuracy::Unknown && Density > 0)
		{
			PixelsPerInch = static_cast<float>(Density);
		}
#endif
	}
	const float UnitsPerMm = KiteTouch::UnitsPerMm(PixelsPerInch, Scale);

	FVector4f Insets(0.0f, 0.0f, 0.0f, 0.0f);
#if PLATFORM_IOS || PLATFORM_ANDROID
	if (FSlateApplication::IsInitialized())
	{
		// The notch or Dynamic Island and the home indicator, in pixels.
		const FVector4 Padding = FSlateApplication::Get().GetCachedDisplayMetricsByRef().TitleSafePaddingSize;
		Insets = FVector4f(Padding.X / Scale, Padding.Y / Scale, Padding.Z / Scale, Padding.W / Scale);
	}
#endif
	TArray<FString> Parts;
	CVarTouchSafeInsetsMm.GetValueOnGameThread().ParseIntoArrayWS(Parts);
	for (int32 Index = 0; Index < FMath::Min(Parts.Num(), 4); ++Index)
	{
		Insets[Index] = FMath::Max(Insets[Index], FCString::Atof(*Parts[Index]) * UnitsPerMm);
	}
	// II and LEVEL line up with the riding HUD's top left corner, read from its last layout (Canvas pixels).
	TOptional<FVector2D> SystemCorner;
	const UWorld* World = GetTickableGameObjectWorld();
	const ULocalPlayer* Player = GetLocalPlayer();
	const APlayerController* PC = (Player && World) ? Player->GetPlayerController(World) : nullptr;
	if (const AKiteSurfHUD* HUD = PC ? Cast<AKiteSurfHUD>(PC->GetHUD()) : nullptr)
	{
		const FKiteHUDLayout& HUDLayout = HUD->GetLayout();
		if (HUDLayout.Screen.X > 1.0 && HUDLayout.Safe.bIsValid)
		{
			SystemCorner = KiteTouch::HUDCanvasToView(HUDLayout.Safe.Min, HUDLayout.Screen, LocalSize, Insets, Scale);
		}
	}
	Model.SetLayout(KiteTouch::ComputeLayout(LocalSize, Insets, UnitsPerMm, SystemCorner));
	LayoutInsets = Insets;
	LayoutPixelsPerUnit = Scale;
}

void UKiteSurfTouchControls::EnsureOverlay()
{
	const UWorld* World = GetTickableGameObjectWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport)
	{
		return;
	}
	if (Overlay.IsValid() && OverlayViewport.Get() == Viewport)
	{
		return;
	}
	RemoveOverlay();
	Overlay = SNew(SKiteSurfTouchOverlay, this);
	Overlay->SetVisibility(EVisibility::Collapsed);
	// Under the menus (UMG adds its widgets at 10 and above), over the game.
	Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 1);
	OverlayViewport = Viewport;
}

void UKiteSurfTouchControls::RemoveOverlay()
{
	if (Overlay.IsValid())
	{
		if (UGameViewportClient* Viewport = OverlayViewport.Get())
		{
			Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
		}
	}
	Overlay.Reset();
	OverlayViewport.Reset();
}

void UKiteSurfTouchControls::SetShown(bool bInShown)
{
	if (bInShown)
	{
		EnsureOverlay();
	}
	if (bShown != bInShown)
	{
		bShown = bInShown;
		Model.ReleaseAll();
		if (bShown)
		{
			// However the phone is held when the controls come up (the ride starts, the game resumes) is level.
			RecentreTilt();
		}
	}
	if (Overlay.IsValid())
	{
		Overlay->SetVisibility(bShown ? EVisibility::Visible : EVisibility::Collapsed);
	}
}

bool UKiteSurfTouchControls::UpdateTilt(APlayerController& PC, FKiteTouchFrame& Frame)
{
	const int32 MotionSpace = GetUnifyMotionSpace();
	FVector Gravity;
	if (SimulatedTiltDeg.IsSet())
	{
		// The same path as the device: a gravity as the engine would report it for this hold.
		Gravity = KiteTilt::EngineGravityFromScreenUp(KiteTilt::ScreenUpFor(SimulatedTiltDeg->X, SimulatedTiltDeg->Y), MotionSpace);
	}
	else
	{
		Gravity = PC.GetInputVectorKeyState(EKeys::Gravity);
	}
	if (Gravity.SizeSquared() < 0.25)
	{
		// No motion sensors (a desktop), or no reading yet.
		return false;
	}
	FVector ScreenUp = KiteTilt::ScreenUpFromEngineGravity(Gravity, MotionSpace);
	const bool bWasFlipped = TiltOrientation.IsFlipped();
	TiltOrientation.Apply(ScreenUp);
	if (TiltOrientation.IsFlipped() != bWasFlipped)
	{
		// The level taken before was read in the wrong orientation's axes.
		bTiltRecentrePending = true;
	}
	if (bTiltRecentrePending || !TiltBar.IsCalibrated())
	{
		TiltBar.Calibrate(ScreenUp);
		bTiltRecentrePending = false;
	}
	// The pitch is the power only when the player has chosen it: by default the power is the board
	// stick's and tipping the phone does nothing.
	LastTiltOutput = KiteTouch::ApplyTiltToFrame(TiltBar, ScreenUp, Model.GetPowerMode(), Frame);
	LastTiltDeg = FVector2D(KiteTilt::RollDeg(ScreenUp), KiteTilt::PitchDeg(ScreenUp));
	return true;
}

void UKiteSurfTouchControls::Tick(float DeltaTime)
{
	UWorld* World = GetTickableGameObjectWorld();
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!World || !LocalPlayer || !World->IsGameWorld())
	{
		return;
	}
	if (!bSettingsApplied)
	{
		ApplySettingsFromGameInstance();
	}
	Model.bTrickButtons = CVarTouchTrickButtons.GetValueOnGameThread() != 0;

	APlayerController* PC = LocalPlayer->GetPlayerController(World);
	AKiteRiderPawn* Rider = PC ? Cast<AKiteRiderPawn>(PC->GetPawn()) : nullptr;
	if (Rider != LastRider.Get())
	{
		LastRider = Rider;
		RecentreTilt();
		// A return of the bar owed to the last rider is not asked of this one.
		Model.PowerStickArrived();
	}
	const bool bShow = Rider && !World->IsPaused() && KiteTouch::ShouldShowControls(IsTouchCapable(), LastDevice, CVarTouchShow.GetValueOnGameThread());
	if (!bShow && bShown && Rider && Model.IsJumpDown())
	{
		// The controls hide under a loading thumb (the pause menu): the load goes with them, so the
		// rider does not pop when IA_Jump is released behind the menu.
		Rider->SetLoadHeld(false);
	}
	SetShown(bShow);
	if (!bShow)
	{
		bTiltActive = false;
		return;
	}

	const UBoardMovementComponent* Board = Rider->GetBoardMovement();
	bRiderAirborne = Board && Board->GetBoardState() == EBoardState::Airborne;
	JumpCharge = bRiderAirborne ? Rider->GetTuck() : (Board ? Board->GetLoadAmount() : 0.0f);
	Model.SetRiderContext(KiteTouch::RiderContextFor(*Rider));

	// The board stick's up and down sets the bar itself (a position, not a rate through IA_Sheet).
	KiteTouch::DrivePowerStick(Model, *Rider, DeltaTime);
	BarPosition = Rider->GetCurrentSheetInput();

	Model.AdvanceTime(DeltaTime);
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	bTiltActive = Model.GetKiteMode() == EKiteTouchKiteMode::Tilt && UpdateTilt(*PC, Frame);
	if (Frame.bRecentrePressed)
	{
		RecentreTilt();
		if (AKiteSurfHUD* HUD = Cast<AKiteSurfHUD>(PC->GetHUD()))
		{
			HUD->ShowNotice(TEXT("Tilt recentred"));
		}
	}
	if (UEnhancedPlayerInput* PlayerInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput))
	{
		KiteTouch::InjectFrame(*PlayerInput, *Rider, Frame);
	}
}

// ---------------------------------------------------------------------------------------------
// Console: simulate the phone on a desktop

namespace
{
	UKiteSurfTouchControls* FindGameTouchControls()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			const UWorld* World = Context.World();
			if (World && World->IsGameWorld())
			{
				if (UKiteSurfTouchControls* Controls = UKiteSurfTouchControls::Find(World))
				{
					return Controls;
				}
			}
		}
		return nullptr;
	}

	FAutoConsoleCommand TiltCommand(
		TEXT("kitesurf.Tilt"),
		TEXT("Simulates holding the phone (the tilt bar) on a desktop, through the same path as the motion sensors: roll (right end down, deg) and pitch (top edge towards you from upright, deg; about -40 is a normal hold). The first reading is taken as level, as on the phone. Usage: kitesurf.Tilt <RollDeg> <PitchDeg> | off | recentre"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UKiteSurfTouchControls* Controls = FindGameTouchControls();
			if (!Controls)
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.Tilt: no touch controls in a game world"));
				return;
			}
			const FString First = Args.IsValidIndex(0) ? Args[0] : FString();
			if (First.Equals(TEXT("off"), ESearchCase::IgnoreCase))
			{
				Controls->SetSimulatedTilt(TOptional<FVector2D>());
			}
			else if (First.Equals(TEXT("recentre"), ESearchCase::IgnoreCase))
			{
				Controls->RecentreTilt();
			}
			else
			{
				const float Roll = FCString::Atof(*First);
				const float Pitch = Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : KiteTilt::DefaultHoldPitchDeg;
				Controls->SetSimulatedTilt(FVector2D(Roll, Pitch));
			}
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.Tilt %s"), *FString::Join(Args, TEXT(" ")));
		}));

	FAutoConsoleCommand TouchCommand(
		TEXT("kitesurf.Touch"),
		TEXT("Puts a finger on the screen: X and Y are fractions of the game view (0,0 top left). It goes in through Slate's touch input (FSlateApplication::OnTouchStarted / Moved / Ended), as a finger on the phone does, so it reaches whatever widget is on top: the touch controls, or a menu. Use finger ids from 1 (0 is the mouse when it fakes touch); several ids at once are several fingers. Add 'direct' to skip Slate and press the touch controls' model. Usage: kitesurf.Touch <FingerId> <down|move|up> <X 0..1> <Y 0..1> [direct]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UKiteSurfTouchControls* Controls = FindGameTouchControls();
			if (!Controls || Args.Num() < 4)
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.Touch: needs touch controls and <FingerId> <down|move|up> <X> <Y>"));
				return;
			}
			FKiteTouchModel& Model = Controls->GetModel();
			const FVector2D View = Model.GetLayout().ViewSize;
			const int32 Finger = FCString::Atoi(*Args[0]);
			const FVector2D At(FCString::Atof(*Args[2]) * View.X, FCString::Atof(*Args[3]) * View.Y);
			const bool bDown = Args[1].Equals(TEXT("down"), ESearchCase::IgnoreCase);
			const bool bMove = Args[1].Equals(TEXT("move"), ESearchCase::IgnoreCase);
			const bool bDirect = Args.IsValidIndex(4) && Args[4].Equals(TEXT("direct"), ESearchCase::IgnoreCase);

			const UWorld* World = Controls->GetTickableGameObjectWorld();
			const UGameViewportClient* ViewportClient = World ? World->GetGameViewport() : nullptr;
			const TSharedPtr<SWindow> Window = ViewportClient ? ViewportClient->GetWindow() : nullptr;
			const FGeometry* Geometry = Controls->GetOverlayGeometry();
			bool bHandled = false;
			FString Route = TEXT("model");
			if (!bDirect && FSlateApplication::IsInitialized() && Window.IsValid() && Geometry)
			{
				FSlateApplication& App = FSlateApplication::Get();
				const FVector2D Screen = FVector2D(Geometry->LocalToAbsolute(FVector2f(At)));
				const FPlatformUserId User = FSlateApplicationBase::SlateAppPrimaryPlatformUser;
				const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
				Route = FString::Printf(TEXT("Slate at screen (%.0f, %.0f)"), Screen.X, Screen.Y);
				if (bDown)
				{
					bHandled = App.OnTouchStarted(Window->GetNativeWindow(), Screen, 1.0f, Finger, User, Device);
				}
				else if (bMove)
				{
					bHandled = App.OnTouchMoved(Screen, 1.0f, Finger, User, Device);
				}
				else
				{
					bHandled = App.OnTouchEnded(Screen, Finger, User, Device);
				}
			}
			else if (bDown)
			{
				Controls->NoteInputDevice(EKiteInputDevice::Touch);
				bHandled = Model.PointerDown(Finger, At);
			}
			else if (bMove)
			{
				bHandled = Model.PointerMove(Finger, At);
			}
			else
			{
				bHandled = Model.PointerUp(Finger, At);
			}
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.Touch %s at view (%.0f, %.0f) of (%.0f, %.0f) via %s: handled %d; jump %d, power stick %.2f held %d, board stick (%.2f, %.2f) %s%s"),
				*FString::Join(Args, TEXT(" ")), At.X, At.Y, View.X, View.Y, *Route, bHandled ? 1 : 0,
				Model.IsJumpDown() ? 1 : 0, Model.GetPowerStickBar(), Model.IsPowerStickHeld() ? 1 : 0,
				Model.GetBoardStick().GetValue().X, Model.GetBoardStick().GetValue().Y,
				Model.GetBoardStick().IsActive() ? TEXT("active") : TEXT("idle"), Model.IsBoardStickTrick() ? TEXT(" (trick)") : TEXT(""));
		}));

	FAutoConsoleCommand TouchDeviceCommand(
		TEXT("kitesurf.Touch.Device"),
		TEXT("Sets the device the player used last, as touching, a key or a gamepad button would (gamepad hides the touch controls; the lesson hints follow it). Usage: kitesurf.Touch.Device <touch|gamepad|keyboard>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UKiteSurfTouchControls* Controls = FindGameTouchControls();
			const FString Name = Args.IsValidIndex(0) ? Args[0] : FString();
			const EKiteInputDevice Device = Name.StartsWith(TEXT("t"), ESearchCase::IgnoreCase) ? EKiteInputDevice::Touch
				: Name.StartsWith(TEXT("g"), ESearchCase::IgnoreCase) || Name.StartsWith(TEXT("p"), ESearchCase::IgnoreCase) ? EKiteInputDevice::Gamepad
				: Name.StartsWith(TEXT("k"), ESearchCase::IgnoreCase) ? EKiteInputDevice::KeyboardMouse : EKiteInputDevice::Unknown;
			if (!Controls || Device == EKiteInputDevice::Unknown)
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.Touch.Device: needs touch controls and touch, gamepad or keyboard"));
				return;
			}
			Controls->NoteInputDevice(Device);
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.Touch.Device %s"), *Name);
		}));

	FAutoConsoleCommand TouchKiteCommand(
		TEXT("kitesurf.TouchKite"),
		TEXT("How the kite is flown with touch controls: tilt (the phone as the bar) or drag (a stick under the right thumb). Usage: kitesurf.TouchKite <tilt|drag>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UKiteSurfTouchControls* Controls = FindGameTouchControls())
			{
				const bool bDrag = Args.IsValidIndex(0) && Args[0].Equals(TEXT("drag"), ESearchCase::IgnoreCase);
				Controls->SetKiteMode(bDrag ? EKiteTouchKiteMode::Drag : EKiteTouchKiteMode::Tilt);
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.TouchKite %s"), bDrag ? TEXT("drag") : TEXT("tilt"));
			}
		}));

	FAutoConsoleCommand TouchPowerCommand(
		TEXT("kitesurf.TouchPower"),
		TEXT("Where the bar's power comes from with touch controls: stick (the board stick's up and down: down is the bar in, the centre and a thumb off it the riding power; the default) or tilt (the phone's pitch). Usage: kitesurf.TouchPower <stick|tilt>"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (UKiteSurfTouchControls* Controls = FindGameTouchControls())
			{
				const bool bTilt = Args.IsValidIndex(0) && Args[0].Equals(TEXT("tilt"), ESearchCase::IgnoreCase);
				Controls->SetPowerMode(bTilt ? EKiteTouchPowerMode::Tilt : EKiteTouchPowerMode::Stick);
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.TouchPower %s"), bTilt ? TEXT("tilt") : TEXT("stick"));
			}
		}));

	FAutoConsoleCommand TouchStickCommand(
		TEXT("kitesurf.TouchStick"),
		TEXT("Works the board stick with a finger, through Slate as kitesurf.Touch does: X and Y are the stick's deflection, -1..1 of its throw from the fixed base (x right; y up, so -1 is pulled down: the bar fully in with the power on the stick). Puts the finger down if it is not on the stick, else moves it; 'up' lifts it. Usage: kitesurf.TouchStick <x> <y> | up [FingerId, default 9]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UKiteSurfTouchControls* Controls = FindGameTouchControls();
			if (!Controls || Args.Num() < 1 || !Controls->GetModel().GetLayout().IsValid())
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.TouchStick: needs touch controls with a layout and <x> <y> | up"));
				return;
			}
			const FKiteTouchModel& Model = Controls->GetModel();
			const FKiteTouchLayout& Layout = Model.GetLayout();
			const bool bUp = Args[0].Equals(TEXT("up"), ESearchCase::IgnoreCase);
			const FString Finger = Args.IsValidIndex(bUp ? 1 : 2) ? Args[bUp ? 1 : 2] : FString(TEXT("9"));
			FVector2D At = Layout.BoardStickHome + Model.GetBoardStick().GetOffset();
			if (!bUp)
			{
				const FVector2D Stick(FCString::Atof(*Args[0]), Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 0.0f);
				At = Layout.BoardStickHome + FVector2D(Stick.X, -Stick.Y) * Layout.StickRadius;
			}
			const FVector2D Frac = At / Layout.ViewSize;
			const TCHAR* What = bUp ? TEXT("up") : (Model.GetBoardStick().IsActive() ? TEXT("move") : TEXT("down"));
			IConsoleManager::Get().ProcessUserConsoleInput(*FString::Printf(TEXT("kitesurf.Touch %s %s %.4f %.4f"), *Finger, What, Frac.X, Frac.Y), *GLog, nullptr);
		}));

	FAutoConsoleCommand TouchButtonCommand(
		TEXT("kitesurf.TouchButton"),
		TEXT("Puts a finger on a touch button's centre (or the spot between the grabs for 'both'), through Slate as kitesurf.Touch does, so a desktop run can press the trick buttons wherever the layout puts them. A hidden button is not there to press: the touch falls through. Usage: kitesurf.TouchButton <jump|grabf|grabb|both|onefoot|pass|hook|pause|level> <down|up> [FingerId, default 7]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UKiteSurfTouchControls* Controls = FindGameTouchControls();
			if (!Controls || Args.Num() < 2)
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.TouchButton: needs touch controls and <button> <down|up>"));
				return;
			}
			const FKiteTouchLayout& Layout = Controls->GetModel().GetLayout();
			struct FNamed { const TCHAR* Name; EKiteTouchButton Button; };
			const FNamed Named[] = {
				{ TEXT("jump"), EKiteTouchButton::Jump }, { TEXT("grabf"), EKiteTouchButton::GrabFront }, { TEXT("grabb"), EKiteTouchButton::GrabBack },
				{ TEXT("onefoot"), EKiteTouchButton::OneFoot }, { TEXT("pass"), EKiteTouchButton::Pass }, { TEXT("hook"), EKiteTouchButton::Hook },
				{ TEXT("pause"), EKiteTouchButton::Pause }, { TEXT("level"), EKiteTouchButton::Recentre },
			};
			TOptional<FVector2D> At;
			if (Args[0].Equals(TEXT("both"), ESearchCase::IgnoreCase))
			{
				At = Layout.GrabChordCentre;
			}
			for (const FNamed& Entry : Named)
			{
				if (Args[0].Equals(Entry.Name, ESearchCase::IgnoreCase))
				{
					At = Layout.Centre(Entry.Button);
				}
			}
			if (!At.IsSet() || !Layout.IsValid())
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.TouchButton: unknown button '%s' or no layout yet"), *Args[0]);
				return;
			}
			const FString Finger = Args.IsValidIndex(2) ? Args[2] : FString(TEXT("7"));
			const FVector2D Frac = At.GetValue() / Layout.ViewSize;
			IConsoleManager::Get().ProcessUserConsoleInput(*FString::Printf(TEXT("kitesurf.Touch %s %s %.4f %.4f"), *Finger, *Args[1], Frac.X, Frac.Y), *GLog, nullptr);
		}));

	FAutoConsoleCommand TouchStateCommand(
		TEXT("kitesurf.TouchState"),
		TEXT("Logs the touch controls in one line: shown, last device, the tilt (hold and output), the buttons, and the rider's steer and bar."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			UKiteSurfTouchControls* Controls = FindGameTouchControls();
			if (!Controls)
			{
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.TouchState: no touch controls"));
				return;
			}
			const FKiteTouchModel& Model = Controls->GetModel();
			// A button's centre as fractions of the view, as kitesurf.Touch takes them.
			auto Frac = [&Model](EKiteTouchButton Button)
			{
				const FVector2D View = Model.GetLayout().ViewSize;
				return View.X > 0.0 && View.Y > 0.0 ? Model.GetLayout().Centre(Button) / View : FVector2D::ZeroVector;
			};
			const UWorld* World = Controls->GetTickableGameObjectWorld();
			const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			const AKiteRiderPawn* Rider = PC ? Cast<AKiteRiderPawn>(PC->GetPawn()) : nullptr;
			const UBoardMovementComponent* Board = Rider ? Rider->GetBoardMovement() : nullptr;
			// The trick buttons: which show, which are held (s = shown, h = held), and the trick stick.
			FString Tricks;
			static const TCHAR* TrickNames[] = { TEXT("grabf"), TEXT("grabb"), TEXT("onefoot"), TEXT("pass"), TEXT("hook") };
			const EKiteTouchButton TrickButtons[] = { EKiteTouchButton::GrabFront, EKiteTouchButton::GrabBack, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass, EKiteTouchButton::Hook };
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(TrickButtons); ++Index)
			{
				const EKiteTouchButton Button = TrickButtons[Index];
				Tricks += FString::Printf(TEXT(" %s=%s%s@(%.3f, %.3f)"), TrickNames[Index], Model.IsButtonShown(Button) ? TEXT("s") : TEXT("-"), Model.IsHeld(Button) ? TEXT("h") : TEXT(""), Frac(Button).X, Frac(Button).Y);
			}
			const FVector2D View = Model.GetLayout().ViewSize;
			const FVector2D Both = View.X > 0.0 && View.Y > 0.0 ? Model.GetLayout().GrabChordCentre / View : FVector2D::ZeroVector;
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.TouchState shown=%d device=%d kite=%s tilt=%d hold=(%.1f, %.1f) out=(%.2f, %.2f) jump=%d board=(%.2f, %.2f) layout=%.0fx%.0f %.2f u/mm pause@(%.3f, %.3f) level@(%.3f, %.3f) jump@(%.3f, %.3f) | tricks=%d trickstick=%d both@(%.3f, %.3f)%s | rider steer=%.2f sheet=%.2f load=%d edge=%.2f weight=%.2f rotate=%d hooked=%d | power=%s powerstick=%.2f powerheld=%d return=%d boardstick@(%.3f, %.3f) bar=%.2f"),
				Controls->AreControlsShown() ? 1 : 0, static_cast<int32>(Controls->GetLastInputDevice()),
				Controls->GetKiteMode() == EKiteTouchKiteMode::Drag ? TEXT("drag") : TEXT("tilt"), Controls->IsTiltActive() ? 1 : 0,
				Controls->GetLastTiltDeg().X, Controls->GetLastTiltDeg().Y, Controls->GetLastTiltOutput().X, Controls->GetLastTiltOutput().Y,
				Model.IsHeld(EKiteTouchButton::Jump) ? 1 : 0, Model.GetBoardStick().GetValue().X, Model.GetBoardStick().GetValue().Y,
				Model.GetLayout().ViewSize.X, Model.GetLayout().ViewSize.Y, Model.GetLayout().UnitsPerMm,
				Frac(EKiteTouchButton::Pause).X, Frac(EKiteTouchButton::Pause).Y, Frac(EKiteTouchButton::Recentre).X, Frac(EKiteTouchButton::Recentre).Y, Frac(EKiteTouchButton::Jump).X, Frac(EKiteTouchButton::Jump).Y,
				Model.bTrickButtons ? 1 : 0, Model.IsBoardStickTrick() ? 1 : 0, Both.X, Both.Y, *Tricks,
				Rider ? Rider->GetCurrentSteerInput() : 0.0f, Rider ? Rider->GetCurrentSheetInput() : 0.0f,
				Board && Board->IsLoadHeld() ? 1 : 0, Board ? Board->GetEdgeInput() : 0.0f, Board ? Board->GetWeightShift() : 0.0f,
				Rider && Rider->IsRotateHeld() ? 1 : 0, Rider && Rider->IsHooked() ? 1 : 0,
				Controls->GetPowerMode() == EKiteTouchPowerMode::Tilt ? TEXT("tilt") : TEXT("stick"), Model.GetPowerStickBar(), Model.IsPowerStickHeld() ? 1 : 0, Model.HasPowerReturn() ? 1 : 0,
				View.X > 0.0 ? Model.GetLayout().BoardStickHome.X / View.X : 0.0, View.Y > 0.0 ? Model.GetLayout().BoardStickHome.Y / View.Y : 0.0,
				Controls->GetBarPosition());
		}));
}
