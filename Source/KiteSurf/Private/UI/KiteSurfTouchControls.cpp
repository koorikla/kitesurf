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
		0,
		TEXT("Shows the rotate and grab touch buttons (1). Off until their layout is tuned on a device."));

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
		const int32 TextLayer = LayerId + 1;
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
			const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(6, FMath::RoundToInt(HeightMm * U * 0.75f)));
			const FVector2D Size = FontMeasure->Measure(Text, Font);
			const FVector2D TopLeft = Centre - Size * 0.5;
			const float Shadow = FMath::Max(1.0f, 0.15f * U);
			FSlateDrawElement::MakeText(OutDrawElements, TextLayer, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(TopLeft + FVector2D(Shadow, Shadow)))), Text, Font, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.6f));
			FSlateDrawElement::MakeText(OutDrawElements, TextLayer + 1, AllottedGeometry.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(TopLeft))), Text, Font, ESlateDrawEffect::None, Color);
		};
		const FLinearColor TextColor(1.0f, 1.0f, 1.0f, 0.95f);
		const FLinearColor IdleHintColor(1.0f, 1.0f, 1.0f, 0.55f);

		auto DrawStick = [&](const FKiteTouchStick& Stick, const FVector2D& Home, const TCHAR* Name)
		{
			const float R = Layout.StickRadius;
			if (Stick.IsActive())
			{
				Circle(Stick.GetOrigin(), R, &RingBrush, ShapeLayer);
				Circle(Stick.GetKnob(), 0.45f * R, &KnobBrush, ShapeLayer + 1);
			}
			else
			{
				Circle(Home, R, &HintBrush, ShapeLayer);
				Circle(Home, 0.45f * R, &HintBrush, ShapeLayer + 1);
				Label(Home, Name, 2.0f, IdleHintColor);
			}
		};
		DrawStick(Model.GetBoardStick(), Layout.BoardStickHome, TEXT("BOARD"));
		if (Model.GetKiteMode() == EKiteTouchKiteMode::Drag)
		{
			DrawStick(Model.GetKiteStick(), Layout.KiteStickHome, TEXT("KITE"));
		}

		static const TCHAR* Names[] = { TEXT("JUMP"), TEXT("ROTATE"), TEXT("GRAB"), TEXT("II"), TEXT("LEVEL") };
		for (int32 Index = 0; Index < static_cast<int32>(EKiteTouchButton::Count); ++Index)
		{
			const EKiteTouchButton Button = static_cast<EKiteTouchButton>(Index);
			if (!Model.IsButtonShown(Button))
			{
				continue;
			}
			const bool bHeld = Model.IsHeld(Button);
			Circle(Layout.Centre(Button), Layout.Radius(Button), bHeld ? &HeldBrush : &IdleBrush, ShapeLayer);
			FString Name = Names[Index];
			float TextMm = 2.0f;
			if (Button == EKiteTouchButton::Jump)
			{
				Name = Controls->IsRiderAirborne() ? TEXT("TUCK") : (bHeld ? TEXT("LOAD") : TEXT("JUMP"));
				TextMm = 3.0f;
			}
			else if (Button == EKiteTouchButton::Pause)
			{
				TextMm = 2.6f;
			}
			Label(Layout.Centre(Button), Name, TextMm, TextColor);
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
};

// ---------------------------------------------------------------------------------------------
// Injection

void KiteTouch::InjectFrame(UEnhancedPlayerInput& PlayerInput, const AKiteRiderPawn& Rider, const FKiteTouchFrame& Frame)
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
	Button(Rider.GetGrabBackAction(), Frame.bGrab);
	Button(Rider.GetPauseAction(), Frame.bPausePressed);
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

TArray<FBox2D> UKiteSurfTouchControls::GetHUDReservedBoxes(const FVector2D& CanvasSize) const
{
	TArray<FBox2D> Boxes;
	const FKiteTouchLayout& Layout = Model.GetLayout();
	if (!bShown || !Layout.IsValid() || CanvasSize.X < 1.0 || CanvasSize.Y < 1.0)
	{
		return Boxes;
	}
	for (const FBox2D& Box : KiteTouch::ReservedBoxes(Model))
	{
		Boxes.Add(FBox2D(
			KiteTouch::ViewToHUDCanvas(Box.Min, CanvasSize, Layout.ViewSize, LayoutInsets, LayoutPixelsPerUnit),
			KiteTouch::ViewToHUDCanvas(Box.Max, CanvasSize, Layout.ViewSize, LayoutInsets, LayoutPixelsPerUnit)));
	}
	return Boxes;
}

void UKiteSurfTouchControls::SetKiteMode(EKiteTouchKiteMode Mode)
{
	Model.SetKiteMode(Mode);
	RecentreTilt();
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
	// The free stretch of the top edge between the riding HUD's corner gauges, read from the HUD's
	// last layout (Canvas pixels).
	TOptional<FVector2D> TopBand;
	const UWorld* World = GetTickableGameObjectWorld();
	const ULocalPlayer* Player = GetLocalPlayer();
	const APlayerController* PC = (Player && World) ? Player->GetPlayerController(World) : nullptr;
	if (const AKiteSurfHUD* HUD = PC ? Cast<AKiteSurfHUD>(PC->GetHUD()) : nullptr)
	{
		const FKiteHUDLayout& HUDLayout = HUD->GetLayout();
		if (HUDLayout.Screen.X > 1.0 && HUDLayout.CentreRight > HUDLayout.CentreLeft)
		{
			const FVector2D Left = KiteTouch::HUDCanvasToView(FVector2D(HUDLayout.CentreLeft, 0.0), HUDLayout.Screen, LocalSize, Insets, Scale);
			const FVector2D Right = KiteTouch::HUDCanvasToView(FVector2D(HUDLayout.CentreRight, 0.0), HUDLayout.Screen, LocalSize, Insets, Scale);
			TopBand = FVector2D(Left.X, Right.X);
		}
	}
	Model.SetLayout(KiteTouch::ComputeLayout(LocalSize, Insets, UnitsPerMm, TopBand));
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
	Frame.Steer = TiltBar.GetSteer(ScreenUp);
	Frame.Sheet = TiltBar.GetSheet(ScreenUp);
	LastTiltDeg = FVector2D(KiteTilt::RollDeg(ScreenUp), KiteTilt::PitchDeg(ScreenUp));
	LastTiltOutput = FVector2D(Frame.Steer, Frame.Sheet);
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
	}
	const bool bShow = Rider && !World->IsPaused() && KiteTouch::ShouldShowControls(IsTouchCapable(), LastDevice, CVarTouchShow.GetValueOnGameThread());
	SetShown(bShow);
	if (!bShow)
	{
		bTiltActive = false;
		return;
	}

	const UBoardMovementComponent* Board = Rider->GetBoardMovement();
	bRiderAirborne = Board && Board->GetBoardState() == EBoardState::Airborne;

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
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.Touch %s at view (%.0f, %.0f) of (%.0f, %.0f) via %s: handled %d; jump held %d, board stick %s"),
				*FString::Join(Args, TEXT(" ")), At.X, At.Y, View.X, View.Y, *Route, bHandled ? 1 : 0,
				Model.IsHeld(EKiteTouchButton::Jump) ? 1 : 0, Model.GetBoardStick().IsActive() ? TEXT("active") : TEXT("idle"));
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
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.TouchState shown=%d device=%d kite=%s tilt=%d hold=(%.1f, %.1f) out=(%.2f, %.2f) jump=%d board=(%.2f, %.2f) layout=%.0fx%.0f %.2f u/mm pause@(%.3f, %.3f) level@(%.3f, %.3f) jump@(%.3f, %.3f) | rider steer=%.2f sheet=%.2f load=%d edge=%.2f weight=%.2f"),
				Controls->AreControlsShown() ? 1 : 0, static_cast<int32>(Controls->GetLastInputDevice()),
				Controls->GetKiteMode() == EKiteTouchKiteMode::Drag ? TEXT("drag") : TEXT("tilt"), Controls->IsTiltActive() ? 1 : 0,
				Controls->GetLastTiltDeg().X, Controls->GetLastTiltDeg().Y, Controls->GetLastTiltOutput().X, Controls->GetLastTiltOutput().Y,
				Model.IsHeld(EKiteTouchButton::Jump) ? 1 : 0, Model.GetBoardStick().GetValue().X, Model.GetBoardStick().GetValue().Y,
				Model.GetLayout().ViewSize.X, Model.GetLayout().ViewSize.Y, Model.GetLayout().UnitsPerMm,
				Frac(EKiteTouchButton::Pause).X, Frac(EKiteTouchButton::Pause).Y, Frac(EKiteTouchButton::Recentre).X, Frac(EKiteTouchButton::Recentre).Y, Frac(EKiteTouchButton::Jump).X, Frac(EKiteTouchButton::Jump).Y,
				Rider ? Rider->GetCurrentSteerInput() : 0.0f, Rider ? Rider->GetCurrentSheetInput() : 0.0f,
				Board && Board->IsLoadHeld() ? 1 : 0, Board ? Board->GetEdgeInput() : 0.0f, Board ? Board->GetWeightShift() : 0.0f);
		}));
}
