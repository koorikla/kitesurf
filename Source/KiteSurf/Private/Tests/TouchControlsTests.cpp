#include "Misc/AutomationTest.h"
#include "UI/KiteSurfTouchInput.h"
#include "UI/KiteSurfTouchControls.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfSaveGame.h"
#include "KiteRiderPawn.h"
#include "KiteSurfGameMode.h"
#include "BoardMovementComponent.h"
#include "EnhancedPlayerInput.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/InputSettings.h"
#include "Engine/World.h"

#if WITH_DEV_AUTOMATION_TESTS

// The phone's controls (UKiteSurfTouchControls): the tilt bar's mapping from the hold to steer and
// power, the on-screen controls' sticks, buttons and layout, when they show, and the injection
// into the rider's Enhanced Input actions. The tilt mapping and layout are pure; the injection test
// runs the rider's real input component through a player controller.

namespace TouchTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** An iPhone 17 Pro in landscape, in points (2622 x 1206 px at 3 px per point, 460 ppi), Dynamic Island on the left. */
	const FVector2D PhoneView(874.0f, 402.0f);
	const FVector4f PhoneInsets(59.0f, 0.0f, 59.0f, 21.0f);
	const float PhoneUnitsPerMm = KiteTouch::UnitsPerMm(460.0f, 3.0f);
	const float PhonePixelsPerUnit = 3.0f;

	/** A 13-inch iPad in landscape, in points (2752 x 2064 px at 2 px per point, 264 ppi). */
	const FVector2D TabletView(1376.0f, 1032.0f);
	const FVector4f TabletInsets(0.0f, 24.0f, 0.0f, 20.0f);
	const float TabletUnitsPerMm = KiteTouch::UnitsPerMm(264.0f, 2.0f);
	const float TabletPixelsPerUnit = 2.0f;

	FKiteTouchLayout PhoneLayout()
	{
		return KiteTouch::ComputeLayout(PhoneView, PhoneInsets, PhoneUnitsPerMm);
	}

	const EKiteTouchButton AllButtons[] = { EKiteTouchButton::Jump, EKiteTouchButton::GrabFront, EKiteTouchButton::GrabBack, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass, EKiteTouchButton::Hook, EKiteTouchButton::Pause, EKiteTouchButton::Recentre };
	const EKiteTouchButton TrickButtons[] = { EKiteTouchButton::GrabFront, EKiteTouchButton::GrabBack, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass, EKiteTouchButton::Hook };

	/** The shortest distance from a point to a box (0 inside). */
	double DistanceToBox(const FVector2D& Point, const FBox2D& Box)
	{
		const FVector2D Nearest(FMath::Clamp(Point.X, Box.Min.X, Box.Max.X), FMath::Clamp(Point.Y, Box.Min.Y, Box.Max.Y));
		return FVector2D::Distance(Point, Nearest);
	}

	/** HOOK is for the water, the grabs and the one-footer for the air: they never show together, so HOOK may take the one-footer's place. */
	bool NeverShownTogether(EKiteTouchButton A, EKiteTouchButton B)
	{
		auto AirOnly = [](EKiteTouchButton Button) { return Button == EKiteTouchButton::GrabFront || Button == EKiteTouchButton::GrabBack || Button == EKiteTouchButton::OneFoot; };
		return (A == EKiteTouchButton::Hook && AirOnly(B)) || (B == EKiteTouchButton::Hook && AirOnly(A));
	}

	FKiteTouchRiderContext OnTheWater(bool bHooked = true, bool bPassAvailable = false)
	{
		FKiteTouchRiderContext Context;
		Context.bAirborne = false;
		Context.bHooked = bHooked;
		Context.bPassAvailable = bPassAvailable;
		return Context;
	}

	/** The thumb at this much of the JUMP stick's throw below (above, negative) JUMP's centre. */
	FVector2D JumpAt(const FKiteTouchLayout& L, float Travel)
	{
		return L.Centre(EKiteTouchButton::Jump) + FVector2D(0.0f, Travel * L.PowerStickRadius);
	}

	/** A thumb put down on JUMP's centre and slid this much of the stick's throw down (up, negative). */
	void PullJump(FKiteTouchModel& Model, int32 Pointer, float Travel)
	{
		const FKiteTouchLayout& L = Model.GetLayout();
		Model.PointerDown(Pointer, L.Centre(EKiteTouchButton::Jump));
		Model.PointerMove(Pointer, JumpAt(L, Travel));
	}

	FKiteTouchRiderContext InTheAir(bool bHooked = true)
	{
		FKiteTouchRiderContext Context;
		Context.bAirborne = true;
		Context.bHooked = bHooked;
		Context.bPassAvailable = !bHooked;
		return Context;
	}
}

// ---------------------------------------------------------------------------------------------
// Sticks

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchStickDeadzone, "KiteSurf.Touch.StickDeadzoneAndClamp", TouchTest::Flags)

bool FKiteSurfTouchStickDeadzone::RunTest(const FString& Parameters)
{
	const float R = 100.0f;
	const float Dead = 0.12f;
	TestTrue(TEXT("A thumb resting near where it landed reads nothing"), KiteTouch::StickValue(FVector2D(8.0f, -6.0f), R, Dead).IsZero());
	TestNearlyEqual(TEXT("At the rim, full right"), static_cast<float>(KiteTouch::StickValue(FVector2D(R, 0.0f), R, Dead).X), 1.0f, 1e-4f);
	TestNearlyEqual(TEXT("Past the rim, still full"), static_cast<float>(KiteTouch::StickValue(FVector2D(3.0f * R, 0.0f), R, Dead).Size()), 1.0f, 1e-4f);
	TestTrue(TEXT("Thumb up the screen (y down) is stick up"), KiteTouch::StickValue(FVector2D(0.0f, -R), R, Dead).Y > 0.99f);
	TestTrue(TEXT("Thumb down the screen is stick down"), KiteTouch::StickValue(FVector2D(0.0f, R), R, Dead).Y < -0.99f);
	// Ramps from zero at the deadzone's edge, not from the deadzone's value.
	const float JustOut = static_cast<float>(KiteTouch::StickValue(FVector2D(Dead * R + 1.0f, 0.0f), R, Dead).X);
	TestTrue(FString::Printf(TEXT("Just outside the deadzone is small (%.3f)"), JustOut), JustOut > 0.0f && JustOut < 0.03f);
	TestNearlyEqual(TEXT("Halfway past the deadzone is half"), static_cast<float>(KiteTouch::StickValue(FVector2D((Dead + 0.5f * (1.0f - Dead)) * R, 0.0f), R, Dead).X), 0.5f, 1e-3f);
	// Radial: a diagonal keeps its direction, it is not clipped to an axis.
	const FVector2D Diagonal = KiteTouch::StickValue(FVector2D(0.5f * R, -0.5f * R), R, Dead);
	TestNearlyEqual(TEXT("A diagonal keeps equal parts"), static_cast<float>(Diagonal.X), static_cast<float>(Diagonal.Y), 1e-4f);
	TestNearlyEqual(TEXT("and its length"), static_cast<float>(Diagonal.Size()), (0.70711f - Dead) / (1.0f - Dead), 1e-3f);
	TestTrue(TEXT("A zero radius reads nothing"), KiteTouch::StickValue(FVector2D(10.0f, 10.0f), 0.0f, Dead).IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchStickFloats, "KiteSurf.Touch.FloatingStickFollowsTheThumb", TouchTest::Flags)

bool FKiteSurfTouchStickFloats::RunTest(const FString& Parameters)
{
	FKiteTouchStick Stick;
	Stick.Radius = 50.0f;
	TestTrue(TEXT("Idle, it reads nothing"), Stick.GetValue().IsZero());
	Stick.Begin(3, FVector2D(200.0f, 300.0f));
	TestTrue(TEXT("It centres where the thumb lands"), Stick.GetValue().IsZero() && Stick.GetOrigin().Equals(FVector2D(200.0f, 300.0f)));
	Stick.Move(FVector2D(300.0f, 300.0f));
	TestNearlyEqual(TEXT("Dragged past the rim, full right"), static_cast<float>(Stick.GetValue().X), 1.0f, 1e-4f);
	TestTrue(TEXT("and the base follows the thumb to stay a radius behind it"), Stick.GetOrigin().Equals(FVector2D(250.0f, 300.0f), 1e-3));
	TestTrue(TEXT("The knob stays on the rim"), Stick.GetKnob().Equals(FVector2D(300.0f, 300.0f), 1e-3));
	Stick.Move(FVector2D(220.0f, 300.0f));
	TestTrue(FString::Printf(TEXT("Coming back reverses at once (%.2f)"), Stick.GetValue().X), Stick.GetValue().X < -0.5f);
	Stick.End();
	TestTrue(TEXT("Lifted, it reads nothing"), !Stick.IsActive() && Stick.GetValue().IsZero());
	return true;
}

// ---------------------------------------------------------------------------------------------
// Layout

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchLayoutSafeArea, "KiteSurf.Touch.LayoutStaysInTheSafeArea", TouchTest::Flags)

bool FKiteSurfTouchLayoutSafeArea::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	for (int32 Case = 0; Case < 3; ++Case)
	{
		// The Dynamic Island on the left, on the right, and an iPad.
		const FVector2D View = Case == 2 ? TabletView : PhoneView;
		const FVector4f Insets = Case == 0 ? PhoneInsets : (Case == 1 ? FVector4f(0.0f, 0.0f, 59.0f, 21.0f) : TabletInsets);
		const float U = Case == 2 ? TabletUnitsPerMm : PhoneUnitsPerMm;
		const FKiteTouchLayout L = KiteTouch::ComputeLayout(View, Insets, U);
		const FString Name = Case == 0 ? TEXT("phone, island left") : (Case == 1 ? TEXT("phone, island right") : TEXT("tablet"));

		TestNearlyEqual(*FString::Printf(TEXT("%s: the safe area starts after the left inset"), *Name), static_cast<float>(L.Safe.Min.X), Insets.X, 1e-3f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: and ends above the home indicator"), *Name), static_cast<float>(L.Safe.Max.Y), static_cast<float>(View.Y) - Insets.W, 1e-3f);
		for (int32 A = 0; A < UE_ARRAY_COUNT(AllButtons); ++A)
		{
			const EKiteTouchButton Button = AllButtons[A];
			const FVector2D C = L.Centre(Button);
			const float R = L.Radius(Button);
			const bool bInside = C.X - R >= L.Safe.Min.X - 1e-3 && C.X + R <= L.Safe.Max.X + 1e-3 && C.Y - R >= L.Safe.Min.Y - 1e-3 && C.Y + R <= L.Safe.Max.Y + 1e-3;
			TestTrue(*FString::Printf(TEXT("%s: button %d is inside the safe area"), *Name, A), bInside);
			TestTrue(*FString::Printf(TEXT("%s: button %d is at least Apple's 44 pt target (%.1f mm)"), *Name, A, 2.0f * R / U), 2.0f * R / U >= KiteTouchSizes::MinTargetMm - 1e-3f);
			for (int32 B = A + 1; B < UE_ARRAY_COUNT(AllButtons); ++B)
			{
				if (NeverShownTogether(Button, AllButtons[B]))
				{
					continue;
				}
				const float Apart = static_cast<float>(FVector2D::Distance(C, L.Centre(AllButtons[B])));
				TestTrue(*FString::Printf(TEXT("%s: buttons %d and %d do not overlap"), *Name, A, B), Apart >= R + L.Radius(AllButtons[B]));
			}
		}
		const FVector2D Jump = L.Centre(EKiteTouchButton::Jump);
		TestTrue(*FString::Printf(TEXT("%s: JUMP is under the right thumb"), *Name), Jump.X > 0.75 * View.X && Jump.Y > 0.6 * View.Y);
		for (const EKiteTouchButton Trick : TrickButtons)
		{
			// The right thumb rolls to them from JUMP: within 4 cm of its centre, in the right half.
			const float FromJumpMm = static_cast<float>(FVector2D::Distance(L.Centre(Trick), Jump)) / U;
			TestTrue(*FString::Printf(TEXT("%s: trick button %d is within the right thumb's reach of JUMP (%.1f mm)"), *Name, static_cast<int32>(Trick), FromJumpMm), FromJumpMm < 40.0f && L.Centre(Trick).X - L.Radius(Trick) > 0.5 * View.X);
		}
		// The spot between the grabs that presses both stays off every other button.
		for (const EKiteTouchButton Other : { EKiteTouchButton::Jump, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass, EKiteTouchButton::Hook })
		{
			TestTrue(*FString::Printf(TEXT("%s: the both-grabs spot is clear of button %d"), *Name, static_cast<int32>(Other)),
				FVector2D::Distance(L.GrabChordCentre, L.Centre(Other)) >= L.GrabChordRadius + L.Radius(Other) + L.HitSlop);
		}
		for (const EKiteTouchButton Top : { EKiteTouchButton::Pause, EKiteTouchButton::Recentre })
		{
			const FVector2D C = L.Centre(Top);
			TestTrue(*FString::Printf(TEXT("%s: pause and recentre are small round icons in the top left corner (%.2f, %.2f of the view)"), *Name, C.X / View.X, C.Y / View.Y),
				C.X < 0.2 * View.X && C.Y < 0.35 * View.Y && 2.0f * L.Radius(Top) / U < 8.0f);
		}
		TestTrue(*FString::Printf(TEXT("%s: LEVEL is stacked under II"), *Name),
			FMath::IsNearlyEqual(L.Centre(EKiteTouchButton::Recentre).X, L.Centre(EKiteTouchButton::Pause).X, 1e-3) && L.Centre(EKiteTouchButton::Recentre).Y > L.Centre(EKiteTouchButton::Pause).Y);
		TestTrue(*FString::Printf(TEXT("%s: the system buttons are inside the safe area"), *Name), L.Safe.IsInsideOrOn(L.SystemRect().Min) && L.Safe.IsInsideOrOn(L.SystemRect().Max));

		// The thumbs' corners, where the thumbs rest holding the device in landscape: a couple of centimetres in
		// from the side and the bottom, level with each other.
		const FVector2D Board = L.BoardStickHome;
		const float IdleR = L.StickIdleRadius;
		const float BoardSideMm = static_cast<float>(Board.X) / U;
		const float BoardBottomMm = static_cast<float>(View.Y - Board.Y) / U;
		TestTrue(*FString::Printf(TEXT("%s: the idle board stick is in the bottom left thumb corner (%.1f mm from the side, %.1f mm up)"), *Name, BoardSideMm, BoardBottomMm),
			BoardSideMm >= 15.0f && BoardSideMm <= 30.0f && BoardBottomMm >= 12.0f && BoardBottomMm <= 25.0f);
		TestTrue(*FString::Printf(TEXT("%s: its idle ring is inside the safe area"), *Name),
			Board.X - IdleR >= L.Safe.Min.X - 1e-3 && Board.Y + IdleR <= L.Safe.Max.Y + 1e-3);
		TestTrue(*FString::Printf(TEXT("%s: and drawn smaller than the stick's throw (%.1f < %.1f mm)"), *Name, IdleR / U, L.StickRadius / U), IdleR < 0.7f * L.StickRadius);
		const float JumpSideMm = static_cast<float>(View.X - Jump.X) / U;
		const float JumpBottomMm = static_cast<float>(View.Y - Jump.Y) / U;
		TestTrue(*FString::Printf(TEXT("%s: JUMP is in the bottom right thumb corner (%.1f mm from the side, %.1f mm up)"), *Name, JumpSideMm, JumpBottomMm),
			JumpSideMm >= 15.0f && JumpSideMm <= 32.0f && JumpBottomMm >= 12.0f && JumpBottomMm <= 25.0f);
		TestTrue(*FString::Printf(TEXT("%s: BOARD and JUMP are level"), *Name), FMath::IsNearlyEqual(Board.Y, Jump.Y, 1e-3));
		const FBox2D JumpRect = L.JumpRect();
		TestTrue(*FString::Printf(TEXT("%s: JumpRect is JUMP's drawn square"), *Name),
			JumpRect.GetCenter().Equals(Jump, 1e-3) && FMath::IsNearlyEqual(JumpRect.GetSize().X, 2.0 * L.Radius(EKiteTouchButton::Jump), 1e-3));
		const FBox2D Cluster = L.RightThumbRect();
		TestTrue(*FString::Printf(TEXT("%s: JUMP and its trick buttons fit inside the safe area"), *Name),
			L.Safe.IsInsideOrOn(Cluster.Min) && L.Safe.IsInsideOrOn(Cluster.Max) && Cluster.IsInsideOrOn(JumpRect.Min) && Cluster.IsInsideOrOn(JumpRect.Max));
		TestTrue(*FString::Printf(TEXT("%s: the thumb zones split the screen below the top buttons"), *Name),
			L.LeftZone.Max.X == L.RightZone.Min.X && L.LeftZone.Min.Y > L.Centre(EKiteTouchButton::Pause).Y + L.Radius(EKiteTouchButton::Pause));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchLayoutPhysical, "KiteSurf.Touch.LayoutSamePhysicalSizeOnPhoneAndTablet", TouchTest::Flags)

bool FKiteSurfTouchLayoutPhysical::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	const FKiteTouchLayout Phone = PhoneLayout();
	const FKiteTouchLayout Tablet = KiteTouch::ComputeLayout(TabletView, TabletInsets, TabletUnitsPerMm);
	TestTrue(TEXT("A point is a different size on the two screens"), FMath::Abs(PhoneUnitsPerMm - TabletUnitsPerMm) > 0.5f);
	TestNearlyEqual(TEXT("JUMP is 20 mm across on the phone"),
 2.0f * Phone.Radius(EKiteTouchButton::Jump) / PhoneUnitsPerMm, 2.0f * KiteTouchSizes::JumpRadiusMm, 0.01f);
	TestNearlyEqual(TEXT("and on the tablet"), 2.0f * Tablet.Radius(EKiteTouchButton::Jump) / TabletUnitsPerMm, 2.0f * KiteTouchSizes::JumpRadiusMm, 0.01f);
	TestNearlyEqual(TEXT("The stick's throw is the same on both (mm)"), Phone.StickRadius / PhoneUnitsPerMm, Tablet.StickRadius / TabletUnitsPerMm, 0.01f);
	TestNearlyEqual(TEXT("and the hit slop (mm)"), Phone.HitSlop / PhoneUnitsPerMm, Tablet.HitSlop / TabletUnitsPerMm, 0.01f);

	// A view too small for them: they shrink together, but never below the minimum target.
	const FKiteTouchLayout Tiny = KiteTouch::ComputeLayout(FVector2D(300.0f, 150.0f), FVector4f(0.0f, 0.0f, 0.0f, 0.0f), PhoneUnitsPerMm);
	TestTrue(TEXT("In a tiny view JUMP shrinks"), Tiny.Radius(EKiteTouchButton::Jump) < Phone.Radius(EKiteTouchButton::Jump));
	for (const EKiteTouchButton Button : AllButtons)
	{
		TestTrue(TEXT("but no button goes below 44 pt"), 2.0f * Tiny.Radius(Button) / PhoneUnitsPerMm >= KiteTouchSizes::MinTargetMm - 1e-3f);
	}
	TestNearlyEqual(TEXT("Units per mm: 460 ppi at 3 px a point"), KiteTouch::UnitsPerMm(460.0f, 3.0f), 460.0f / 25.4f / 3.0f, 1e-4f);
	return true;
}

// ---------------------------------------------------------------------------------------------
// The model: fingers on controls

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchModelControls, "KiteSurf.Touch.FingersPressButtonsAndSticks", TouchTest::Flags)

bool FKiteSurfTouchModelControls::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	TestFalse(TEXT("With no layout yet, a touch is not taken"), Model.PointerDown(0, FVector2D(10.0f, 10.0f)));
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	// JUMP as the plain button it is with the power on the phone's pitch (the power stick has its own
	// tests, KiteSurf.Touch.JumpStick*).
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);

	// The left thumb on the board and the right on JUMP, at once.
	TestTrue(TEXT("A thumb in the left zone takes the board stick"), Model.PointerDown(0, L.BoardStickHome));
	TestTrue(TEXT("Another thumb on JUMP holds it"), Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump)));
	Model.PointerMove(0, L.BoardStickHome + FVector2D(L.StickRadius, -L.StickRadius));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(TEXT("JUMP is held"), Frame.bJump);
	TestTrue(FString::Printf(TEXT("The board stick reads right and nose (%.2f, %.2f)"), Frame.BoardStick.X, Frame.BoardStick.Y), Frame.BoardStick.X > 0.5f && Frame.BoardStick.Y > 0.5f);
	TestEqual(TEXT("Tilt mode: the touch leaves the kite alone"), Frame.Steer, 0.0f);

	// Sliding off JUMP keeps it held; lifting releases it.
	Model.PointerMove(1, L.Centre(EKiteTouchButton::Jump) + FVector2D(-5.0f * L.Radius(EKiteTouchButton::Jump), 0.0f));
	TestTrue(TEXT("A thumb that slides off JUMP keeps the load"), Model.ConsumeFrame().bJump);
	TestTrue(TEXT("Lifting it is taken"), Model.PointerUp(1, FVector2D::ZeroVector));
	TestFalse(TEXT("and lets go of JUMP"), Model.ConsumeFrame().bJump);

	// Hit slop: just past the drawn edge still counts.
	const FVector2D NearJump = L.Centre(EKiteTouchButton::Jump) + FVector2D(0.0f, -(L.Radius(EKiteTouchButton::Jump) + 0.8f * L.HitSlop));
	TestEqual(TEXT("A touch just outside JUMP's ring still presses it"), Model.HitButton(NearJump), EKiteTouchButton::Jump);
	const FVector2D FarJump = L.Centre(EKiteTouchButton::Jump) + FVector2D(0.0f, -(L.Radius(EKiteTouchButton::Jump) + 3.0f * L.HitSlop));
	TestNotEqual(TEXT("one well outside does not"), Model.HitButton(FarJump), EKiteTouchButton::Jump);

	// Pause and recentre are one-shots.
	TestTrue(TEXT("Pause is pressed"), Model.PointerDown(2, L.Centre(EKiteTouchButton::Pause)));
	TestTrue(TEXT("Pause reports once"), Model.ConsumeFrame().bPausePressed);
	TestFalse(TEXT("and only once"), Model.ConsumeFrame().bPausePressed);
	Model.PointerUp(2, FVector2D::ZeroVector);
	TestTrue(TEXT("Recentre shows with the tilt bar"), Model.IsButtonShown(EKiteTouchButton::Recentre));
	Model.PointerDown(3, L.Centre(EKiteTouchButton::Recentre));
	TestTrue(TEXT("and reports a press"), Model.ConsumeFrame().bRecentrePressed);
	Model.PointerUp(3, FVector2D::ZeroVector);

	// The grabs are air buttons: on the water they are not there to press.
	TestFalse(TEXT("On the water the back hand grab is hidden"), Model.IsButtonShown(EKiteTouchButton::GrabBack));
	TestNotEqual(TEXT("and does not take touches"), Model.HitButton(L.Centre(EKiteTouchButton::GrabBack)), EKiteTouchButton::GrabBack);
	Model.SetRiderContext(InTheAir());
	TestTrue(TEXT("In the air, the back hand grab takes a touch"), Model.PointerDown(4, L.Centre(EKiteTouchButton::GrabBack)));
	TestTrue(TEXT("and holds the grab"), Model.ConsumeFrame().bGrabBack);
	Model.PointerUp(4, FVector2D::ZeroVector);
	Model.SetRiderContext(OnTheWater());

	// The right half in tilt mode is free; in drag mode it is the kite stick.
	const FVector2D RightFree(L.ViewSize.X * 0.6, L.ViewSize.Y * 0.6);
	TestEqual(TEXT("The free spot on the right is on no button"), Model.HitButton(RightFree), EKiteTouchButton::Count);
	TestFalse(TEXT("Tilt mode: an empty spot on the right is not taken"), Model.PointerDown(5, RightFree));
	Model.SetKiteMode(EKiteTouchKiteMode::Drag);
	TestFalse(TEXT("Drag mode hides recentre"), Model.IsButtonShown(EKiteTouchButton::Recentre));
	TestTrue(TEXT("Drag mode: it takes the kite stick"), Model.PointerDown(5, RightFree));
	Model.PointerMove(5, RightFree + FVector2D(0.6f * L.StickRadius, 0.8f * L.StickRadius));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Right steers right (%.2f)"), Frame.Steer), Frame.Steer > 0.4f);
	TestTrue(FString::Printf(TEXT("Down pulls the bar in, as the right stick pulled back (%.2f)"), Frame.Sheet), Frame.Sheet > 0.6f);

	Model.ReleaseAll();
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Released, nothing is asked for"), Frame.BoardStick.IsZero() && Frame.Steer == 0.0f && Frame.Sheet == 0.0f && !Frame.bJump);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchShowHide, "KiteSurf.Touch.ShowsUntilAGamepadIsUsed", TouchTest::Flags)

bool FKiteSurfTouchShowHide::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("A touch screen shows them before anything is pressed"), KiteTouch::ShouldShowControls(true, EKiteInputDevice::Unknown, 0));
	TestTrue(TEXT("and after a touch"), KiteTouch::ShouldShowControls(true, EKiteInputDevice::Touch, 0));
	TestFalse(TEXT("A gamepad used hides them"), KiteTouch::ShouldShowControls(true, EKiteInputDevice::Gamepad, 0));
	TestTrue(TEXT("A keyboard (an iPad's) leaves them"), KiteTouch::ShouldShowControls(true, EKiteInputDevice::KeyboardMouse, 0));
	TestFalse(TEXT("A desktop without mouse-as-touch never shows them"), KiteTouch::ShouldShowControls(false, EKiteInputDevice::Touch, 0));
	TestTrue(TEXT("Forced on, they show"), KiteTouch::ShouldShowControls(false, EKiteInputDevice::Gamepad, 1));
	TestFalse(TEXT("Forced off, they hide"), KiteTouch::ShouldShowControls(true, EKiteInputDevice::Touch, 2));

	TestEqual(TEXT("The pad's A button is the gamepad"), KiteTouch::DeviceForKey(EKeys::Gamepad_FaceButton_Bottom), EKiteInputDevice::Gamepad);
	TestEqual(TEXT("A stick is the gamepad"), KiteTouch::DeviceForKey(EKeys::Gamepad_LeftX), EKiteInputDevice::Gamepad);
	TestEqual(TEXT("A finger is touch"), KiteTouch::DeviceForKey(EKeys::TouchKeys[0]), EKiteInputDevice::Touch);
	TestEqual(TEXT("Space is the keyboard"), KiteTouch::DeviceForKey(EKeys::SpaceBar), EKiteInputDevice::KeyboardMouse);

	// The engine's own virtual joysticks would come up on iOS on top of these.
	TestTrue(TEXT("The engine's default touch interface is off (Config/DefaultInput.ini)"), GetDefault<UInputSettings>()->DefaultTouchInterface.IsNull());
	return true;
}

// ---------------------------------------------------------------------------------------------
// The tilt bar

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTiltAngles, "KiteSurf.Tilt.HoldAnglesRoundTrip", TouchTest::Flags)

bool FKiteSurfTiltAngles::RunTest(const FString& Parameters)
{
	TestNearlyEqual(TEXT("Upright facing you: no pitch"), KiteTilt::PitchDeg(FVector(0.0f, 1.0f, 0.0f)), 0.0f, 1e-3f);
	TestNearlyEqual(TEXT("Tipped back 40 deg to look at it: -40"), KiteTilt::PitchDeg(FVector(0.0f, FMath::Cos(FMath::DegreesToRadians(40.0f)), FMath::Sin(FMath::DegreesToRadians(40.0f)))), -40.0f, 1e-2f);
	TestTrue(TEXT("Right end down is a positive roll"), KiteTilt::RollDeg(FVector(-0.3f, 0.95f, 0.0f)) > 0.0f);
	for (float Roll : { -50.0f, -12.0f, 0.0f, 7.0f, 35.0f })
	{
		for (float Pitch : { -70.0f, -40.0f, 0.0f, 25.0f })
		{
			const FVector Up = KiteTilt::ScreenUpFor(Roll, Pitch);
			TestNearlyEqual(*FString::Printf(TEXT("Roll %.0f pitch %.0f: roll reads back"), Roll, Pitch), KiteTilt::RollDeg(Up), Roll, 1e-2f);
			TestNearlyEqual(*FString::Printf(TEXT("Roll %.0f pitch %.0f: pitch reads back"), Roll, Pitch), KiteTilt::PitchDeg(Up), Pitch, 1e-2f);
			for (int32 Space = 0; Space <= 2; ++Space)
			{
				const FVector Gravity = KiteTilt::EngineGravityFromScreenUp(Up, Space);
				TestTrue(*FString::Printf(TEXT("Motion space %d round trips"), Space), KiteTilt::ScreenUpFromEngineGravity(Gravity, Space).Equals(Up, 1e-4));
			}
		}
	}
	// Unreal's motion space: an upright phone's gravity points down Z.
	TestTrue(TEXT("Space 1: upright, gravity is -Z"), KiteTilt::EngineGravityFromScreenUp(FVector(0.0f, 1.0f, 0.0f), 1).Equals(FVector(0.0f, 0.0f, -1.0f), 1e-5));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTiltCalibration, "KiteSurf.Tilt.CalibratedHoldIsNeutral", TouchTest::Flags)

bool FKiteSurfTiltCalibration::RunTest(const FString& Parameters)
{
	FKiteTiltBar Bar;
	const FVector Hold = KiteTilt::ScreenUpFor(9.0f, -33.0f);
	TestEqual(TEXT("Before calibrating, it asks for nothing"), Bar.GetSteer(KiteTilt::ScreenUpFor(30.0f, 0.0f)), 0.0f);
	Bar.Calibrate(Hold);
	TestTrue(TEXT("Calibrated"), Bar.IsCalibrated());
	TestEqual(TEXT("However it was held is level"), Bar.GetSteer(Hold), 0.0f);
	TestEqual(TEXT("with the bar in the middle"), Bar.GetSheet(Hold), 0.0f);
	TestTrue(TEXT("Rolled right from there, it steers right"), Bar.GetSteer(KiteTilt::ScreenUpFor(9.0f + 14.0f, -33.0f)) > 0.3f);
	TestTrue(TEXT("Back to the hold, level again"), Bar.GetSteer(KiteTilt::ScreenUpFor(9.0f, -33.0f)) == 0.0f);
	// Recalibrating somewhere else moves the level.
	const FVector NewHold = KiteTilt::ScreenUpFor(-5.0f, -60.0f);
	Bar.Calibrate(NewHold);
	TestEqual(TEXT("A new level after recentring"), Bar.GetSteer(NewHold), 0.0f);
	TestEqual(TEXT("and the bar in the middle there"), Bar.GetSheet(NewHold), 0.0f);
	TestTrue(TEXT("The old hold is now a right turn and power"), Bar.GetSteer(Hold) > 0.3f && Bar.GetSheet(Hold) > 0.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTiltDeadzone, "KiteSurf.Tilt.DeadzoneClampAndSymmetry", TouchTest::Flags)

bool FKiteSurfTiltDeadzone::RunTest(const FString& Parameters)
{
	FKiteTiltBar Bar;
	const float HoldPitch = KiteTilt::DefaultHoldPitchDeg;
	Bar.Calibrate(KiteTilt::ScreenUpFor(0.0f, HoldPitch));
	auto Steer = [&Bar, HoldPitch](float Roll) { return Bar.GetSteer(KiteTilt::ScreenUpFor(Roll, HoldPitch)); };
	auto Sheet = [&Bar, HoldPitch](float Pitch) { return Bar.GetSheet(KiteTilt::ScreenUpFor(0.0f, HoldPitch + Pitch)); };

	// The steering deadzone is 2 deg (was 3), so the tremor is checked just inside it.
	TestEqual(TEXT("A hand's tremor (1.8 deg) does not steer"), Steer(1.8f), 0.0f);
	TestEqual(TEXT("or move the bar"), Sheet(2.0f), 0.0f);
	TestNearlyEqual(TEXT("16 deg of roll is full lock"), Steer(FKiteTiltBar::BaseSteerFullDeg), 1.0f, 1e-3f);
	TestNearlyEqual(TEXT("past it, still full"), Steer(70.0f), 1.0f, 1e-4f);
	TestNearlyEqual(TEXT("20 deg towards you is the bar fully in"), Sheet(FKiteTiltBar::BaseSheetFullDeg), 1.0f, 1e-3f);
	TestNearlyEqual(TEXT("20 deg away, fully out"), Sheet(-FKiteTiltBar::BaseSheetFullDeg), -1.0f, 1e-3f);
	TestNearlyEqual(TEXT("past it, clamped"), Sheet(-45.0f), -1.0f, 1e-4f);
	for (float Roll : { 4.0f, 9.0f, 15.5f, 27.0f, 40.0f })
	{
		TestNearlyEqual(*FString::Printf(TEXT("Left and right are mirror images at %.1f deg"), Roll), Steer(-Roll), -Steer(Roll), 1e-4f);
		TestNearlyEqual(*FString::Printf(TEXT("In and out are mirror images at %.1f deg"), Roll * 0.5f), Sheet(-Roll * 0.5f), -Sheet(Roll * 0.5f), 1e-4f);
	}
	TestTrue(TEXT("Steering grows with the roll"), Steer(6.0f) < Steer(12.0f) && Steer(12.0f) < Steer(20.0f));
	TestTrue(TEXT("Right end down steers right"), Steer(10.0f) > 0.0f);
	TestTrue(TEXT("Top edge towards you pulls the bar in"), Sheet(10.0f) > 0.0f);
	// Rolled, the power still reads from the pitch, and the other way round.
	TestNearlyEqual(TEXT("Rolled 20 deg, no power change"), Bar.GetSheet(KiteTilt::ScreenUpFor(20.0f, HoldPitch)), 0.0f, 1e-4f);
	TestNearlyEqual(TEXT("Pitched 15 deg, no steering"), Bar.GetSteer(KiteTilt::ScreenUpFor(0.0f, HoldPitch + 15.0f)), 0.0f, 1e-4f);

	Bar.Sensitivity = 2.0f;
	TestNearlyEqual(TEXT("Twice as sensitive: full lock at half the roll"), Steer(FKiteTiltBar::BaseSteerFullDeg * 0.5f), 1.0f, 1e-3f);
	TestNearlyEqual(TEXT("and the bar fully in at half the pitch"), Sheet(FKiteTiltBar::BaseSheetFullDeg * 0.5f), 1.0f, 1e-3f);
	TestEqual(TEXT("The deadzone is not scaled"), Steer(1.8f), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTiltOrientationFlip, "KiteSurf.Tilt.LandscapeLeftAndRightSteerTheSame", TouchTest::Flags)

bool FKiteSurfTiltOrientationFlip::RunTest(const FString& Parameters)
{
	// The device's own gravity (Core Motion: X right, Y top, Z out of the screen, portrait) for a
	// hold given in the screen's axes, in each landscape orientation as Apple defines it: interface
	// landscape right has the home edge on the right (the device's top on the left).
	auto DeviceGravity = [](const FVector& ScreenUp, bool bLandscapeRight)
	{
		const FVector DeviceUp = bLandscapeRight ? FVector(ScreenUp.Y, -ScreenUp.X, ScreenUp.Z) : FVector(-ScreenUp.Y, ScreenUp.X, ScreenUp.Z);
		return -DeviceUp;
	};
	// What the engine hands the game for it (IOSInputInterface.cpp, UE 5.8): the legacy space
	// (ModifyVectorByOrientation) and the unified one (ReorientLandscapeRight / Left).
	auto EngineGravity = [](const FVector& D, bool bLandscapeRight, int32 Space)
	{
		if (Space == 0)
		{
			return bLandscapeRight ? FVector(-D.Y, D.X, D.Z) : FVector(D.Y, -D.X, D.Z);
		}
		return bLandscapeRight ? FVector(-D.Z, D.Y, -D.X) : FVector(-D.Z, -D.Y, D.X);
	};

	const float HoldPitch = KiteTilt::DefaultHoldPitchDeg;
	for (int32 Space = 0; Space <= 1; ++Space)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const bool bRight = Side == 1;
			FKiteTiltOrientation Orientation;
			FKiteTiltBar Bar;
			auto Read = [&](float Roll, float Pitch)
			{
				FVector Up = KiteTilt::ScreenUpFromEngineGravity(EngineGravity(DeviceGravity(KiteTilt::ScreenUpFor(Roll, Pitch), bRight), bRight, Space), Space);
				Orientation.Apply(Up);
				return Up;
			};
			Bar.Calibrate(Read(0.0f, HoldPitch));
			const FString Name = FString::Printf(TEXT("Motion space %d, landscape %s"), Space, bRight ? TEXT("right") : TEXT("left"));
			const float RightTurn = Bar.GetSteer(Read(15.0f, HoldPitch));
			const float LeftTurn = Bar.GetSteer(Read(-15.0f, HoldPitch));
			const float In = Bar.GetSheet(Read(0.0f, HoldPitch + 10.0f));
			TestTrue(*FString::Printf(TEXT("%s: right end down steers right (%.2f)"), *Name, RightTurn), RightTurn > 0.3f);
			TestNearlyEqual(*FString::Printf(TEXT("%s: and left is its mirror"), *Name), LeftTurn, -RightTurn, 1e-3f);
			TestTrue(*FString::Printf(TEXT("%s: top edge towards you pulls the bar in (%.2f)"), *Name, In), In > 0.3f);
			TestTrue(*FString::Printf(TEXT("%s: after the guard, gravity points down the screen"), *Name), Read(0.0f, HoldPitch).Y > 0.5f);
		}
	}

	// The guard alone: an upside-down reading is turned half a turn, once, and stays turned.
	FKiteTiltOrientation Guard;
	FVector Upside = FVector(0.2f, -0.8f, 0.5f);
	Guard.Apply(Upside);
	TestTrue(TEXT("A reading with gravity up the screen is flipped"), Guard.IsFlipped() && Upside.Equals(FVector(-0.2f, 0.8f, 0.5f), 1e-5));
	FVector Next = FVector(0.1f, -0.7f, 0.6f);
	Guard.Apply(Next);
	TestTrue(TEXT("and the next one in the same axes is too"), Guard.IsFlipped() && Next.Y > 0.0f);
	FVector Flat = FVector(0.0f, 0.1f, 1.0f);
	Guard.Apply(Flat);
	TestTrue(TEXT("Lying flat does not toggle it"), Guard.IsFlipped());
	return true;
}

// ---------------------------------------------------------------------------------------------
// Injection: the touch frame reaches the rider through its own Enhanced Input actions

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchInjection, "KiteSurf.Touch.JumpHoldLoadsReleasePopsThroughEnhancedInput", TouchTest::Flags)

bool FKiteSurfTouchInjection::RunTest(const FString& Parameters)
{
	UClass* RiderClass = StaticLoadClass(AKiteRiderPawn::StaticClass(), nullptr, TEXT("/Game/Blueprints/BP_KiteRider.BP_KiteRider_C"));
	if (!TestNotNull(TEXT("BP_KiteRider loads (it carries the input actions)"), RiderClass))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>(RiderClass) : nullptr;
	APlayerController* PC = World ? World->SpawnActor<APlayerController>() : nullptr;
	if (!TestTrue(TEXT("Pawn and controller spawned"), Pawn && PC))
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	Pawn->bStepSimulation = false;
	// On the water, riding: where JUMP loads the edge (in the air it is the tuck) and the stick carves.
	AKiteSurfGameMode::InitializeRide(Pawn, 600.0f);
	PC->SetPlayerState(World->SpawnActor<APlayerState>());
	PC->InitInputSystem();
	PC->Possess(Pawn);
	if (!Pawn->InputComponent)
	{
		// A controller with no local player is not "local", so possessing does not build the rider's
		// input component: build it as APawn::PawnClientRestart does, with the rider's own bindings.
		UEnhancedInputComponent* Input = NewObject<UEnhancedInputComponent>(Pawn, TEXT("TouchTestInput"));
		Input->RegisterComponent();
		Pawn->InputComponent = Input;
		Pawn->SetupPlayerInputComponent(Input);
	}
	UEnhancedPlayerInput* PlayerInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput);
	UBoardMovementComponent* Board = Pawn->GetBoardMovement();
	if (!TestNotNull(TEXT("The controller's input is Enhanced Input"), PlayerInput) || !TestNotNull(TEXT("Board"), Board) || !TestNotNull(TEXT("The rider has its input component"), Pawn->InputComponent.Get()))
	{
		World->DestroyWorld(false);
		return false;
	}
	TestNotEqual(TEXT("The rider is on the water"), Board->GetBoardState(), EBoardState::Airborne);
	constexpr float Frame = 1.0f / 60.0f;
	auto Step = [&](const FKiteTouchFrame& Touch)
	{
		KiteTouch::InjectFrame(*PlayerInput, *Pawn, Touch);
		PC->PlayerTick(Frame);
	};

	// The board stick drives IA_Edge and IA_WeightShift.
	TestNotNull(TEXT("BP_KiteRider has IA_Edge"), Pawn->GetEdgeAction());
	TestNotNull(TEXT("and IA_WeightShift"), Pawn->GetWeightShiftAction());
	FKiteTouchFrame Carve;
	Carve.BoardStick = FVector2D(0.7f, -0.4f);
	Step(Carve);
	TestNearlyEqual(TEXT("The stick turns the board"), Board->GetEdgeInput(), 0.7f, 1e-3f);
	TestNearlyEqual(TEXT("and puts weight on the tail"), Board->GetWeightShift(), -0.4f, 1e-3f);
	Step(FKiteTouchFrame());
	TestNearlyEqual(TEXT("Released, the board straightens"), Board->GetEdgeInput(), 0.0f, 1e-3f);


	FKiteTouchFrame Held;
	Held.bJump = true;
	Step(Held);
	TestTrue(TEXT("JUMP pressed: the rider loads the edge"), Board->IsLoadHeld());
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Step(Held);
	}
	TestTrue(TEXT("Held, the load stays"), Board->IsLoadHeld());
	Step(FKiteTouchFrame());
	TestFalse(TEXT("Let go: the load is released (the pop)"), Board->IsLoadHeld());

	// The tilt's values go into the steer and sheet actions like the right stick's.
	FKiteTouchFrame Tilted;
	Tilted.Steer = 0.6f;
	Tilted.Sheet = 0.5f;
	Step(Tilted);
	TestNearlyEqual(TEXT("IA_Steer reaches the kite's steering"), Pawn->GetCurrentSteerInput(), 0.6f, 1e-3f);
	TestNearlyEqual(TEXT("IA_Sheet reaches the bar input"), Pawn->GetSheetRateInput(), 0.5f, 1e-3f);
	Step(FKiteTouchFrame());
	TestNearlyEqual(TEXT("Level again: no steering"), Pawn->GetCurrentSteerInput(), 0.0f, 1e-3f);
	TestNearlyEqual(TEXT("and the bar input let go"), Pawn->GetSheetRateInput(), 0.0f, 1e-3f);
	// A small tilt past the tilt's own dead zone steers a little: the stick's dead zone is not added.
	FKiteTouchFrame Nudge;
	Nudge.Steer = -0.05f;
	Step(Nudge);
	TestNearlyEqual(TEXT("A slight tilt is a slight steer, not lost in the stick's dead zone"), Pawn->GetCurrentSteerInput(), -0.05f, 1e-3f);
	Step(FKiteTouchFrame());

	// The on-screen pause button starts IA_Pause, the action Esc and Start go through: the rider binds
	// it on Started to open the pause menu. Count its Started events next to the rider's own binding.
	UInputAction* PauseAction = Pawn->GetPauseAction();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Pawn->InputComponent.Get());
	if (TestNotNull(TEXT("BP_KiteRider has IA_Pause"), PauseAction) && TestNotNull(TEXT("The rider's input component is Enhanced Input"), Input))
	{
		int32 PauseStarts = 0;
		Input->BindActionValueLambda(PauseAction, ETriggerEvent::Started, [&PauseStarts](const FInputActionValue&) { ++PauseStarts; });
		FKiteTouchFrame PauseTap;
		PauseTap.bPausePressed = true;
		Step(PauseTap);
		TestEqual(TEXT("A tap on the pause button starts the pause action once"), PauseStarts, 1);
		Step(FKiteTouchFrame());
		Step(FKiteTouchFrame());
		TestEqual(TEXT("and nothing more until the next tap"), PauseStarts, 1);
		Step(PauseTap);
		TestEqual(TEXT("The next tap starts it again (the menu's toggle)"), PauseStarts, 2);
		Step(FKiteTouchFrame());
	}

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchSettingsSaved, "KiteSurf.Touch.SettingsSaveAndLoad", TouchTest::Flags)

bool FKiteSurfTouchSettingsSaved::RunTest(const FString& Parameters)
{
	UKiteSurfGameInstance* GI = NewObject<UKiteSurfGameInstance>();
	TestEqual(TEXT("The tilt bar flies the kite by default"), GI->TouchKiteMode, EKiteTouchKiteMode::Tilt);
	TestEqual(TEXT("at sensitivity 1"), GI->TiltSensitivity, 1.0f);
	TestEqual(TEXT("The power is JUMP's stick by default, not the phone's pitch"), GI->TouchPowerMode, EKiteTouchPowerMode::Stick);
	TestEqual(TEXT("and so it is in the controls before any setting is applied"), FKiteTouchModel().GetPowerMode(), EKiteTouchPowerMode::Stick);
	GI->SetTouchPowerMode(EKiteTouchPowerMode::Tilt);
	GI->SetTouchKiteMode(EKiteTouchKiteMode::Drag);
	GI->SetTiltSensitivity(1.6f);
	UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
	TestEqual(TEXT("A save from before the setting loads at sensitivity 1"), Save->TiltSensitivity, 1.0f);
	{
		// A save from when the phone's pitch was the power: it loads with the stick, the new default.
		UKiteSurfGameInstance* FromOldSave = NewObject<UKiteSurfGameInstance>();
		FromOldSave->SetTouchPowerMode(EKiteTouchPowerMode::Tilt);
		FromOldSave->ApplySaveGame(*Save);
		TestEqual(TEXT("A save from before TOUCH POWER loads with the power on JUMP's stick"), FromOldSave->TouchPowerMode, EKiteTouchPowerMode::Stick);
	}
	GI->WriteToSaveGame(*Save);
	UKiteSurfGameInstance* Loaded = NewObject<UKiteSurfGameInstance>();
	Loaded->ApplySaveGame(*Save);
	TestEqual(TEXT("The kite mode comes back"), Loaded->TouchKiteMode, EKiteTouchKiteMode::Drag);
	TestEqual(TEXT("and TOUCH POWER: TILT"), Loaded->TouchPowerMode, EKiteTouchPowerMode::Tilt);
	TestEqual(TEXT("and the sensitivity"), Loaded->TiltSensitivity, 1.6f);
	Save->TiltSensitivity = 0.0f;
	Loaded->ApplySaveGame(*Save);
	TestEqual(TEXT("A zero sensitivity reads as the default"), Loaded->TiltSensitivity, 1.0f);
	TestTrue(TEXT("The settings screen's steps include 1"), UKiteSurfGameInstance::GetTiltSensitivitySteps().Contains(1.0f));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchClearsHUD, "KiteSurf.Touch.ButtonsClearTheHUDGauges", TouchTest::Flags)

bool FKiteSurfTouchClearsHUD::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// The riding HUD's touch layout is drawn on the Canvas in pixels, which on a phone or tablet the
	// engine shrinks to the platform's safe zone; the touch controls are laid out in Slate units over the
	// whole view. II and LEVEL go in the HUD's top left corner and the HUD's left cluster starts right of
	// them; the gauges keep clear of every button that can show (the trick buttons too, shown or not) and
	// of the idle board stick, and they share one top edge.
	struct FCase { const TCHAR* Name; FVector2D View; FVector4f Insets; float UnitsPerMm; float PixelsPerUnit; bool bPlatformSafeZone; };
	const FCase Cases[] = {
		{ TEXT("phone, island left"), PhoneView, PhoneInsets, PhoneUnitsPerMm, PhonePixelsPerUnit, true },
		{ TEXT("phone, island right"), PhoneView, FVector4f(0.0f, 0.0f, 59.0f, 21.0f), PhoneUnitsPerMm, PhonePixelsPerUnit, true },
		{ TEXT("tablet"), TabletView, TabletInsets, TabletUnitsPerMm, TabletPixelsPerUnit, true },
		// The desktop check at 1311x603 with kitesurf.Touch.SafeInsetsMm 10 0 10 3.5: the HUD gets no safe zone.
		{ TEXT("desktop at 1311x603"), FVector2D(1311.0, 603.0), FVector4f(90.0f, 0.0f, 90.0f, 32.0f), 1311.0f / 145.0f, 1.0f, false },
	};
	for (const FCase& Case : Cases)
	{
		const float P = Case.PixelsPerUnit;
		const FVector4f& In = Case.Insets;
		const FMargin SafePx = Case.bPlatformSafeZone ? FMargin(In.X * P, In.Y * P, In.Z * P, In.W * P) : FMargin(0.0f);
		const FVector2D Canvas = Case.View * P - FVector2D(SafePx.Left + SafePx.Right, SafePx.Top + SafePx.Bottom);
		// As the game does it: the touch controls read the HUD's last layout for its top left corner, then
		// the HUD lays out round what the controls draw (UKiteSurfTouchControls::GetHUDKeepOutBoxes).
		const FKiteHUDLayout First = FKiteHUDLayout::Compute(Canvas, SafePx, true);
		auto ToView = [&](const FVector2D& CanvasPoint) { return KiteTouch::HUDCanvasToView(CanvasPoint, Canvas, Case.View, In, P); };
		auto ToCanvas = [&](const FVector2D& ViewPoint) { return KiteTouch::ViewToHUDCanvas(ViewPoint, Canvas, Case.View, In, P); };
		const FVector2D Corner = ToView(First.Safe.Min);
		FKiteTouchModel Model;
		Model.SetLayout(KiteTouch::ComputeLayout(Case.View, In, Case.UnitsPerMm, Corner));
		const FKiteTouchLayout& L = Model.GetLayout();
		TArray<FBox2D> KeepOut;
		for (const FBox2D& Box : KiteTouch::GaugeKeepOutBoxes(Model))
		{
			KeepOut.Add(FBox2D(ToCanvas(Box.Min), ToCanvas(Box.Max)));
		}
		const FKiteHUDLayout HUD = FKiteHUDLayout::Compute(Canvas, SafePx, true, 1.0f, KeepOut);
		TestTrue(*FString::Printf(TEXT("%s: the HUD's safe area does not depend on the controls"), Case.Name), HUD.Safe.Min.Equals(First.Safe.Min, 1e-3) && HUD.Safe.Max.Equals(First.Safe.Max, 1e-3));

		// II in the HUD's top left corner (or as near as the device's safe area lets it), LEVEL under it, and
		// the speed card to their right.
		const FBox2D System = L.SystemRect();
		TestTrue(*FString::Printf(TEXT("%s: II sits in the HUD's top left corner (%.1f, %.1f; corner %.1f, %.1f)"), Case.Name, System.Min.X, System.Min.Y, Corner.X, Corner.Y),
			FMath::IsNearlyEqual(System.Min.Y, FMath::Max(Corner.Y, L.Safe.Min.Y), 1e-3) && FMath::IsNearlyEqual(System.Min.X, FMath::Max(Corner.X, L.Safe.Min.X), 1e-3));
		const FBox2D Speed(ToView(HUD.SpeedBox.Min), ToView(HUD.SpeedBox.Max));
		TestTrue(*FString::Printf(TEXT("%s: the speed card starts right of II and LEVEL"), Case.Name), Speed.Min.X > System.Max.X);

		// One top edge for the top row and the power ring; the speed card and the wind dial's glass are the same height.
		const float Top = static_cast<float>(HUD.Safe.Min.Y);
		const float DialGlass = HUD.CompassRadius + HUD.Px(8.0f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the speed card is on the top edge"), Case.Name), static_cast<float>(HUD.SpeedBox.Min.Y), Top, 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the wind dial is on the top edge"), Case.Name), static_cast<float>(HUD.CompassCentre.Y) - DialGlass, Top, 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: and as tall as the speed card"), Case.Name), 2.0f * DialGlass, static_cast<float>(HUD.SpeedBox.GetSize().Y), 0.01f);
		TestNearlyEqual(*FString::Printf(TEXT("%s: the power ring is on the top edge"), Case.Name), static_cast<float>(HUD.PowerBox.Min.Y), Top, 0.01f);
		TestTrue(*FString::Printf(TEXT("%s: the wind window is under the speed card, on its left edge"), Case.Name),
			HUD.WindowBox.Min.Y >= HUD.SpeedBox.Max.Y && FMath::IsNearlyEqual(HUD.WindowBox.Min.X, HUD.SpeedBox.Min.X, 0.01));

		const TCHAR* GaugeNames[] = { TEXT("speed"), TEXT("wind dial"), TEXT("wind window"), TEXT("power ring") };
		const TArray<FBox2D> Gauges = HUD.GetGaugeBoxes();
		for (int32 G = 0; G < Gauges.Num(); ++G)
		{
			for (int32 H = G + 1; H < Gauges.Num(); ++H)
			{
				TestFalse(*FString::Printf(TEXT("%s: the %s and the %s do not overlap"), Case.Name, GaugeNames[G], GaugeNames[H]), Gauges[G].Intersect(Gauges[H]) && Gauges[G].Overlap(Gauges[H]).GetArea() > 1.0);
			}
			const FBox2D Box(ToView(Gauges[G].Min), ToView(Gauges[G].Max));
			TestTrue(*FString::Printf(TEXT("%s: the %s is clear of the idle board stick"), Case.Name, GaugeNames[G]), DistanceToBox(L.BoardStickHome, Box) >= L.StickIdleRadius);
		}
		for (int32 A = 0; A < UE_ARRAY_COUNT(AllButtons); ++A)
		{

			const FVector2D C = L.Centre(AllButtons[A]);
			const float R = L.Radius(AllButtons[A]);
			for (int32 G = 0; G < Gauges.Num(); ++G)
			{
				const FBox2D Box(ToView(Gauges[G].Min), ToView(Gauges[G].Max));
				const FVector2D Nearest(FMath::Clamp(C.X, Box.Min.X, Box.Max.X), FMath::Clamp(C.Y, Box.Min.Y, Box.Max.Y));
				TestTrue(*FString::Printf(TEXT("%s: button %d is clear of the %s"), Case.Name, A, GaugeNames[G]), FVector2D::Distance(C, Nearest) >= R);
			}
		}
	}

	// The Canvas offset: a safe zone of 59 pt left and nothing right puts the HUD's origin 59 pt in.
	const FVector2D Origin = KiteTouch::HUDCanvasToView(FVector2D::ZeroVector, (PhoneView - FVector2D(59.0, 21.0)) * 3.0, PhoneView, FVector4f(59.0f, 0.0f, 0.0f, 21.0f), 3.0f);
	TestTrue(FString::Printf(TEXT("The HUD's origin is after the left inset (%.1f, %.1f)"), Origin.X, Origin.Y), Origin.Equals(FVector2D(59.0, 0.0), 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchBoardStickCentres, "KiteSurf.Touch.BoardStickCentresWhereTheThumbLands", TouchTest::Flags)

bool FKiteSurfTouchBoardStickCentres::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// The board stick has no fixed base: wherever the left thumb first touches in the left zone is
	// its centre, deflection is measured from there, and lifting the thumb clears it.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	const double R = L.StickRadius;
	const FVector2D Points[] = {
		FVector2D(L.LeftZone.Min.X + 0.75 * L.LeftZone.GetSize().X, L.LeftZone.Min.Y + 0.3 * L.LeftZone.GetSize().Y),
		FVector2D(L.LeftZone.Min.X + 0.1 * L.LeftZone.GetSize().X, L.LeftZone.Max.Y - 0.1 * L.LeftZone.GetSize().Y),
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Points); ++Index)
	{
		const FVector2D At = Points[Index];
		TestTrue(*FString::Printf(TEXT("Touch %d at (%.0f, %.0f), away from the drawn home, takes the board stick"), Index, At.X, At.Y), Model.PointerDown(5, At));
		TestTrue(*FString::Printf(TEXT("Touch %d: the stick's centre is where the thumb landed"), Index), Model.GetBoardStick().GetOrigin().Equals(At, 1e-3));
		TestTrue(*FString::Printf(TEXT("Touch %d: touching down reads nothing"), Index), Model.ConsumeFrame().BoardStick.IsZero());
		Model.PointerMove(5, At + FVector2D(0.5 * R, 0.0));
		const FKiteTouchFrame Half = Model.ConsumeFrame();
		TestTrue(*FString::Printf(TEXT("Touch %d: half a radius right of that point reads about half right (%.2f, %.2f)"), Index, Half.BoardStick.X, Half.BoardStick.Y),
			Half.BoardStick.X > 0.3f && Half.BoardStick.X < 0.6f && FMath::Abs(Half.BoardStick.Y) < 1e-3f);
		Model.PointerUp(5, At + FVector2D(0.5 * R, 0.0));
		TestTrue(*FString::Printf(TEXT("Touch %d: lifted, the stick is idle and reads nothing"), Index), !Model.GetBoardStick().IsActive() && Model.ConsumeFrame().BoardStick.IsZero());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchSteerOneShaping, "KiteSurf.Touch.SteerSkipsTheStickShaping", TouchTest::Flags)

bool FKiteSurfTouchSteerOneShaping::RunTest(const FString& Parameters)
{
	// The rider shapes the steer action as a gamepad stick (dead zone, early full bar). The touch
	// steering is shaped already, so what it injects comes back out of the rider's shaping unchanged.
	const AKiteRiderPawn* Defaults = GetDefault<AKiteRiderPawn>();
	const float DeadZone = Defaults->StickSteerDeadZone;
	const float FullBarAt = Defaults->StickSteerFullBarAt;
	for (int32 Step = -20; Step <= 20; ++Step)
	{
		const float Steer = Step / 20.0f;
		const float Injected = KiteTouch::UnshapeStickSteer(Steer, DeadZone, FullBarAt);
		TestNearlyEqual(*FString::Printf(TEXT("Steer %.2f survives the rider's stick shaping"), Steer), AKiteRiderPawn::ShapeStickSteer(Injected, DeadZone, FullBarAt), Steer, 1e-4f);
		TestTrue(*FString::Printf(TEXT("Steer %.2f injects inside the stick's range"), Steer), FMath::Abs(Injected) <= 1.0f);
	}
	TestNearlyEqual(TEXT("A tiny steer is kept"), AKiteRiderPawn::ShapeStickSteer(KiteTouch::UnshapeStickSteer(0.01f, DeadZone, FullBarAt), DeadZone, FullBarAt), 0.01f, 1e-4f);
	TestEqual(TEXT("No steer injects nothing"), KiteTouch::UnshapeStickSteer(0.0f, DeadZone, FullBarAt), 0.0f);
	TestNearlyEqual(TEXT("Past full is full"), AKiteRiderPawn::ShapeStickSteer(KiteTouch::UnshapeStickSteer(1.5f, DeadZone, FullBarAt), DeadZone, FullBarAt), 1.0f, 1e-4f);
	return true;
}

// ---------------------------------------------------------------------------------------------
// Tricks on touch: contextual buttons round JUMP and the board stick as the rotation stick

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchTrickButtonsContext, "KiteSurf.Touch.TrickButtonsShowOnlyWhenUsable", TouchTest::Flags)

bool FKiteSurfTouchTrickButtonsContext::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	TestTrue(TEXT("The trick buttons are on by default"), Model.bTrickButtons);
	auto Shown = [&Model](EKiteTouchButton Button) { return Model.IsButtonShown(Button); };

	struct FCase { const TCHAR* Name; FKiteTouchRiderContext Context; bool bGrabs; bool bPass; bool bHook; };
	FKiteTouchRiderContext Lost = OnTheWater(false);
	Lost.bBarLost = true;
	const FCase Cases[] = {
		{ TEXT("riding hooked in"), OnTheWater(), false, false, true },
		{ TEXT("riding unhooked, heelside"), OnTheWater(false, false), false, false, true },
		{ TEXT("riding unhooked, blind (the surface pass)"), OnTheWater(false, true), false, true, true },
		{ TEXT("in the air hooked in"), InTheAir(), true, false, false },
		{ TEXT("in the air unhooked"), InTheAir(false), true, true, false },
		{ TEXT("the bar lost"), Lost, false, false, false },
	};
	for (const FCase& Case : Cases)
	{
		Model.SetRiderContext(Case.Context);
		TestEqual(*FString::Printf(TEXT("%s: GRAB F"), Case.Name), Shown(EKiteTouchButton::GrabFront), Case.bGrabs);
		TestEqual(*FString::Printf(TEXT("%s: GRAB B"), Case.Name), Shown(EKiteTouchButton::GrabBack), Case.bGrabs);
		TestEqual(*FString::Printf(TEXT("%s: 1 FOOT"), Case.Name), Shown(EKiteTouchButton::OneFoot), Case.bGrabs);
		TestEqual(*FString::Printf(TEXT("%s: PASS"), Case.Name), Shown(EKiteTouchButton::Pass), Case.bPass);
		TestEqual(*FString::Printf(TEXT("%s: HOOK"), Case.Name), Shown(EKiteTouchButton::Hook), Case.bHook);
		TestTrue(*FString::Printf(TEXT("%s: JUMP, pause and LEVEL always"), Case.Name), Shown(EKiteTouchButton::Jump) && Shown(EKiteTouchButton::Pause) && Shown(EKiteTouchButton::Recentre));
		for (const EKiteTouchButton Trick : TrickButtons)
		{
			// A hidden button is not there: a touch on where it would be does not press it.
			if (!Shown(Trick))
			{
				TestNotEqual(*FString::Printf(TEXT("%s: hidden button %d takes no touch"), Case.Name, static_cast<int32>(Trick)), Model.HitButton(L.Centre(Trick)), Trick);
			}
			else
			{
				TestEqual(*FString::Printf(TEXT("%s: shown button %d takes a touch on its centre"), Case.Name, static_cast<int32>(Trick)), Model.HitButton(L.Centre(Trick)), Trick);
			}
		}
	}

	// Off, nothing extra shows, even in the air.
	Model.bTrickButtons = false;
	Model.SetRiderContext(InTheAir(false));
	for (const EKiteTouchButton Trick : TrickButtons)
	{
		TestFalse(*FString::Printf(TEXT("kitesurf.Touch.TrickButtons 0: button %d hidden"), static_cast<int32>(Trick)), Shown(Trick));
	}
	Model.bTrickButtons = true;

	// A grab held into the landing lets go: it must not still be held at the next take-off.
	Model.SetRiderContext(InTheAir());
	Model.PointerDown(3, L.Centre(EKiteTouchButton::GrabFront));
	Model.PointerDown(4, L.Centre(EKiteTouchButton::OneFoot));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(TEXT("In the air: the front grab and the one-footer held"), Frame.bGrabFront && Frame.bOneFoot && !Frame.bGrabBack);
	Model.SetRiderContext(OnTheWater());
	Frame = Model.ConsumeFrame();
	TestFalse(TEXT("Landed: the grab is let go"), Frame.bGrabFront || Frame.bOneFoot);
	Model.SetRiderContext(InTheAir());
	TestFalse(TEXT("and stays let go at the next take-off with the thumb still down"), Model.ConsumeFrame().bGrabFront);
	Model.ReleaseAll();

	// HOOK is held to act, so a stray touch on the water does not unhook: one press per hold, once
	// held HookHoldSeconds. PASS is a tap. Each is reported once, as the pad's Y and X are presses.
	Model.SetRiderContext(OnTheWater());
	TestTrue(TEXT("HOOK takes a touch on the water"), Model.PointerDown(5, L.Centre(EKiteTouchButton::Hook)));
	TestFalse(TEXT("A touch on HOOK does nothing yet"), Model.ConsumeFrame().bHookPressed);
	Model.AdvanceTime(0.5f * FKiteTouchModel::HookHoldSeconds);
	TestFalse(TEXT("nor half the hold"), Model.ConsumeFrame().bHookPressed);
	TestTrue(TEXT("Half held, the drawn hold is half full"), FMath::IsNearlyEqual(Model.GetHookHoldFraction(), 0.5f, 1e-3f));
	Model.AdvanceTime(0.6f * FKiteTouchModel::HookHoldSeconds);
	TestTrue(TEXT("Held long enough, HOOK reports a press"), Model.ConsumeFrame().bHookPressed);
	TestFalse(TEXT("once"), Model.ConsumeFrame().bHookPressed);
	Model.AdvanceTime(3.0f * FKiteTouchModel::HookHoldSeconds);
	TestFalse(TEXT("and only once per hold"), Model.ConsumeFrame().bHookPressed);
	Model.PointerUp(5, FVector2D::ZeroVector);
	Model.PointerDown(5, L.Centre(EKiteTouchButton::Hook));
	Model.AdvanceTime(0.5f * FKiteTouchModel::HookHoldSeconds);
	Model.PointerUp(5, FVector2D::ZeroVector);
	Model.AdvanceTime(FKiteTouchModel::HookHoldSeconds);
	TestFalse(TEXT("A short tap on HOOK never unhooks"), Model.ConsumeFrame().bHookPressed);
	Model.SetRiderContext(InTheAir(false));
	TestTrue(TEXT("PASS takes a touch in unhooked air"), Model.PointerDown(6, L.Centre(EKiteTouchButton::Pass)));
	TestTrue(TEXT("PASS reports a press"), Model.ConsumeFrame().bPassPressed);
	TestFalse(TEXT("once"), Model.ConsumeFrame().bPassPressed);
	Model.PointerUp(6, FVector2D::ZeroVector);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchGrabChord, "KiteSurf.Touch.GrabChordIsBoardOff", TouchTest::Flags)

bool FKiteSurfTouchGrabChord::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	const FVector2D Front = L.Centre(EKiteTouchButton::GrabFront);
	const FVector2D Back = L.Centre(EKiteTouchButton::GrabBack);
	auto Grabs = [&Model]()
	{
		const FKiteTouchFrame Frame = Model.ConsumeFrame();
		return FIntPoint(Frame.bGrabFront ? 1 : 0, Frame.bGrabBack ? 1 : 0);
	};

	Model.SetRiderContext(OnTheWater());
	TestFalse(TEXT("On the water there is no both-grabs spot"), Model.HitsGrabChord(L.GrabChordCentre));
	Model.SetRiderContext(InTheAir());
	TestTrue(TEXT("In the air the spot between the grabs presses both"), Model.HitsGrabChord(L.GrabChordCentre));
	TestFalse(TEXT("A grab's own centre presses only that grab"), Model.HitsGrabChord(Front) || Model.HitsGrabChord(Back));
	TestTrue(FString::Printf(TEXT("The spot is a thumb's width or near it (%.1f mm across)"), 2.0f * L.GrabChordRadius / L.UnitsPerMm), 2.0f * L.GrabChordRadius / L.UnitsPerMm >= 5.0f);

	// One thumb on the spot: both hands, the board-off (LB + RB on the pad). Lifting catches.
	TestTrue(TEXT("A thumb on the spot is taken"), Model.PointerDown(1, L.GrabChordCentre));
	TestEqual(TEXT("and holds both grabs"), Grabs(), FIntPoint(1, 1));
	Model.PointerUp(1, L.GrabChordCentre);
	TestEqual(TEXT("Lifted: both let go (the catch)"), Grabs(), FIntPoint(0, 0));

	// A grab, then roll on to the spot for the board-off, then back on to the other grab: the catch,
	// holding that hand's grab.
	Model.PointerDown(1, Front);
	TestEqual(TEXT("GRAB F: the front hand"), Grabs(), FIntPoint(1, 0));
	Model.PointerMove(1, 0.5 * (Front + L.GrabChordCentre));
	Model.PointerMove(1, L.GrabChordCentre);
	TestEqual(TEXT("Rolled on to the spot: both, the board-off"), Grabs(), FIntPoint(1, 1));
	Model.PointerMove(1, Back);
	TestEqual(TEXT("Rolled on to GRAB B: the front hand lets go (the catch), the back hand grabs"), Grabs(), FIntPoint(0, 1));
	Model.PointerMove(1, Back + FVector2D(0.0, 4.0 * L.Radius(EKiteTouchButton::GrabBack)));
	TestEqual(TEXT("Slid off the buttons: the grab is kept, as JUMP keeps its load"), Grabs(), FIntPoint(0, 1));
	Model.PointerUp(1, FVector2D::ZeroVector);
	TestEqual(TEXT("Lifted: nothing"), Grabs(), FIntPoint(0, 0));

	// Two fingers work as well.
	Model.PointerDown(1, Front);
	Model.PointerDown(2, Back);
	TestEqual(TEXT("A finger on each grab: both"), Grabs(), FIntPoint(1, 1));
	Model.PointerUp(2, FVector2D::ZeroVector);
	TestEqual(TEXT("One lifted: the other hand keeps its grab"), Grabs(), FIntPoint(1, 0));
	Model.ReleaseAll();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchTrickStick, "KiteSurf.Touch.BoardStickRotatesOnlyWhenTouchedForATrick", TouchTest::Flags)

bool FKiteSurfTouchTrickStick::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// The pad's rotation modifier (LT / LeftShift) has no button on touch: the board stick touched
	// down while JUMP is held (the pre-wind) or in the air (the rotation) holds IA_Rotate.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	const FVector2D Stick = L.BoardStickHome;
	const FVector2D Push = Stick + FVector2D(L.StickRadius, 0.0);

	// A carve held through the pop: a plain jump stays straight.
	Model.SetRiderContext(OnTheWater());
	Model.PointerDown(0, Stick);
	Model.PointerMove(0, Push);
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Riding: the stick carves, no rotation modifier"), Frame.BoardStick.X > 0.5f && !Frame.bRotate);
	Model.SetRiderContext(InTheAir());
	TestFalse(TEXT("The same touch held into the air: still no rotation"), Model.ConsumeFrame().bRotate);
	Model.PointerUp(0, Push);

	// Touched again in the air: the rotation stick.
	Model.PointerDown(0, Stick);
	Model.PointerMove(0, Push);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Touched down in the air: the rotation modifier is held with the stick"), Frame.bRotate && Frame.BoardStick.X > 0.5f && Model.IsBoardStickTrick());
	Model.SetRiderContext(OnTheWater());
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Landed with the thumb down: the stick is the board again"), !Frame.bRotate && Frame.BoardStick.X > 0.5f);
	Model.PointerUp(0, Push);

	// A thumb at rest on JUMP is not loading: the stick touched down then is the board's.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Model.PointerDown(0, Stick);
	TestFalse(TEXT("JUMP touched but not pulled down: the board stick is not a trick touch"), Model.ConsumeFrame().bRotate);
	Model.PointerUp(0, Stick);
	Model.PointerUp(1, FVector2D::ZeroVector);

	// The pre-wind: JUMP pulled down (loading), then the stick touched down.
	PullJump(Model, 1, 1.0f);
	Model.PointerDown(0, Stick);
	Model.PointerMove(0, Push);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Touched down while loading: the pre-wind (modifier and stick with the load)"), Frame.bJump && Frame.bRotate);
	Model.PointerUp(1, FVector2D::ZeroVector);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("JUMP let go (the pop), before the board leaves the water: the trick stick holds"), !Frame.bJump && Frame.bRotate);
	Model.SetRiderContext(InTheAir());
	TestTrue(TEXT("and carries into the air as the rotation"), Model.ConsumeFrame().bRotate);
	Model.SetRiderContext(OnTheWater());
	TestFalse(TEXT("until the landing"), Model.ConsumeFrame().bRotate);
	Model.PointerUp(0, Push);

	// The stick touched down first, JUMP after: the tail weight a plain load is taught with.
	Model.PointerDown(0, Stick);
	PullJump(Model, 1, 1.0f);
	TestFalse(TEXT("Stick first, then JUMP: a plain load with the board's carve and weight"), Model.ConsumeFrame().bRotate);
	Model.ReleaseAll();
	TestFalse(TEXT("Released: no rotation"), Model.ConsumeFrame().bRotate);

	// Off, the stick is only ever the board.
	Model.bTrickButtons = false;
	Model.SetRiderContext(InTheAir());
	Model.PointerDown(0, Stick);
	TestFalse(TEXT("kitesurf.Touch.TrickButtons 0: no rotation from the stick"), Model.ConsumeFrame().bRotate);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchTrickInjection, "KiteSurf.Touch.TrickButtonsTriggerTheirInputActions", TouchTest::Flags)

bool FKiteSurfTouchTrickInjection::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	UClass* RiderClass = StaticLoadClass(AKiteRiderPawn::StaticClass(), nullptr, TEXT("/Game/Blueprints/BP_KiteRider.BP_KiteRider_C"));
	if (!TestNotNull(TEXT("BP_KiteRider loads (it carries the input actions)"), RiderClass))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>(RiderClass) : nullptr;
	APlayerController* PC = World ? World->SpawnActor<APlayerController>() : nullptr;
	if (!TestTrue(TEXT("Pawn and controller spawned"), Pawn && PC))
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	Pawn->bStepSimulation = false;
	AKiteSurfGameMode::InitializeRide(Pawn, 600.0f);
	PC->SetPlayerState(World->SpawnActor<APlayerState>());
	PC->InitInputSystem();
	PC->Possess(Pawn);
	if (!Pawn->InputComponent)
	{
		UEnhancedInputComponent* NewInput = NewObject<UEnhancedInputComponent>(Pawn, TEXT("TouchTrickTestInput"));
		NewInput->RegisterComponent();
		Pawn->InputComponent = NewInput;
		Pawn->SetupPlayerInputComponent(NewInput);
	}
	UEnhancedPlayerInput* PlayerInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput);
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Pawn->InputComponent.Get());
	if (!TestNotNull(TEXT("Enhanced player input"), PlayerInput) || !TestNotNull(TEXT("The rider's Enhanced Input component"), Input))
	{
		World->DestroyWorld(false);
		return false;
	}
	constexpr float Dt = 1.0f / 60.0f;
	auto Step = [&](const FKiteTouchFrame& Touch)
	{
		KiteTouch::InjectFrame(*PlayerInput, *Pawn, Touch);
		PC->PlayerTick(Dt);
	};

	// The rider's context as the controls read it: riding, hooked in.
	const FKiteTouchRiderContext Riding = KiteTouch::RiderContextFor(*Pawn);
	TestTrue(TEXT("The new rider is on the water, hooked in, with no pass to make"), !Riding.bAirborne && Riding.bHooked && !Riding.bPassAvailable && !Riding.bBarLost);

	// Count each trick action's Started and Completed next to the rider's own bindings.
	struct FCounted { const TCHAR* Name; UInputAction* Action; int32 Started = 0; int32 Completed = 0; };
	FCounted Counted[] = {
		{ TEXT("IA_Rotate"), Pawn->GetRotateAction() },
		{ TEXT("IA_GrabFront"), Pawn->GetGrabFrontAction() },
		{ TEXT("IA_GrabBack"), Pawn->GetGrabBackAction() },
		{ TEXT("IA_OneFoot"), Pawn->GetOneFootAction() },
		{ TEXT("IA_Hook"), Pawn->GetHookAction() },
		{ TEXT("IA_Pass"), Pawn->GetPassAction() },
	};
	for (FCounted& Entry : Counted)
	{
		if (!TestNotNull(*FString::Printf(TEXT("BP_KiteRider has %s"), Entry.Name), Entry.Action))
		{
			World->DestroyWorld(false);
			return false;
		}
		Input->BindActionValueLambda(Entry.Action, ETriggerEvent::Started, [&Entry](const FInputActionValue&) { ++Entry.Started; });
		Input->BindActionValueLambda(Entry.Action, ETriggerEvent::Completed, [&Entry](const FInputActionValue&) { ++Entry.Completed; });
	}
	auto Reset = [&Counted]()
	{
		for (FCounted& Entry : Counted)
		{
			Entry.Started = 0;
			Entry.Completed = 0;
		}
	};
	auto Expect = [&](const TCHAR* What, const int32 (&Started)[6], const int32 (&Completed)[6])
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Counted); ++Index)
		{
			TestEqual(*FString::Printf(TEXT("%s: %s started"), What, Counted[Index].Name), Counted[Index].Started, Started[Index]);
			TestEqual(*FString::Printf(TEXT("%s: %s completed"), What, Counted[Index].Name), Counted[Index].Completed, Completed[Index]);
		}
	};

	// Each held button: Started when pressed, held while injected, Completed when let go.
	FKiteTouchFrame Rotate;
	Rotate.bRotate = true;
	Step(Rotate);
	TestTrue(TEXT("The trick stick holds the rider's rotation modifier"), Pawn->IsRotateHeld());
	Step(Rotate);
	Step(FKiteTouchFrame());
	TestFalse(TEXT("and lets it go with the thumb"), Pawn->IsRotateHeld());
	Expect(TEXT("Trick stick"), { 1, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 0, 0 });
	Reset();

	FKiteTouchFrame Held;
	Held.bGrabFront = true;
	Step(Held);
	Step(Held);
	Step(FKiteTouchFrame());
	Expect(TEXT("GRAB F"), { 0, 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0, 0 });
	Reset();
	Held = FKiteTouchFrame();
	Held.bOneFoot = true;
	Step(Held);
	Step(FKiteTouchFrame());
	Expect(TEXT("1 FOOT"), { 0, 0, 0, 1, 0, 0 }, { 0, 0, 0, 1, 0, 0 });
	Reset();

	// HOOK and PASS: one press each per tap.
	FKiteTouchFrame Tap;
	Tap.bHookPressed = true;
	Step(Tap);
	Step(FKiteTouchFrame());
	Step(FKiteTouchFrame());
	Tap = FKiteTouchFrame();
	Tap.bPassPressed = true;
	Step(Tap);
	Step(FKiteTouchFrame());
	Expect(TEXT("HOOK and PASS taps"), { 0, 0, 0, 0, 1, 1 }, { 0, 0, 0, 0, 1, 1 });
	Reset();

	// End to end from the model, with the phone's layout: in the air, one thumb on the spot between
	// the grabs starts both grab actions (the board-off chord, LB + RB); lifting it completes both.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	Model.SetRiderContext(InTheAir());
	Model.PointerDown(1, Model.GetLayout().GrabChordCentre);
	Step(Model.ConsumeFrame());
	Step(Model.ConsumeFrame());
	Model.PointerUp(1, FVector2D::ZeroVector);
	Step(Model.ConsumeFrame());
	Expect(TEXT("Both-grabs spot"), { 0, 1, 1, 0, 0, 0 }, { 0, 1, 1, 0, 0, 0 });
	Reset();

	// And on the water, HOOK in the rider's own context: one hook press.
	Model.SetRiderContext(KiteTouch::RiderContextFor(*Pawn));
	TestTrue(TEXT("Riding: HOOK shows"), Model.IsButtonShown(EKiteTouchButton::Hook));
	Model.PointerDown(2, Model.GetLayout().Centre(EKiteTouchButton::Hook));
	Step(Model.ConsumeFrame());
	Model.AdvanceTime(FKiteTouchModel::HookHoldSeconds);
	Step(Model.ConsumeFrame());
	Step(Model.ConsumeFrame());
	Model.PointerUp(2, FVector2D::ZeroVector);
	Step(Model.ConsumeFrame());
	Expect(TEXT("HOOK from the model"), { 0, 0, 0, 0, 1, 0 }, { 0, 0, 0, 0, 1, 0 });

	World->DestroyWorld(false);
	return true;
}

// ---------------------------------------------------------------------------------------------
// JUMP as the power stick (EKiteTouchPowerMode::Stick, the default): the bar under the right thumb.
// Down is power and loads the pop, letting go there pops, the middle and the depower side never jump.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickSheet, "KiteSurf.Touch.JumpStickDragUpDownChangesSheet", TouchTest::Flags)

bool FKiteSurfTouchJumpStickSheet::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	using namespace KiteTouchSizes;
	// The mapping alone: a deadzone, a monotonic ramp to the throw, up the mirror of down.
	const float R = 90.0f;
	TestEqual(TEXT("No travel is no power"), KiteTouch::PowerStickValue(0.0f, R, PowerStickDeadzone, PowerStickCurve), 0.0f);
	TestEqual(TEXT("Inside the deadzone, down, is no power"), KiteTouch::PowerStickValue(0.9f * PowerStickDeadzone * R, R, PowerStickDeadzone, PowerStickCurve), 0.0f);
	TestEqual(TEXT("and up"), KiteTouch::PowerStickValue(-0.9f * PowerStickDeadzone * R, R, PowerStickDeadzone, PowerStickCurve), 0.0f);
	float Last = 0.0f;
	for (float Travel = PowerStickDeadzone + 0.05f; Travel <= 1.0f; Travel += 0.05f)
	{
		const float Down = KiteTouch::PowerStickValue(Travel * R, R, PowerStickDeadzone, PowerStickCurve);
		const float Up = KiteTouch::PowerStickValue(-Travel * R, R, PowerStickDeadzone, PowerStickCurve);
		TestTrue(FString::Printf(TEXT("Further down is more power (%.2f of the throw: %.3f after %.3f)"), Travel, Down, Last), Down > Last);
		TestNearlyEqual(FString::Printf(TEXT("Up is the mirror of down at %.2f"), Travel), Up, -Down, 1e-5f);
		Last = Down;
	}
	TestNearlyEqual(TEXT("The full throw is the bar fully in"), KiteTouch::PowerStickValue(R, R, PowerStickDeadzone, PowerStickCurve), 1.0f, 1e-5f);
	TestNearlyEqual(TEXT("and past it stays full"), KiteTouch::PowerStickValue(3.0f * R, R, PowerStickDeadzone, PowerStickCurve), 1.0f, 1e-5f);
	TestNearlyEqual(TEXT("The full throw up is the bar fully out"), KiteTouch::PowerStickValue(-R, R, PowerStickDeadzone, PowerStickCurve), -1.0f, 1e-5f);
	const float Half = KiteTouch::PowerStickValue(0.5f * R, R, PowerStickDeadzone, PowerStickCurve);
	TestTrue(FString::Printf(TEXT("Half the throw is under half the power: finer round the middle (%.3f)"), Half), Half > 0.2f && Half < 0.5f);

	// On the controls: the stick centres where the thumb lands on JUMP, and reads up and down from there.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	TestEqual(TEXT("The power is the stick's by default"), Model.GetPowerMode(), EKiteTouchPowerMode::Stick);
	TestNearlyEqual(TEXT("The throw is 9 mm on the phone"), L.PowerStickRadius / L.UnitsPerMm, PowerStickRadiusMm, 0.01f);
	TestTrue(TEXT("and stays inside JUMP's disc from its centre"), L.PowerStickRadius < L.Radius(EKiteTouchButton::Jump));
	Model.SetRiderContext(OnTheWater());

	// Landing off centre is still the middle: touching JUMP changes nothing.
	const FVector2D Landed = L.Centre(EKiteTouchButton::Jump) + FVector2D(-0.4f, 0.5f) * L.Radius(EKiteTouchButton::Jump);
	TestTrue(TEXT("A thumb on JUMP is taken"), Model.PointerDown(1, Landed));
	TestTrue(TEXT("and is on the control"), Model.IsHeld(EKiteTouchButton::Jump) && Model.GetJumpStick().IsActive());
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestEqual(TEXT("Touching JUMP off its centre moves the bar nowhere"), Frame.Sheet, 0.0f);
	TestFalse(TEXT("and does not load"), Frame.bJump);

	Model.PointerMove(1, Landed + FVector2D(0.0f, 0.5f * PowerStickDeadzone * L.PowerStickRadius));
	TestEqual(TEXT("A wobble inside the deadzone moves the bar nowhere"), Model.ConsumeFrame().Sheet, 0.0f);
	Model.PointerMove(1, Landed + FVector2D(0.0f, 0.3f * L.PowerStickRadius));
	const float Little = Model.ConsumeFrame().Sheet;
	Model.PointerMove(1, Landed + FVector2D(0.0f, 0.7f * L.PowerStickRadius));
	const float More = Model.ConsumeFrame().Sheet;
	Model.PointerMove(1, Landed + FVector2D(0.0f, L.PowerStickRadius));
	const float Full = Model.ConsumeFrame().Sheet;
	TestTrue(FString::Printf(TEXT("Down pulls the bar in, further is more (%.2f, %.2f, %.2f)"), Little, More, Full), Little > 0.0f && More > Little && Full > More);
	TestNearlyEqual(TEXT("The full throw down is the bar fully in"), Full, 1.0f, 1e-4f);

	Model.PointerMove(1, Landed + FVector2D(0.0f, -0.5f * L.PowerStickRadius));
	const float Out = Model.ConsumeFrame().Sheet;
	TestTrue(FString::Printf(TEXT("Up lets the bar out (%.2f)"), Out), Out < -0.2f);
	Model.PointerMove(1, Landed + FVector2D(0.0f, -L.PowerStickRadius));
	TestNearlyEqual(TEXT("The full throw up is the bar fully out"), Model.ConsumeFrame().Sheet, -1.0f, 1e-4f);

	// Sideways is nothing: the thumb's arc across the disc does not move the bar.
	Model.PointerMove(1, Landed + FVector2D(0.8f * L.PowerStickRadius, 0.0f));
	TestEqual(TEXT("Sideways travel alone is no power"), Model.ConsumeFrame().Sheet, 0.0f);
	Model.PointerMove(1, Landed + FVector2D(-0.8f * L.PowerStickRadius, 0.6f * L.PowerStickRadius));
	TestNearlyEqual(TEXT("and does not change what the travel down gives"), Model.ConsumeFrame().Sheet, KiteTouch::PowerStickValue(0.6f, 1.0f, PowerStickDeadzone, PowerStickCurve), 1e-3f);

	// Dragged past the throw the stick comes along, so easing back starts at once.
	Model.PointerMove(1, Landed + FVector2D(0.0f, 3.0f * L.PowerStickRadius));
	TestNearlyEqual(TEXT("Past the throw is still the bar fully in"), Model.ConsumeFrame().Sheet, 1.0f, 1e-4f);
	Model.PointerMove(1, Landed + FVector2D(0.0f, 2.5f * L.PowerStickRadius));
	const float Eased = Model.ConsumeFrame().Sheet;
	TestTrue(FString::Printf(TEXT("and easing back half a throw from there eases the bar at once (%.2f)"), Eased), Eased < 0.6f && Eased > 0.0f);

	Model.PointerUp(1, FVector2D::ZeroVector);
	Frame = Model.ConsumeFrame();
	TestEqual(TEXT("The thumb lifted: no sheet input (the rider's bar returns to the middle, or stays, by BAR TO MIDDLE)"), Frame.Sheet, 0.0f);
	TestFalse(TEXT("and the stick is idle"), Model.GetJumpStick().IsActive());

	// Drag kite mode: the JUMP stick's power applies there too, with the kite stick's.
	Model.SetKiteMode(EKiteTouchKiteMode::Drag);
	PullJump(Model, 1, -1.0f);
	TestNearlyEqual(TEXT("Drag kite mode: JUMP pushed up still lets the bar out"), Model.ConsumeFrame().Sheet, -1.0f, 1e-4f);
	const FVector2D RightFree(L.ViewSize.X * 0.6, L.ViewSize.Y * 0.6);
	Model.PointerDown(2, RightFree);
	Model.PointerMove(2, RightFree + FVector2D(0.0f, L.StickRadius));
	TestNearlyEqual(TEXT("and adds to the kite stick's (full in and full out cancel)"), Model.ConsumeFrame().Sheet, 0.0f, 1e-3f);
	Model.ReleaseAll();

	// With the power on the phone's pitch, JUMP is not a stick.
	Model.SetKiteMode(EKiteTouchKiteMode::Tilt);
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);
	PullJump(Model, 1, 1.0f);
	Frame = Model.ConsumeFrame();
	TestEqual(TEXT("TOUCH POWER: TILT: sliding on JUMP is no power"), Frame.Sheet, 0.0f);
	TestTrue(TEXT("and JUMP is the plain button: touched, it loads"), Frame.bJump);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickPop, "KiteSurf.Touch.JumpStickPullDownThenReleasePops", TouchTest::Flags)

bool FKiteSurfTouchJumpStickPop::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	using namespace KiteTouchSizes;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	Model.SetRiderContext(OnTheWater());

	// Pulled down past the load threshold, IA_Jump is held with the bar coming in: the load.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	TestFalse(TEXT("Touched: not loading yet"), Model.ConsumeFrame().bJump);
	Model.PointerMove(1, JumpAt(L, 0.3f));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("A little down is a little power (%.2f), under the load threshold"), Frame.Sheet), Frame.Sheet > 0.0f && Frame.Sheet < JumpLoadPower);
	TestFalse(TEXT("and does not load"), Frame.bJump || Model.IsJumpDown());
	Model.PointerMove(1, JumpAt(L, 0.8f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Pulled down, the bar comes in (%.2f)"), Frame.Sheet), Frame.Sheet > JumpLoadPower);
	TestTrue(TEXT("and the pop loads: IA_Jump held"), Frame.bJump && Model.IsJumpDown());
	TestFalse(TEXT("with nothing cancelled"), Frame.bJumpCancel);
	for (int32 Index = 0; Index < 30; ++Index)
	{
		Model.AdvanceTime(1.0f / 60.0f);
		Frame = Model.ConsumeFrame();
	}
	TestTrue(TEXT("Held there, the load stays held"), Frame.bJump && !Frame.bJumpCancel);

	// The thumb lifted while pulled down: IA_Jump is let go as a button is, which is the rider's pop.
	TestTrue(TEXT("Lifting the thumb is taken"), Model.PointerUp(1, JumpAt(L, 0.8f)));
	Frame = Model.ConsumeFrame();
	TestFalse(TEXT("Let go pulled down: IA_Jump is released"), Frame.bJump);
	TestFalse(TEXT("as a release, not a cancel: the pop"), Frame.bJumpCancel);
	TestEqual(TEXT("and the bar input goes with the thumb"), Frame.Sheet, 0.0f);

	// The lift's own position is not what decides (some platforms report none): the stick is let go where it was.
	PullJump(Model, 1, 1.0f);
	TestTrue(TEXT("Pulled down again: loading"), Model.ConsumeFrame().bJump);
	Model.PointerUp(1, FVector2D::ZeroVector);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("A lift reported at the screen's corner is still the pop"), !Frame.bJump && !Frame.bJumpCancel);

	// A pull and a let go inside one frame still press and release IA_Jump: a flick down pops.
	PullJump(Model, 1, 1.0f);
	Model.PointerUp(1, JumpAt(L, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("A flick down inside one frame presses IA_Jump for that frame"), Frame.bJump && !Frame.bJumpCancel);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("and releases it the next: the pop"), !Frame.bJump && !Frame.bJumpCancel);

	// Just inside the hysteresis: still loading, so letting go there still pops.
	PullJump(Model, 1, 1.0f);
	Model.ConsumeFrame();
	const float BetweenTravel = PowerStickDeadzone + (1.0f - PowerStickDeadzone) * FMath::Pow(0.5f * (JumpLoadPower + JumpUnloadPower), 1.0f / PowerStickCurve);
	Model.PointerMove(1, JumpAt(L, BetweenTravel));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Eased to between the two thresholds (%.2f): the load holds"), Frame.Sheet), Frame.Sheet < JumpLoadPower && Frame.Sheet > JumpUnloadPower && Frame.bJump);
	Model.PointerUp(1, JumpAt(L, BetweenTravel));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("and letting go there pops"), !Frame.bJump && !Frame.bJumpCancel);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickNeutral, "KiteSurf.Touch.JumpStickReleaseAtNeutralDoesNotPop", TouchTest::Flags)

bool FKiteSurfTouchJumpStickNeutral::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	Model.SetRiderContext(OnTheWater());
	auto NeverJumps = [&](const TCHAR* What, int32 Frames)
	{
		bool bJumped = false;
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Model.AdvanceTime(1.0f / 60.0f);
			bJumped |= Model.ConsumeFrame().bJump;
		}
		TestFalse(What, bJumped);
	};

	// A tap, and a thumb at rest: IA_Jump is never pressed, so there is nothing to release.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Model.PointerUp(1, L.Centre(EKiteTouchButton::Jump));
	NeverJumps(TEXT("A tap on JUMP presses nothing"), 5);
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	NeverJumps(TEXT("A thumb resting on JUMP for two seconds presses nothing"), 120);
	Model.PointerMove(1, JumpAt(L, 0.1f));
	NeverJumps(TEXT("nor does its wobble"), 5);
	Model.PointerUp(1, JumpAt(L, 0.1f));
	NeverJumps(TEXT("and lifting it presses nothing"), 5);

	// Loaded, then eased back to the middle: the load is cancelled, and the lift that follows is not a pop.
	PullJump(Model, 1, 1.0f);
	TestTrue(TEXT("Pulled down: loading"), Model.ConsumeFrame().bJump);
	Model.PointerMove(1, JumpAt(L, 0.0f));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestFalse(TEXT("Eased back to the middle: IA_Jump is no longer held"), Frame.bJump || Model.IsJumpDown());
	TestTrue(TEXT("and the frame says it was cancelled, not released"), Frame.bJumpCancel);
	TestEqual(TEXT("with the bar input back at nothing"), Frame.Sheet, 0.0f);
	Frame = Model.ConsumeFrame();
	TestFalse(TEXT("The cancel is said once"), Frame.bJumpCancel);
	Model.PointerUp(1, JumpAt(L, 0.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("The thumb lifted at the middle: nothing pressed, nothing to pop"), !Frame.bJump && !Frame.bJumpCancel);
	NeverJumps(TEXT("nor afterwards"), 5);

	// Cancelled and pulled down again without lifting: it loads again, and that one pops.
	PullJump(Model, 1, 1.0f);
	Model.ConsumeFrame();
	Model.PointerMove(1, JumpAt(L, 0.0f));
	TestTrue(TEXT("Cancelled"), Model.ConsumeFrame().bJumpCancel);
	Model.PointerMove(1, JumpAt(L, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Pulled down again under the same thumb: loading again"), Frame.bJump && !Frame.bJumpCancel);
	Model.PointerUp(1, JumpAt(L, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("and let go there: the pop"), !Frame.bJump && !Frame.bJumpCancel);

	// The controls hiding (the pause menu) let go of everything without a press left over.
	PullJump(Model, 1, 1.0f);
	Model.ReleaseAll();
	NeverJumps(TEXT("Released by the controls hiding: no press is left to report"), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickDepowered, "KiteSurf.Touch.JumpStickReleaseDepoweredDoesNotPop", TouchTest::Flags)

bool FKiteSurfTouchJumpStickDepowered::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	Model.SetRiderContext(OnTheWater());

	// Pushed up from the start: depower, and never a press.
	PullJump(Model, 1, -1.0f);
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestNearlyEqual(TEXT("Pushed up: the bar fully out"), Frame.Sheet, -1.0f, 1e-4f);
	TestFalse(TEXT("and IA_Jump not pressed"), Frame.bJump || Frame.bJumpCancel);
	Model.PointerUp(1, JumpAt(L, -1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Let go on the depower side: nothing"), !Frame.bJump && !Frame.bJumpCancel);

	// The owner's cancel: loaded, then pushed all the way up and let go. No pop.
	PullJump(Model, 1, 1.0f);
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Frame = Model.ConsumeFrame();
	}
	TestTrue(TEXT("Loaded"), Frame.bJump);
	Model.PointerMove(1, JumpAt(L, -1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Pushed up from a load: the load is cancelled"), !Frame.bJump && Frame.bJumpCancel);
	TestTrue(FString::Printf(TEXT("and the bar goes out (%.2f)"), Frame.Sheet), Frame.Sheet < -0.5f);
	Model.PointerUp(1, JumpAt(L, -1.0f));
	bool bAnything = false;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Frame = Model.ConsumeFrame();
		bAnything |= Frame.bJump || Frame.bJumpCancel;
	}
	TestFalse(TEXT("The thumb lifted fully depowered: no press, no release, no pop"), bAnything);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickTuck, "KiteSurf.Touch.JumpStickHoldInAirTucks", TouchTest::Flags)

bool FKiteSurfTouchJumpStickTuck::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();

	// In the air a thumb on JUMP is the tuck, wherever the stick is; the stick is still the bar.
	Model.SetRiderContext(InTheAir());
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(TEXT("In the air, touching JUMP holds IA_Jump: the tuck"), Frame.bJump && Model.IsJumpDown());
	TestEqual(TEXT("with the bar where it was"), Frame.Sheet, 0.0f);
	Model.PointerMove(1, JumpAt(L, -0.8f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Pushed up in the air: still tucked, the bar out (%.2f)"), Frame.Sheet), Frame.bJump && !Frame.bJumpCancel && Frame.Sheet < -0.5f);
	Model.PointerMove(1, JumpAt(L, 0.8f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Pulled down in the air: still tucked, the bar in (%.2f)"), Frame.Sheet), Frame.bJump && Frame.Sheet > 0.5f);
	Model.PointerUp(1, JumpAt(L, 0.8f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Lifted in the air: the tuck is let go (a release: in the air it pops nothing)"), !Frame.bJump && !Frame.bJumpCancel);

	// Held at the middle into the landing: on the water that is not a load, so it is cancelled, not popped.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	TestTrue(TEXT("Tucked again"), Model.ConsumeFrame().bJump);
	Model.SetRiderContext(OnTheWater());
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Landed with the thumb at rest on JUMP: IA_Jump is cancelled, no pop off the landing"), !Frame.bJump && Frame.bJumpCancel);
	Model.PointerUp(1, L.Centre(EKiteTouchButton::Jump));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("and lifting it then is nothing"), !Frame.bJump && !Frame.bJumpCancel);

	// Held pulled down into the landing: the crouch carries on as the load, and letting go pops.
	Model.SetRiderContext(InTheAir());
	PullJump(Model, 1, 1.0f);
	TestTrue(TEXT("Tucked with the bar in"), Model.ConsumeFrame().bJump);
	Model.SetRiderContext(OnTheWater());
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Landed pulled down: still held (the crouch through the landing, then the load)"), Frame.bJump && !Frame.bJumpCancel);
	Model.PointerUp(1, JumpAt(L, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Let go there: the pop"), !Frame.bJump && !Frame.bJumpCancel);

	// Lifted off the water by the kite with the thumb at rest on JUMP: from then it is the tuck.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	TestFalse(TEXT("At rest on the water: not held"), Model.ConsumeFrame().bJump);
	Model.SetRiderContext(InTheAir());
	TestTrue(TEXT("In the air under the same thumb: the tuck"), Model.ConsumeFrame().bJump);
	Model.ReleaseAll();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickKeepsTheTouch, "KiteSurf.Touch.JumpStickDragDoesNotPressTrickButtons", TouchTest::Flags)

bool FKiteSurfTouchJumpStickKeepsTheTouch::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();

	// In the air the grabs, the spot between them and 1 FOOT are round JUMP; unhooked, PASS too.
	Model.SetRiderContext(InTheAir(false));
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	const EKiteTouchButton AirButtons[] = { EKiteTouchButton::GrabBack, EKiteTouchButton::GrabFront, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass };
	for (const EKiteTouchButton Button : AirButtons)
	{
		TestEqual(TEXT("The button is there to press"), Model.HitButton(L.Centre(Button)), Button);
		Model.PointerMove(1, L.Centre(Button));
		const FKiteTouchFrame Frame = Model.ConsumeFrame();
		TestFalse(FString::Printf(TEXT("The JUMP thumb dragged on to trick button %d presses no trick button"), static_cast<int32>(Button)),
			Frame.bGrabFront || Frame.bGrabBack || Frame.bOneFoot || Frame.bPassPressed || Frame.bHookPressed);
		TestTrue(TEXT("and is still the stick's"), Model.GetJumpStick().IsActive() && Frame.bJump);
	}
	Model.PointerMove(1, L.GrabChordCentre);
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestFalse(TEXT("nor the spot between the grabs (the board-off)"), Frame.bGrabFront || Frame.bGrabBack);
	// The trick buttons stay reachable for another finger while the stick is held.
	TestTrue(TEXT("Another finger on GRAB B is taken while the thumb holds the stick"), Model.PointerDown(2, L.Centre(EKiteTouchButton::GrabBack)));
	TestTrue(TEXT("and grabs"), Model.ConsumeFrame().bGrabBack);
	Model.PointerUp(2, L.Centre(EKiteTouchButton::GrabBack));
	TestTrue(TEXT("Lifting the stick's thumb over a trick button is taken by the stick"), Model.PointerUp(1, L.GrabChordCentre));
	Frame = Model.ConsumeFrame();
	TestFalse(TEXT("and presses nothing"), Frame.bGrabFront || Frame.bGrabBack || Frame.bOneFoot || Frame.bPassPressed);

	// On the water HOOK sits beside JUMP and fires when held: a stick thumb resting over it never unhooks.
	Model.SetRiderContext(OnTheWater());
	TestTrue(TEXT("HOOK shows on the water"), Model.IsButtonShown(EKiteTouchButton::Hook));
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Model.PointerMove(1, L.Centre(EKiteTouchButton::Hook));
	bool bHooked = false;
	for (int32 Index = 0; Index < 60; ++Index)
	{
		Model.AdvanceTime(1.0f / 60.0f);
		bHooked |= Model.ConsumeFrame().bHookPressed;
	}
	TestFalse(TEXT("The JUMP thumb held over HOOK for a second does not unhook"), bHooked || Model.IsHeld(EKiteTouchButton::Hook));
	Model.PointerUp(1, L.Centre(EKiteTouchButton::Hook));

	// And the other way: a thumb that began on a trick button does not become the stick.
	Model.SetRiderContext(InTheAir());
	Model.PointerDown(3, L.Centre(EKiteTouchButton::GrabBack));
	Model.PointerMove(3, JumpAt(L, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("A grab's thumb slid on to JUMP keeps the grab and is no power"), Frame.bGrabBack && Frame.Sheet == 0.0f && !Model.GetJumpStick().IsActive());
	Model.ReleaseAll();

	// The stick changes no sizes or places: JUMP's box and the gauges' keep-out are what they were.
	const FKiteTouchLayout Fresh = PhoneLayout();
	TestTrue(TEXT("JUMP is where the layout put it"), Fresh.Centre(EKiteTouchButton::Jump).Equals(L.Centre(EKiteTouchButton::Jump)));
	Model.SetRiderContext(OnTheWater());
	const int32 IdleBoxes = KiteTouch::ReservedBoxes(Model).Num();
	PullJump(Model, 1, 1.0f);
	TestEqual(TEXT("Working the stick reserves no more of the HUD than JUMP idle"), KiteTouch::ReservedBoxes(Model).Num(), IdleBoxes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchPitchNoPower, "KiteSurf.Touch.PitchNoLongerPowersByDefault", TouchTest::Flags)

bool FKiteSurfTouchPitchNoPower::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	const float Hold = KiteTilt::DefaultHoldPitchDeg;
	FKiteTiltBar Bar;
	Bar.Calibrate(KiteTilt::ScreenUpFor(0.0f, Hold));
	const FVector Tipped = KiteTilt::ScreenUpFor(10.0f, Hold + 15.0f);
	TestTrue(FString::Printf(TEXT("The hold used here would be power on the tilt bar (%.2f)"), Bar.GetSheet(Tipped)), Bar.GetSheet(Tipped) > 0.5f);

	// The default: the roll steers, the pitch does nothing, and the stick's power in the frame stays.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	FVector2D Out = KiteTouch::ApplyTiltToFrame(Bar, Tipped, Model.GetPowerMode(), Frame);
	TestTrue(FString::Printf(TEXT("Rolled, the phone still steers (%.2f)"), Frame.Steer), Frame.Steer > 0.3f);
	TestEqual(TEXT("Tipped towards the player, the bar input stays at nothing"), Frame.Sheet, 0.0f);
	TestEqual(TEXT("and the tilt reports no power of its own"), static_cast<float>(Out.Y), 0.0f);
	const FVector Away = KiteTilt::ScreenUpFor(0.0f, Hold - 18.0f);
	Frame = Model.ConsumeFrame();
	KiteTouch::ApplyTiltToFrame(Bar, Away, Model.GetPowerMode(), Frame);
	TestEqual(TEXT("Tipped away, the same"), Frame.Sheet, 0.0f);

	PullJump(Model, 1, -0.7f);
	Frame = Model.ConsumeFrame();
	const float StickPower = Frame.Sheet;
	KiteTouch::ApplyTiltToFrame(Bar, Tipped, Model.GetPowerMode(), Frame);
	TestTrue(FString::Printf(TEXT("The JUMP stick pushed up with the phone tipped towards you: the stick's depower stands (%.2f)"), Frame.Sheet), StickPower < -0.3f && Frame.Sheet == StickPower);
	Model.ReleaseAll();

	// TOUCH POWER: TILT brings the pitch back.
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);
	Frame = Model.ConsumeFrame();
	Out = KiteTouch::ApplyTiltToFrame(Bar, Tipped, Model.GetPowerMode(), Frame);
	TestNearlyEqual(TEXT("With TOUCH POWER: TILT the pitch is the power again"), Frame.Sheet, Bar.GetSheet(Tipped), 1e-5f);
	TestNearlyEqual(TEXT("and is what the tilt reports"), static_cast<float>(Out.Y), Frame.Sheet, 1e-5f);
	TestTrue(TEXT("with the steering unchanged"), Frame.Steer > 0.3f);
	return true;
}

// The stick through the rider's own input: pulled down loads and brings the bar in, let go pops; eased
// back or pushed up, the load goes and the release that follows pops nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpStickInjection, "KiteSurf.Touch.JumpStickPopsAndCancelsThroughEnhancedInput", TouchTest::Flags)

bool FKiteSurfTouchJumpStickInjection::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	UClass* RiderClass = StaticLoadClass(AKiteRiderPawn::StaticClass(), nullptr, TEXT("/Game/Blueprints/BP_KiteRider.BP_KiteRider_C"));
	if (!TestNotNull(TEXT("BP_KiteRider loads (it carries the input actions)"), RiderClass))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>(RiderClass) : nullptr;
	APlayerController* PC = World ? World->SpawnActor<APlayerController>() : nullptr;
	if (!TestTrue(TEXT("Pawn and controller spawned"), Pawn && PC))
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	Pawn->bStepSimulation = false;
	AKiteSurfGameMode::InitializeRide(Pawn, 600.0f);
	PC->SetPlayerState(World->SpawnActor<APlayerState>());
	PC->InitInputSystem();
	PC->Possess(Pawn);
	if (!Pawn->InputComponent)
	{
		UEnhancedInputComponent* Input = NewObject<UEnhancedInputComponent>(Pawn, TEXT("TouchTestInput"));
		Input->RegisterComponent();
		Pawn->InputComponent = Input;
		Pawn->SetupPlayerInputComponent(Input);
	}
	UEnhancedPlayerInput* PlayerInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput);
	UBoardMovementComponent* Board = Pawn->GetBoardMovement();
	if (!TestNotNull(TEXT("The controller's input is Enhanced Input"), PlayerInput) || !TestNotNull(TEXT("Board"), Board) || !TestNotNull(TEXT("The rider has its input component"), Pawn->InputComponent.Get()))
	{
		World->DestroyWorld(false);
		return false;
	}

	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	constexpr float Dt = 1.0f / 60.0f;
	// A frame of the game as UKiteSurfTouchControls::Tick runs it: the rider's state into the controls,
	// their frame into the rider's actions, then the input tick.
	auto Step = [&](int32 Frames = 1)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Model.SetRiderContext(KiteTouch::RiderContextFor(*Pawn));
			Model.AdvanceTime(Dt);
			KiteTouch::InjectFrame(*PlayerInput, *Pawn, Model.ConsumeFrame());
			PC->PlayerTick(Dt);
		}
	};
	auto OnTheWaterNow = [&]() { return Board->GetBoardState() != EBoardState::Airborne; };
	TestTrue(TEXT("The rider starts on the water"), OnTheWaterNow());

	// A thumb at rest, then a tap.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Step(30);
	TestFalse(TEXT("A thumb at rest on JUMP does not load the edge"), Board->IsLoadHeld());
	TestNearlyEqual(TEXT("or move the bar"), Pawn->GetSheetRateInput(), 0.0f, 1e-4f);
	Model.PointerUp(1, L.Centre(EKiteTouchButton::Jump));
	Step(3);
	TestTrue(TEXT("Lifting it: still on the water"), OnTheWaterNow());

	// Pulled down: the load and the bar. Eased back to the middle: the load goes, nothing pops.
	PullJump(Model, 1, 1.0f);
	Step(20);
	TestTrue(TEXT("JUMP pulled down: the rider loads the edge"), Board->IsLoadHeld());
	TestNearlyEqual(TEXT("and the bar input is fully in"), Pawn->GetSheetRateInput(), 1.0f, 1e-3f);
	Model.PointerMove(1, JumpAt(L, 0.0f));
	Step(3);
	TestFalse(TEXT("Eased back to the middle: the load is let go"), Board->IsLoadHeld());
	TestTrue(TEXT("without a pop: the rider is still on the water"), OnTheWaterNow());
	TestNearlyEqual(TEXT("and the bar input is let go"), Pawn->GetSheetRateInput(), 0.0f, 1e-4f);
	Model.PointerUp(1, JumpAt(L, 0.0f));
	Step(3);
	TestTrue(TEXT("The thumb lifted at the middle: no pop"), OnTheWaterNow());

	// Loaded, pushed all the way up, let go: fully depowered, no pop.
	PullJump(Model, 1, 1.0f);
	Step(20);
	TestTrue(TEXT("Loaded again"), Board->IsLoadHeld());
	Model.PointerMove(1, JumpAt(L, -1.0f));
	Step(3);
	TestFalse(TEXT("Pushed up: the load is let go"), Board->IsLoadHeld());
	TestNearlyEqual(TEXT("and the bar input is fully out"), Pawn->GetSheetRateInput(), -1.0f, 1e-3f);
	Model.PointerUp(1, JumpAt(L, -1.0f));
	Step(3);
	TestTrue(TEXT("The thumb lifted fully depowered: no pop"), OnTheWaterNow());
	TestFalse(TEXT("and no load left held"), Board->IsLoadHeld());

	// Pulled down and let go: the pop.
	PullJump(Model, 1, 1.0f);
	Step(20);
	TestTrue(TEXT("Loaded once more"), Board->IsLoadHeld());
	Model.PointerUp(1, JumpAt(L, 1.0f));
	Step(2);
	TestFalse(TEXT("JUMP let go pulled down: the rider pops off the water"), OnTheWaterNow());
	TestFalse(TEXT("and the load is spent"), Board->IsLoadHeld());

	// In the air (the pop put the board there): a touch on JUMP is the tuck, the stick still the bar.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Step(3);
	TestTrue(FString::Printf(TEXT("In the air a thumb on JUMP tucks (%.2f)"), Pawn->GetTuck()), Pawn->GetTuck() > 0.5f);
	Model.PointerMove(1, JumpAt(L, -1.0f));
	Step(2);
	TestTrue(TEXT("and pushed up it stays tucked"), Pawn->GetTuck() > 0.5f);
	TestNearlyEqual(TEXT("with the bar input fully out"), Pawn->GetSheetRateInput(), -1.0f, 1e-3f);
	Model.PointerUp(1, JumpAt(L, -1.0f));
	Step(3);
	TestNearlyEqual(TEXT("Lifted: the tuck is let go"), Pawn->GetTuck(), 0.0f, 1e-4f);

	World->DestroyWorld(false);
	return true;
}

#endif
