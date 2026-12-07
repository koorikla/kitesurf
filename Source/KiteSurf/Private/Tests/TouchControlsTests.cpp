#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "Misc/AutomationTest.h"
#include "UI/KiteSurfTouchInput.h"
#include "UI/KiteSurfTouchControls.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfSaveGame.h"
#include "KiteRiderPawn.h"
#include "Tricks/GrabState.h"
#include "Tricks/BoardOffState.h"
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

	/** The desktop check's view: 1311x603 as an iPhone 17 Pro (145 mm wide), with its safe insets (about 10 mm at the sides, 3.5 mm at the bottom). */
	const FVector2D DesktopView(1311.0, 603.0);
	const FVector4f DesktopInsets(90.0f, 0.0f, 90.0f, 32.0f);
	const float DesktopUnitsPerMm = 1311.0f / 145.0f;

	/** Where a thumb is for this deflection of the board stick from its fixed base (x right, y up; 1 is the rim). */
	FVector2D StickAt(const FKiteTouchLayout& L, float X, float YUp)
	{
		return L.BoardStickHome + FVector2D(X, -YUp) * L.StickRadius;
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

// The kite stick (Drag mode) floats; the board stick does not (KiteSurf.Touch.BoardStickFixedCentre).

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
		// from the side and the bottom.
		const FVector2D Board = L.BoardStickHome;
		const float BoardSideMm = static_cast<float>(Board.X) / U;
		const float BoardBottomMm = static_cast<float>(View.Y - Board.Y) / U;
		TestTrue(*FString::Printf(TEXT("%s: the board stick's base is in the bottom left thumb corner (%.1f mm from the side, %.1f mm up)"), *Name, BoardSideMm, BoardBottomMm),
			BoardSideMm >= 20.0f && BoardSideMm <= 30.0f && BoardBottomMm >= 15.0f && BoardBottomMm <= 25.0f);
		TestTrue(*FString::Printf(TEXT("%s: its full throw is inside the safe area and the left zone"), *Name),
			Board.X - L.StickRadius >= L.Safe.Min.X - 1e-3 && Board.Y + L.StickRadius <= L.Safe.Max.Y + 1e-3 && Board.Y - L.StickRadius >= L.LeftZone.Min.Y && Board.X + L.StickRadius <= L.LeftZone.Max.X);
		const float JumpSideMm = static_cast<float>(View.X - Jump.X) / U;
		const float JumpBottomMm = static_cast<float>(View.Y - Jump.Y) / U;
		TestTrue(*FString::Printf(TEXT("%s: JUMP is in the bottom right thumb corner (%.1f mm from the side, %.1f mm up)"), *Name, JumpSideMm, JumpBottomMm),
			JumpSideMm >= 15.0f && JumpSideMm <= 32.0f && JumpBottomMm >= 12.0f && JumpBottomMm <= 25.0f);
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
	// The power on the phone's pitch: in Drag mode the kite stick is the bar too and the board stick's up and
	// down is the rider's weight (the power on that stick has its own tests, KiteSurf.Touch.LeftStick*).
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
	const FVector2D RightFree(L.ViewSize.X * 0.53, L.ViewSize.Y * 0.6);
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

	// The steering deadzone is 3 deg, so the tremor is checked just inside it.
	TestEqual(TEXT("A hand's tremor (2.8 deg) does not steer"), Steer(2.8f), 0.0f);
	TestEqual(TEXT("or move the bar"), Sheet(2.0f), 0.0f);
	TestNearlyEqual(TEXT("22 deg of roll is full lock"), Steer(FKiteTiltBar::BaseSteerFullDeg), 1.0f, 1e-3f);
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
	// Gentle near the hold: half the full-lock roll is well under half a bar, so a nudge does not loop the kite.
	TestTrue(*FString::Printf(TEXT("Half the full-lock roll is under 0.35 of the bar (%.2f)"), Steer(FKiteTiltBar::BaseSteerFullDeg * 0.5f)), Steer(FKiteTiltBar::BaseSteerFullDeg * 0.5f) < 0.35f);
	TestTrue(*FString::Printf(TEXT("A 9 deg roll is under a quarter of the bar (%.2f)"), Steer(9.0f)), Steer(9.0f) < 0.25f);
	TestTrue(TEXT("Right end down steers right"), Steer(10.0f) > 0.0f);
	TestTrue(TEXT("Top edge towards you pulls the bar in"), Sheet(10.0f) > 0.0f);
	// Rolled, the power still reads from the pitch, and the other way round.
	TestNearlyEqual(TEXT("Rolled 20 deg, no power change"), Bar.GetSheet(KiteTilt::ScreenUpFor(20.0f, HoldPitch)), 0.0f, 1e-4f);
	TestNearlyEqual(TEXT("Pitched 15 deg, no steering"), Bar.GetSteer(KiteTilt::ScreenUpFor(0.0f, HoldPitch + 15.0f)), 0.0f, 1e-4f);

	Bar.Sensitivity = 2.0f;
	TestNearlyEqual(TEXT("Twice as sensitive: full lock at half the roll"), Steer(FKiteTiltBar::BaseSteerFullDeg * 0.5f), 1.0f, 1e-3f);
	TestNearlyEqual(TEXT("and the bar fully in at half the pitch"), Sheet(FKiteTiltBar::BaseSheetFullDeg * 0.5f), 1.0f, 1e-3f);
	TestEqual(TEXT("The deadzone is not scaled"), Steer(2.8f), 0.0f);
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
	TestEqual(TEXT("The power is the board stick's by default, not the phone's pitch"), GI->TouchPowerMode, EKiteTouchPowerMode::Stick);
	TestEqual(TEXT("and so it is in the controls before any setting is applied"), FKiteTouchModel().GetPowerMode(), EKiteTouchPowerMode::Stick);
	TestEqual(TEXT("The stick is index 0, where SLIDER was: saves made with the power slider load as the stick"), static_cast<int32>(EKiteTouchPowerMode::Stick), 0);
	GI->SetTouchPowerMode(EKiteTouchPowerMode::Tilt);
	GI->SetTouchKiteMode(EKiteTouchKiteMode::Drag);
	GI->SetTiltSensitivity(1.6f);
	UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
	TestEqual(TEXT("A save from before the setting loads at sensitivity 1"), Save->TiltSensitivity, 1.0f);
	{
		// A save from before the setting, or one that had SLIDER (index 0): it loads with the stick.
		UKiteSurfGameInstance* FromOldSave = NewObject<UKiteSurfGameInstance>();
		FromOldSave->SetTouchPowerMode(EKiteTouchPowerMode::Tilt);
		TestEqual(TEXT("A new save, like an old one with SLIDER, has TOUCH POWER index 0"), Save->TouchPowerModeIndex, 0);
		FromOldSave->ApplySaveGame(*Save);
		TestEqual(TEXT("which loads with the power on the board stick"), FromOldSave->TouchPowerMode, EKiteTouchPowerMode::Stick);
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
	// of the board stick's base, and they share one top edge.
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
			TestTrue(*FString::Printf(TEXT("%s: the %s is clear of the board stick's base"), Case.Name, GaugeNames[G]), DistanceToBox(L.BoardStickHome, Box) >= L.StickRadius);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchBoardStickFixed, "KiteSurf.Touch.BoardStickFixedCentre", TouchTest::Flags)

bool FKiteSurfTouchBoardStickFixed::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// Seen on the phone: with a stick that centred where the thumb landed, a thumb that started in the
	// corner could not push further that way, and every change of mind was a lift and a new drag. The
	// base is fixed now: a touch anywhere in the left zone takes the knob and the deflection is the
	// thumb's offset from the base.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	const FVector2D Home = L.BoardStickHome;
	const double R = L.StickRadius;

	TestTrue(TEXT("A touch on the base takes the stick"), Model.PointerDown(5, Home));
	TestTrue(TEXT("and reads nothing there"), Model.ConsumeFrame().BoardStick.IsZero());
	Model.PointerMove(5, Home + FVector2D(0.5 * R, 0.0));
	const FKiteTouchFrame Half = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Half a radius right of the base reads about half right (%.2f, %.2f): the dead zone and ramp are the stick's own"), Half.BoardStick.X, Half.BoardStick.Y),
		Half.BoardStick.X > 0.3f && Half.BoardStick.X < 0.6f && FMath::Abs(Half.BoardStick.Y) < 1e-3f);
	Model.PointerMove(5, Home + FVector2D(4.0 * R, 0.0));
	TestNearlyEqual(TEXT("Far past the rim is full right"), static_cast<float>(Model.ConsumeFrame().BoardStick.X), 1.0f, 1e-4f);
	TestTrue(TEXT("and the base has not followed the thumb"), Model.GetBoardStick().GetOrigin().Equals(Home, 1e-3));
	TestTrue(TEXT("The knob is drawn on the rim"), FMath::IsNearlyEqual(FVector2D::Distance(Model.GetBoardStick().GetKnob(), Home), R, 1e-3));
	Model.PointerMove(5, Home);
	TestTrue(TEXT("Back over the base it reads nothing: there is nothing to re-centre"), Model.ConsumeFrame().BoardStick.IsZero());
	Model.PointerUp(5, Home);
	TestTrue(TEXT("Lifted, the stick is idle"), !Model.GetBoardStick().IsActive() && Model.ConsumeFrame().BoardStick.IsZero());

	// A touch near each edge of the zone is a large deflection that way at once, with no drag.
	struct FEdge { const TCHAR* Name; FVector2D At; FVector2D Want; };
	const FBox2D Zone = L.LeftZone;
	const FEdge Edges[] = {
		{ TEXT("the left edge"), FVector2D(Zone.Min.X + 2.0, Home.Y), FVector2D(-1.0, 0.0) },
		{ TEXT("the right edge"), FVector2D(Zone.Max.X - 2.0, Home.Y), FVector2D(1.0, 0.0) },
		{ TEXT("the top edge"), FVector2D(Home.X, Zone.Min.Y + 2.0), FVector2D(0.0, 1.0) },
		{ TEXT("the bottom left corner"), FVector2D(Zone.Min.X + 2.0, Zone.Max.Y - 2.0), FVector2D(-1.0, -1.0).GetSafeNormal() },
	};
	for (const FEdge& Edge : Edges)
	{
		TestTrue(*FString::Printf(TEXT("A touch near %s takes the board stick"), Edge.Name), Model.PointerDown(6, Edge.At));
		// The stick itself: with the power on it, its up and down is the bar and not in the frame.
		const FVector2D Value = Model.GetBoardStick().GetValue();
		TestTrue(*FString::Printf(TEXT("and deflects it that way at once (%.2f, %.2f)"), Value.X, Value.Y), FVector2D::DotProduct(Value, Edge.Want) > 0.6);
		TestTrue(*FString::Printf(TEXT("Near %s the base is still the layout's"), Edge.Name), Model.GetBoardStick().GetOrigin().Equals(Home, 1e-3));
		Model.PointerUp(6, Edge.At);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchBoardStickThrow, "KiteSurf.Touch.BoardStickFullThrowInsideSafeArea", TouchTest::Flags)

bool FKiteSurfTouchBoardStickThrow::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// At the desktop check's size (1311x603 as an iPhone 17 Pro), held either way round and with no
	// insets at all: the thumb can reach full deflection in every direction without leaving the safe
	// area, so no direction is cut short by the Dynamic Island's side, the corner or the home indicator.
	struct FCase { const TCHAR* Name; FVector4f Insets; };
	const FCase Cases[] = {
		{ TEXT("insets both sides"), DesktopInsets },
		{ TEXT("island left"), FVector4f(90.0f, 0.0f, 0.0f, 32.0f) },
		{ TEXT("island right"), FVector4f(0.0f, 0.0f, 90.0f, 32.0f) },
		{ TEXT("no insets"), FVector4f(0.0f, 0.0f, 0.0f, 0.0f) },
	};
	for (const FCase& Case : Cases)
	{
		FKiteTouchModel Model;
		Model.SetLayout(KiteTouch::ComputeLayout(DesktopView, Case.Insets, DesktopUnitsPerMm));
		const FKiteTouchLayout& L = Model.GetLayout();
		const FVector2D Home = L.BoardStickHome;
		TestNearlyEqual(*FString::Printf(TEXT("%s: the throw is the stick's 11 mm"), Case.Name), L.StickRadius / DesktopUnitsPerMm, KiteTouchSizes::StickRadiusMm, 0.01f);
		const float SideMm = static_cast<float>(Home.X) / DesktopUnitsPerMm;
		const float BottomMm = static_cast<float>(DesktopView.Y - Home.Y) / DesktopUnitsPerMm;
		TestTrue(*FString::Printf(TEXT("%s: the base is %.1f mm from the side and %.1f mm up: out of the corner, under the thumb"), Case.Name, SideMm, BottomMm),
			SideMm >= KiteTouchSizes::BoardStickFromSideMm - 0.01f && SideMm <= 30.0f && BottomMm >= KiteTouchSizes::BoardStickFromBottomMm - 0.01f && BottomMm <= 25.0f);
		for (int32 Step = 0; Step < 16; ++Step)
		{
			const float Angle = 2.0f * PI * Step / 16.0f;
			const FVector2D Dir(FMath::Cos(Angle), FMath::Sin(Angle));
			const FVector2D At = Home + Dir * L.StickRadius;
			TestTrue(*FString::Printf(TEXT("%s: the rim at %d deg (%.0f, %.0f) is inside the safe area and the left zone"), Case.Name, Step * 360 / 16, At.X, At.Y),
				L.Safe.IsInsideOrOn(At) && L.LeftZone.IsInsideOrOn(At));
			TestTrue(*FString::Printf(TEXT("%s: a touch there takes the stick"), Case.Name), Model.PointerDown(3, At));
			const FVector2D Value = Model.GetBoardStick().GetValue();
			// The stick's Y is up, the screen's down.
			TestTrue(*FString::Printf(TEXT("%s: and is full deflection that way (%.2f, %.2f)"), Case.Name, Value.X, Value.Y),
				Value.Size() > 0.999 && FVector2D::DotProduct(Value, FVector2D(Dir.X, -Dir.Y)) > 0.999);
			Model.PointerUp(3, At);
		}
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

	// The pre-wind: JUMP held (loading), then the stick touched down.
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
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
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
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
// The power on the board stick (EKiteTouchPowerMode::Stick, the default) and JUMP as a plain button.
// Seen on the phone with the power on a slider by the right thumb: that thumb had to leave the power to
// press JUMP or a trick. The bar is the left stick's up and down now, so the left thumb holds the power
// and the right one is free.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchPowerStickMaps, "KiteSurf.Touch.LeftStickVerticalSetsPower", TouchTest::Flags)

bool FKiteSurfTouchPowerStickMaps::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	using namespace KiteTouchSizes;
	// The mapping: the centre is the riding power, each half of the throw covers its whole side of the bar.
	TestNearlyEqual(TEXT("The riding power is the bar a ride starts with"), RidePower, AKiteSurfGameMode::StartSheet, 1e-4f);
	TestEqual(TEXT("The stick's centre is the riding power"), KiteTouch::PowerStickBar(0.0f), RidePower);
	TestEqual(TEXT("A drift down inside the dead zone leaves it there"), KiteTouch::PowerStickBar(-0.9f * PowerStickDeadzone), RidePower);
	TestEqual(TEXT("and a drift up"), KiteTouch::PowerStickBar(0.9f * PowerStickDeadzone), RidePower);
	TestNearlyEqual(TEXT("Full down is the bar fully in"), KiteTouch::PowerStickBar(-1.0f), 1.0f, 1e-5f);
	TestNearlyEqual(TEXT("Full up is the bar fully out"), KiteTouch::PowerStickBar(1.0f), 0.0f, 1e-5f);
	TestNearlyEqual(TEXT("Past the rim is still fully in"), KiteTouch::PowerStickBar(-3.0f), 1.0f, 1e-5f);
	const float HalfTravel = PowerStickDeadzone + 0.5f * (1.0f - PowerStickDeadzone);
	TestNearlyEqual(TEXT("Half the travel down is halfway from the riding power to fully in"), KiteTouch::PowerStickBar(-HalfTravel), 0.5f * (RidePower + 1.0f), 1e-4f);
	TestNearlyEqual(TEXT("Half the travel up is halfway from the riding power to fully out"), KiteTouch::PowerStickBar(HalfTravel), 0.5f * RidePower, 1e-4f);
	float Last = 1.1f;
	for (float Up = -1.0f; Up <= 1.0f; Up += 0.05f)
	{
		const float Bar = KiteTouch::PowerStickBar(Up);
		TestTrue(*FString::Printf(TEXT("The bar never comes in as the thumb goes up (%.2f at %.2f)"), Bar, Up), Bar <= Last + 1e-5f);
		Last = Bar;
	}
	for (const float Bar : { 0.0f, 0.2f, 0.5f, 0.7f, 0.85f, 1.0f })
	{
		TestNearlyEqual(*FString::Printf(TEXT("The stick height drawn for a bar of %.2f maps back to it"), Bar), KiteTouch::PowerStickBar(KiteTouch::PowerStickUpForBar(Bar)), Bar, 1e-4f);
	}

	// On the model: the left thumb on the board stick.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	Model.SetRiderContext(OnTheWater());
	const FKiteTouchLayout& L = Model.GetLayout();
	TestTrue(TEXT("The power is on the board stick by default"), Model.UsesPowerStick());
	TestTrue(TEXT("With no thumb down the stick asks for the riding power and holds nothing"), !Model.IsPowerStickHeld() && Model.GetPowerStickBar() == RidePower && !Model.HasPowerReturn());
	Model.PointerDown(0, StickAt(L, 0.0f, 0.0f));
	TestTrue(TEXT("A thumb on the base holds the power, at the riding power"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == RidePower);
	Model.PointerMove(0, StickAt(L, 0.0f, -1.0f));
	TestNearlyEqual(TEXT("Pulled down to the rim: the bar fully in"), Model.GetPowerStickBar(), 1.0f, 1e-4f);
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("It is not a sheet input, and not the rider's weight any more (sheet %.2f, weight %.2f)"), Frame.Sheet, Frame.BoardStick.Y), Frame.Sheet == 0.0f && Frame.BoardStick.Y == 0.0f);
	Model.PointerMove(0, StickAt(L, 0.0f, 1.0f));
	TestNearlyEqual(TEXT("Pushed up to the rim: the bar fully out"), Model.GetPowerStickBar(), 0.0f, 1e-4f);
	Model.PointerMove(0, StickAt(L, 0.0f, -HalfTravel));
	TestNearlyEqual(TEXT("Part of the way down: part of the way in"), Model.GetPowerStickBar(), 0.85f, 1e-3f);
	Model.PointerUp(0, FVector2D::ZeroVector);
	TestTrue(TEXT("Lifted: the stick asks for the riding power again, and the bar is owed its return"), !Model.IsPowerStickHeld() && Model.GetPowerStickBar() == RidePower && Model.HasPowerReturn());

	// A touch that lands low in the zone is power at once: the base is fixed.
	Model.PointerDown(0, FVector2D(L.BoardStickHome.X, L.LeftZone.Max.Y - 2.0));
	TestTrue(FString::Printf(TEXT("A thumb landing under the base pulls the bar in at once (%.2f)"), Model.GetPowerStickBar()), Model.GetPowerStickBar() > 0.95f && !Model.HasPowerReturn());
	Model.PointerUp(0, FVector2D::ZeroVector);

	// TOUCH POWER: TILT: the stick's up and down is the rider's weight, as it was.
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("With the power on the phone's pitch the stick is not the bar"), !Model.UsesPowerStick() && !Model.IsPowerStickHeld());
	TestTrue(FString::Printf(TEXT("and pulled down it puts the weight on the tail (%.2f)"), Frame.BoardStick.Y), Frame.BoardStick.Y < -0.9f);
	Model.PointerUp(0, FVector2D::ZeroVector);
	TestFalse(TEXT("with no return owed to the bar"), Model.HasPowerReturn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchPowerStickSteer, "KiteSurf.Touch.BoardSteerUnchangedByPowerAxis", TouchTest::Flags)

bool FKiteSurfTouchPowerStickSteer::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// The stick's sideways axis is the board exactly as before the power moved on to it: the same value
	// as with TOUCH POWER: TILT, and as the stick's own radial dead zone gives.
	FKiteTouchModel Stick;
	FKiteTouchModel Tilt;
	Stick.SetLayout(PhoneLayout());
	Tilt.SetLayout(PhoneLayout());
	Tilt.SetPowerMode(EKiteTouchPowerMode::Tilt);
	Stick.SetRiderContext(OnTheWater());
	Tilt.SetRiderContext(OnTheWater());
	const FKiteTouchLayout& L = Stick.GetLayout();
	const FVector2D Thumbs[] = { FVector2D(1.0f, 0.0f), FVector2D(-1.0f, 0.0f), FVector2D(0.5f, 0.0f), FVector2D(0.6f, -0.8f), FVector2D(-0.7f, 0.7f), FVector2D(0.1f, -1.0f), FVector2D(0.3f, 0.15f), FVector2D(-2.0f, -1.5f) };
	for (const FVector2D& Thumb : Thumbs)
	{
		const FVector2D At = StickAt(L, static_cast<float>(Thumb.X), static_cast<float>(Thumb.Y));
		Stick.PointerDown(0, At);
		Tilt.PointerDown(0, At);
		const FKiteTouchFrame WithPower = Stick.ConsumeFrame();
		const FKiteTouchFrame Before = Tilt.ConsumeFrame();
		const FVector2D Raw = KiteTouch::StickValue(At - L.BoardStickHome, L.StickRadius, 0.12f);
		TestNearlyEqual(*FString::Printf(TEXT("Thumb at (%.1f, %.1f): the board's turn is the stick's own (%.3f)"), Thumb.X, Thumb.Y, Raw.X), static_cast<float>(WithPower.BoardStick.X), static_cast<float>(Raw.X), 1e-5f);
		TestNearlyEqual(*FString::Printf(TEXT("Thumb at (%.1f, %.1f): and the same as without the power on the stick"), Thumb.X, Thumb.Y), static_cast<float>(WithPower.BoardStick.X), static_cast<float>(Before.BoardStick.X), 1e-6f);
		TestEqual(*FString::Printf(TEXT("Thumb at (%.1f, %.1f): the steering and the sheet input are untouched"), Thumb.X, Thumb.Y), WithPower.Steer + WithPower.Sheet, 0.0f);
		Stick.PointerUp(0, At);
		Tilt.PointerUp(0, At);
	}
	// A hard carve with the thumb drifting a little up or down does not move the bar.
	Stick.PointerDown(0, StickAt(L, 1.0f, 0.0f));
	TestEqual(TEXT("Full right: the bar stays at the riding power"), Stick.GetPowerStickBar(), KiteTouchSizes::RidePower);
	Stick.PointerMove(0, StickAt(L, 1.0f, -0.15f));
	TestEqual(TEXT("with a little drift down too"), Stick.GetPowerStickBar(), KiteTouchSizes::RidePower);
	TestTrue(TEXT("and the board is still turned hard"), Stick.ConsumeFrame().BoardStick.X > 0.95f);
	// And the power does not move the board: straight down is no turn.
	Stick.PointerMove(0, StickAt(L, 0.0f, -1.0f));
	TestNearlyEqual(TEXT("Straight down: the bar in, the board straight"), static_cast<float>(Stick.ConsumeFrame().BoardStick.X), 0.0f, 1e-5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchPowerStickReturn, "KiteSurf.Touch.LeftStickReleaseReturnsToRidePower", TouchTest::Flags)

bool FKiteSurfTouchPowerStickReturn::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	using namespace KiteTouchSizes;
	// The stick through the rider: the bar follows the thumb quickly but not in one frame, holds while
	// the thumb holds it (BAR TO MIDDLE or not), and off the stick eases back to the riding power, not
	// the middle. In the air it stays where it was left.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	if (!TestNotNull(TEXT("Pawn spawned"), Pawn))
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	Pawn->bStepSimulation = false;
	AKiteSurfGameMode::InitializeRide(Pawn, 600.0f);
	Pawn->SetBarReturnsToMiddle(true);
	Pawn->SheetKite(0.4f);

	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	constexpr float Dt = 1.0f / 60.0f;
	bool bAir = false;
	// A frame as UKiteSurfTouchControls::Tick runs the stick's power, then the rider's own tick (its bar spring).
	auto Step = [&](int32 Frames = 1)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Model.SetRiderContext(bAir ? InTheAir() : OnTheWater());
			KiteTouch::DrivePowerStick(Model, *Pawn, Dt);
			Pawn->Tick(Dt);
		}
	};
	auto Bar = [&]() { return Pawn->GetCurrentSheetInput(); };
	Step(30);
	TestNearlyEqual(TEXT("Never touched, the stick leaves the bar where the ride or a lesson put it"), Bar(), 0.4f, 1e-4f);

	// Pulled down: the bar comes in over a few frames, and stays while the thumb holds.
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	Step(1);
	TestTrue(FString::Printf(TEXT("One frame in, the bar has started but not snapped there (%.3f)"), Bar()), Bar() > 0.4f && Bar() <= 0.4f + PowerStickRatePerSec * Dt + 1e-3f);
	Step(20);
	TestNearlyEqual(TEXT("A third of a second later the bar is fully in"), Bar(), 1.0f, 1e-3f);
	Step(120);
	TestTrue(TEXT("BAR TO MIDDLE is on"), Pawn->GetBarReturnsToMiddle());
	TestNearlyEqual(TEXT("Held for two seconds, it stays fully in"), Bar(), 1.0f, 1e-3f);
	Model.PointerMove(0, StickAt(L, 0.8f, 0.0f));
	Step(30);
	TestNearlyEqual(TEXT("The thumb moved to a pure carve: the bar goes to the riding power"), Bar(), RidePower, 2e-3f);
	Model.PointerMove(0, StickAt(L, 0.0f, -1.0f));
	Step(30);

	// Lifted on the water: eased back to the riding power, not snapped, and not to the middle.
	Model.PointerUp(0, FVector2D::ZeroVector);
	Step(1);
	TestTrue(FString::Printf(TEXT("The frame after the thumb lifts the bar has barely moved (%.3f)"), Bar()), Bar() < 1.0f && Bar() >= 1.0f - PowerStickReturnRatePerSec * Dt - 1e-3f);
	Step(6);
	TestTrue(FString::Printf(TEXT("A tenth of a second later it is still on its way (%.3f)"), Bar()), Bar() > RidePower + 0.05f);
	Step(40);
	TestNearlyEqual(TEXT("Then it rests at the riding power"), Bar(), RidePower, 1e-3f);
	TestTrue(TEXT("which is not the middle BAR TO MIDDLE springs to"), FMath::Abs(RidePower - Pawn->BarNeutralSheet) > 0.1f);
	TestFalse(TEXT("and nothing more is asked of the bar"), Model.HasPowerReturn());
	Pawn->SheetKite(0.45f);
	Step(60);
	TestNearlyEqual(TEXT("so a bar set by something else afterwards stands"), Bar(), 0.45f, 1e-4f);

	// From the depower side it comes back up to the riding power the same way.
	Model.PointerDown(0, StickAt(L, 0.0f, 1.0f));
	Step(30);
	TestNearlyEqual(TEXT("Pushed up: the bar fully out"), Bar(), 0.0f, 1e-3f);
	Model.PointerUp(0, FVector2D::ZeroVector);
	Step(60);
	TestNearlyEqual(TEXT("Lifted: back up to the riding power"), Bar(), RidePower, 1e-3f);

	// In the air the bar holds with the thumb off: the power pulled in for the jump is not let out by a
	// lifted thumb. A thumb that comes back in the air is the trick stick and still the bar. It settles
	// once the rider is back on the water.
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	Step(30);
	bAir = true;
	Step(30);
	TestNearlyEqual(TEXT("A riding touch held through the take-off is still the bar in the air"), Bar(), 1.0f, 1e-3f);
	TestTrue(TEXT("and still holds the power"), Model.IsPowerStickHeld());
	Model.PointerUp(0, FVector2D::ZeroVector);
	Step(60);
	TestNearlyEqual(TEXT("The thumb lifted in the air: a second later the bar is where it was"), Bar(), 1.0f, 1e-3f);
	Model.PointerDown(0, StickAt(L, 0.0f, 1.0f));
	Step(30);
	TestTrue(TEXT("Back down in the air it is the trick stick, and the bar too"), Model.IsBoardStickTrick() && Model.IsPowerStickHeld());
	TestNearlyEqual(TEXT("Pushed up in the air: the bar goes fully out (the depower for the landing)"), Bar(), 0.0f, 1e-3f);
	Model.PointerMove(0, StickAt(L, 0.0f, -1.0f));
	Step(30);
	TestNearlyEqual(TEXT("Pulled down in the air: the bar comes fully in"), Bar(), 1.0f, 1e-3f);
	Model.PointerUp(0, FVector2D::ZeroVector);
	Step(10);
	TestNearlyEqual(TEXT("Lifted again in the air: it holds"), Bar(), 1.0f, 1e-3f);
	bAir = false;
	Step(1);
	TestTrue(FString::Printf(TEXT("The frame after the landing with the thumb off the bar has barely moved (%.3f)"), Bar()), Bar() < 1.0f && Bar() > 0.95f);
	Step(60);
	TestNearlyEqual(TEXT("Landed with the thumb off: the bar settles at the riding power"), Bar(), RidePower, 1e-3f);

	// A thumb held through the landing keeps the bar where the thumb is.
	bAir = true;
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	Step(30);
	bAir = false;
	Step(60);
	TestNearlyEqual(TEXT("Landed with the thumb down: the bar follows the thumb, not the riding power"), Bar(), 1.0f, 1e-3f);
	Model.PointerUp(0, FVector2D::ZeroVector);
	Step(60);

	// TOUCH POWER: TILT: the stick does nothing to the bar.
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);
	Pawn->SetBarReturnsToMiddle(false);
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	Step(30);
	Model.PointerUp(0, FVector2D::ZeroVector);
	Step(30);
	TestNearlyEqual(TEXT("With the power on the phone's pitch the stick leaves the bar alone"), Bar(), RidePower, 1e-3f);

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchTricksWithPower, "KiteSurf.Touch.JumpAndTrickWhileHoldingPower", TouchTest::Flags)

bool FKiteSurfTouchTricksWithPower::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	using namespace KiteTouchSizes;
	// The left thumb holds the power down on the board stick; the right presses JUMP and the trick buttons.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	Model.SetRiderContext(OnTheWater());
	TestTrue(TEXT("The left thumb pulls the stick down"), Model.PointerDown(0, StickAt(L, 0.3f, -1.0f)));
	TestTrue(TEXT("and holds the bar fully in"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() > 0.95f);
	const float Held = Model.GetPowerStickBar();

	// JUMP, on the water: the load, with the power still held and the lean back that comes with a load.
	TestTrue(TEXT("The right thumb presses JUMP"), Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump)));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(TEXT("JUMP is held"), Frame.bJump);
	TestTrue(TEXT("with the power still held where it was"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == Held);
	TestFalse(TEXT("The stick was down first: a riding touch, not a trick touch"), Frame.bRotate);
	TestTrue(FString::Printf(TEXT("The carve is the stick's (%.2f)"), Frame.BoardStick.X), Frame.BoardStick.X > 0.1f);
	TestEqual(TEXT("and the load leans the rider back on the tail by itself"), static_cast<float>(Frame.BoardStick.Y), LoadTailWeight);
	Model.PointerUp(1, FVector2D::ZeroVector);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("JUMP let go (the pop): the weight is neutral again, the power still held"), !Frame.bJump && Frame.BoardStick.Y == 0.0f && Model.IsPowerStickHeld());

	// In the air the same touch is still the bar, and every trick button takes the other thumb.
	Model.SetRiderContext(InTheAir(false));
	TestTrue(TEXT("In the air the riding touch still holds the power"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == Held);
	TestTrue(TEXT("JUMP in the air with the power held: the tuck"), Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump)) && Model.ConsumeFrame().bJump && Model.IsPowerStickHeld());
	Model.PointerUp(1, FVector2D::ZeroVector);
	for (const EKiteTouchButton Button : { EKiteTouchButton::OneFoot, EKiteTouchButton::Pass })
	{
		TestTrue(*FString::Printf(TEXT("The right thumb presses button %d"), static_cast<int32>(Button)), Model.PointerDown(1, L.Centre(Button)));
		Frame = Model.ConsumeFrame();
		TestTrue(*FString::Printf(TEXT("Its action is asked for (button %d)"), static_cast<int32>(Button)), Button == EKiteTouchButton::OneFoot ? Frame.bOneFoot : Frame.bPassPressed);
		TestTrue(TEXT("with the power still held"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == Held && Frame.BoardStick.Y == 0.0f);
		Model.PointerUp(1, FVector2D::ZeroVector);
	}
	// A grab leaves the stick's up and down to the bar: its zone comes from the sideways throw (GrabZoneFromSidewaysThrow).
	TestTrue(TEXT("The right thumb presses GRAB F"), Model.PointerDown(1, L.Centre(EKiteTouchButton::GrabFront)));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("The grab is held"), Frame.bGrabFront);
	TestTrue(FString::Printf(TEXT("and the thumb's height is not its zone (%.2f): the power is still held"), Frame.BoardStick.Y), Frame.BoardStick.Y == 0.0f && Model.IsPowerStickHeld() && Model.GetPowerStickBar() == Held);
	Model.PointerUp(1, FVector2D::ZeroVector);
	TestTrue(TEXT("The grab let go: the stick is the bar still, where the thumb is"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == Held);
	TestTrue(TEXT("The both-grabs spot takes the right thumb too"), Model.PointerDown(1, L.GrabChordCentre));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("and holds both grabs"), Frame.bGrabFront && Frame.bGrabBack);
	Model.PointerUp(1, FVector2D::ZeroVector);

	// Back on the water: HOOK is held to fire, with the power held.
	Model.SetRiderContext(OnTheWater());
	TestTrue(TEXT("On the water the right thumb takes HOOK"), Model.PointerDown(1, L.Centre(EKiteTouchButton::Hook)));
	Model.AdvanceTime(FKiteTouchModel::HookHoldSeconds + 0.05f);
	TestTrue(TEXT("and held, it fires"), Model.ConsumeFrame().bHookPressed);
	TestTrue(TEXT("with the power untouched by it"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == Held);
	Model.PointerUp(1, FVector2D::ZeroVector);

	// JUMP alone, no thumb on the stick: the load still leans back.
	Model.PointerUp(0, FVector2D::ZeroVector);
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("JUMP with no thumb on the stick: the tail weight comes with the load"), Frame.bJump && Frame.BoardStick.X == 0.0f && Frame.BoardStick.Y == LoadTailWeight);
	// The stick touched down now is the trick stick, and its up and down is the bar all the same.
	Model.PointerDown(0, StickAt(L, 0.0f, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Touched down while loading: the trick stick's up and down is the bar, not a rotation (%.2f)"), Frame.BoardStick.Y),
		Frame.bRotate && Frame.BoardStick.IsZero() && Model.IsPowerStickHeld() && Model.GetPowerStickBar() < 0.05f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchPowerAlways, "KiteSurf.Touch.LeftStickVerticalIsAlwaysPower", TouchTest::Flags)

bool FKiteSurfTouchPowerAlways::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	using namespace KiteTouchSizes;
	// Owner playtest 2026-12-06: a thumb put on the stick after JUMP went down, or in the air, was the trick
	// stick and froze the bar. The stick's up and down is the bar whenever the touch began; the rotation
	// reads its sideways throw alone.
	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	auto BarAt = [&](float X, float YUp)
	{
		Model.PointerMove(0, StickAt(L, X, YUp));
		return Model.GetPowerStickBar();
	};

	// The touch begins while JUMP is held (the load).
	Model.SetRiderContext(OnTheWater());
	Model.PointerDown(1, L.Centre(EKiteTouchButton::Jump));
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	FKiteTouchFrame Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Loading, then the thumb pulled down: the power is held"), Frame.bJump && Model.IsPowerStickHeld());
	TestTrue(FString::Printf(TEXT("and the bar is fully in (%.2f)"), Model.GetPowerStickBar()), Model.GetPowerStickBar() > 0.95f);
	TestTrue(TEXT("It is a trick touch, with nothing wound up by the thumb's height"), Frame.bRotate && Frame.BoardStick.IsZero());
	TestTrue(TEXT("Pushed up while loading: the bar fully out"), BarAt(0.0f, 1.0f) < 0.05f);
	TestEqual(TEXT("At the centre: the riding power"), BarAt(0.0f, 0.0f), RidePower);
	TestTrue(TEXT("Down again: fully in"), BarAt(0.0f, -1.0f) > 0.95f);
	const float In = Model.GetPowerStickBar();

	// The pop, and the frames before the board leaves the water: the same thumb is still the bar.
	Model.PointerUp(1, FVector2D::ZeroVector);
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("JUMP let go (the pop): the power is still held where the thumb is"), !Frame.bJump && Model.IsPowerStickHeld() && Model.GetPowerStickBar() == In);
	TestFalse(TEXT("with no return owed"), Model.HasPowerReturn());
	Model.SetRiderContext(InTheAir());
	TestTrue(TEXT("In the air: still held"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() == In);
	TestTrue(TEXT("and let out for the landing by pushing up"), BarAt(0.0f, 1.0f) < 0.05f);
	Model.PointerUp(0, FVector2D::ZeroVector);
	TestTrue(TEXT("Lifted in the air: the return is owed (it waits for the landing)"), !Model.IsPowerStickHeld() && Model.HasPowerReturn());

	// The touch begins in the air.
	Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Touched down in the air: the power is held and the bar fully in"), Model.IsPowerStickHeld() && Model.GetPowerStickBar() > 0.95f);
	TestTrue(TEXT("The trick stick, turning nothing while it is only pulled down"), Frame.bRotate && Frame.BoardStick.IsZero());
	// A thumb working the bar drifts sideways: inside the trick deadzone that is no rotation.
	Model.PointerMove(0, StickAt(L, 0.2f, -0.95f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("A 20 %% sideways drift while pulling down does not rotate (%.2f)"), Frame.BoardStick.X), Frame.bRotate && Frame.BoardStick.IsZero());
	// Sideways rotates, and the height goes on being the bar.
	Model.PointerMove(0, StickAt(L, 1.0f, 0.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Sideways in the air: the rotation (%.2f, %.2f)"), Frame.BoardStick.X, Frame.BoardStick.Y), Frame.bRotate && Frame.BoardStick.X > 0.95f && Frame.BoardStick.Y == 0.0f);
	TestEqual(TEXT("with the bar at the riding power"), Model.GetPowerStickBar(), RidePower);
	Model.PointerMove(0, StickAt(L, -1.0f, -1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(FString::Printf(TEXT("Down and to the side: the full rotation the other way (%.2f) with no flip in it (%.2f)"), Frame.BoardStick.X, Frame.BoardStick.Y), Frame.BoardStick.X < -0.95f && Frame.BoardStick.Y == 0.0f);
	TestTrue(TEXT("and the bar fully in at once: the two axes do not share the throw"), Model.GetPowerStickBar() > 0.95f);

	// During a grab.
	const float BeforeGrab = Model.GetPowerStickBar();
	Model.PointerDown(1, L.Centre(EKiteTouchButton::GrabBack));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("A grab held: the power is still held, where it was"), Frame.bGrabBack && Model.IsPowerStickHeld() && Model.GetPowerStickBar() == BeforeGrab);
	TestTrue(TEXT("Pushed up during the grab: the bar fully out"), BarAt(0.0f, 1.0f) < 0.05f);
	TestTrue(TEXT("Pulled down during the grab: fully in"), BarAt(0.0f, -1.0f) > 0.95f);
	TestTrue(TEXT("and the thumb's height picks no zone"), Model.ConsumeFrame().BoardStick.IsZero());
	Model.PointerUp(1, FVector2D::ZeroVector);

	// The landing with the thumb down: the board's stick again, and the bar still the thumb's.
	Model.PointerMove(0, StickAt(L, 0.8f, -1.0f));
	Model.SetRiderContext(OnTheWater());
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("Landed with the thumb down: the carve is back, the power still held"), !Frame.bRotate && Frame.BoardStick.X > 0.3f && Frame.BoardStick.Y == 0.0f && Model.IsPowerStickHeld() && Model.GetPowerStickBar() > 0.95f);

	// With the power on the phone's pitch the stick is the gamepad's: its up and down is the rotation's.
	Model.ReleaseAll();
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);
	Model.SetRiderContext(InTheAir());
	Model.PointerDown(0, StickAt(L, 0.0f, 1.0f));
	Frame = Model.ConsumeFrame();
	TestTrue(TEXT("TOUCH POWER: TILT keeps the stick's up and down for the rotation"), Frame.bRotate && Frame.BoardStick.Y > 0.9f && !Model.IsPowerStickHeld());

	// The deadzone's ramp.
	TestEqual(TEXT("Inside the trick deadzone: nothing"), KiteTouch::TrickStickX(TrickStickDeadzone), 0.0f);
	TestEqual(TEXT("At the rim: full"), KiteTouch::TrickStickX(-1.0f), -1.0f);
	TestEqual(TEXT("Past the rim: still full"), KiteTouch::TrickStickX(1.6f), 1.0f);
	TestNearlyEqual(TEXT("Half way from the deadzone to the rim: half"), KiteTouch::TrickStickX(0.5f * (1.0f + TrickStickDeadzone)), 0.5f, 1e-5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchGrabZoneSideways, "KiteSurf.Touch.GrabZoneFromSidewaysThrow", TouchTest::Flags)

bool FKiteSurfTouchGrabZoneSideways::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// With the power on the stick a grab's zone comes from the stick's sideways throw and the hand, never
	// from the thumb's height: centred the toe edge, towards the rider's back the heel edge, towards the
	// chest the hand's own end of the board. Checked as the pawn reads it: X times the screen-back sign,
	// through FGrabState::ResolveZone and FBoardOffState::ResolveVariant.
	const float ZoneDeadzone = FGrabStateTuning().StickDeadzone;
	const float VariantDeadzone = FBoardOffTuning().StickDeadzone;
	for (const float BackSign : { 1.0f, -1.0f })
	{
		FKiteTouchModel Model;
		Model.SetLayout(PhoneLayout());
		const FKiteTouchLayout& L = Model.GetLayout();
		FKiteTouchRiderContext Air = InTheAir();
		Air.ScreenBackSign = BackSign;
		Model.SetRiderContext(Air);
		Model.PointerDown(0, StickAt(L, 0.0f, -1.0f));
		auto ZoneStick = [&](float TowardsBack, float YUp)
		{
			Model.PointerMove(0, StickAt(L, TowardsBack * BackSign, YUp));
			const FKiteTouchFrame Frame = Model.ConsumeFrame();
			return FVector2D(Frame.BoardStick.X * BackSign, Frame.BoardStick.Y);
		};
		struct FCase { EKiteTouchButton Button; float TowardsBack; ETrickGrabZone Zone; const TCHAR* What; };
		const FCase Cases[] =
		{
			{ EKiteTouchButton::GrabFront, 0.0f, ETrickGrabZone::ToeEdge, TEXT("front hand, centred: the toe edge (mute)") },
			{ EKiteTouchButton::GrabFront, 1.0f, ETrickGrabZone::HeelEdge, TEXT("front hand, towards the back: the heel edge") },
			{ EKiteTouchButton::GrabFront, -1.0f, ETrickGrabZone::Nose, TEXT("front hand, towards the chest: the nose") },
			{ EKiteTouchButton::GrabBack, 0.0f, ETrickGrabZone::ToeEdge, TEXT("back hand, centred: the toe edge (indy)") },
			{ EKiteTouchButton::GrabBack, 1.0f, ETrickGrabZone::HeelEdge, TEXT("back hand, towards the back: the heel edge") },
			{ EKiteTouchButton::GrabBack, -1.0f, ETrickGrabZone::Tail, TEXT("back hand, towards the chest: the tail") },
		};
		for (const FCase& Case : Cases)
		{
			Model.PointerDown(1, L.Centre(Case.Button));
			// The thumb's height is the bar's: the zone is the same with the bar in, at rest and out.
			for (const float YUp : { -1.0f, 0.0f, 1.0f })
			{
				const ETrickGrabZone Zone = FGrabState::ResolveZone(ZoneStick(Case.TowardsBack, YUp), ZoneDeadzone);
				TestEqual(*FString::Printf(TEXT("Back sign %+.0f, %s (thumb height %+.0f)"), BackSign, Case.What, YUp), Zone, Case.Zone);
			}
			TestTrue(TEXT("and the power is held throughout"), Model.IsPowerStickHeld());
			Model.PointerUp(1, FVector2D::ZeroVector);
		}

		// Both hands, the board-off: the style from the sideways throw too.
		Model.PointerDown(1, L.GrabChordCentre);
		TestEqual(TEXT("Board-off, centred: plain"), FBoardOffState::ResolveVariant(ZoneStick(0.0f, -1.0f), VariantDeadzone), ETrickBoardOff::Plain);
		TestEqual(TEXT("Board-off, towards the chest: superman"), FBoardOffState::ResolveVariant(ZoneStick(-1.0f, -1.0f), VariantDeadzone), ETrickBoardOff::Superman);
		TestEqual(TEXT("Board-off, towards the back: board pass"), FBoardOffState::ResolveVariant(ZoneStick(1.0f, 1.0f), VariantDeadzone), ETrickBoardOff::BoardPass);
		Model.PointerUp(1, FVector2D::ZeroVector);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchJumpButton, "KiteSurf.Touch.JumpButtonHoldReleasePops", TouchTest::Flags)

bool FKiteSurfTouchJumpButton::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	// JUMP is a plain button through the rider's own input, as the pad's A: held it loads the edge, let
	// go it pops, a tap is a small hop, held in the air it tucks. Nothing about it moves the bar.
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

	FKiteTouchModel Model;
	Model.SetLayout(PhoneLayout());
	const FKiteTouchLayout& L = Model.GetLayout();
	const FVector2D Jump = L.Centre(EKiteTouchButton::Jump);
	constexpr float Dt = 1.0f / 60.0f;
	// A frame of the game as UKiteSurfTouchControls::Tick runs it: the rider's state into the controls,
	// their frame into the rider's actions, then the input tick.
	auto Step = [&](int32 Frames = 1)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Model.SetRiderContext(KiteTouch::RiderContextFor(*Pawn));
			Model.AdvanceTime(Dt);
			KiteTouch::DrivePowerStick(Model, *Pawn, Dt);
			KiteTouch::InjectFrame(*PlayerInput, *Pawn, Model.ConsumeFrame());
			PC->PlayerTick(Dt);
		}
	};
	auto OnTheWaterNow = [&]() { return Board->GetBoardState() != EBoardState::Airborne; };
	auto StartRide = [&]()
	{
		Model.ReleaseAll();
		Step(2);
		AKiteSurfGameMode::InitializeRide(Pawn, 600.0f);
		Step(1);
	};
	StartRide();
	TestTrue(TEXT("The rider starts on the water"), OnTheWaterNow());
	const float BarBefore = Pawn->GetCurrentSheetInput();

	// Press and hold: the load, for as long as the thumb is down, wherever it wobbles to.
	Model.PointerDown(1, Jump);
	Step(1);
	TestTrue(TEXT("JUMP pressed: the rider loads the edge at once, with no pull needed"), Board->IsLoadHeld());
	Model.PointerMove(1, Jump + FVector2D(0.0f, 1.5f * L.Radius(EKiteTouchButton::Jump)));
	Step(30);
	TestTrue(TEXT("Held, with the thumb slid down off the disc: still loading"), Board->IsLoadHeld() && OnTheWaterNow());
	TestNearlyEqual(TEXT("and the thumb's slide is not the bar any more"), Pawn->GetCurrentSheetInput(), BarBefore, 1e-4f);
	TestNearlyEqual(TEXT("with no sheet input"), Pawn->GetSheetRateInput(), 0.0f, 1e-4f);

	// Let go: the pop, from wherever the thumb was.
	Model.PointerUp(1, FVector2D::ZeroVector);
	Step(2);
	TestFalse(TEXT("JUMP let go: the rider pops off the water"), OnTheWaterNow());
	TestFalse(TEXT("and the load is spent"), Board->IsLoadHeld());

	// In the air (the pop put the board there): a hold on JUMP is the tuck.
	Model.PointerDown(1, Jump);
	Step(3);
	TestTrue(FString::Printf(TEXT("In the air a thumb on JUMP tucks (%.2f)"), Pawn->GetTuck()), Pawn->GetTuck() > 0.5f);
	Model.PointerUp(1, FVector2D::ZeroVector);
	Step(3);
	TestNearlyEqual(TEXT("Lifted: the tuck is let go"), Pawn->GetTuck(), 0.0f, 1e-4f);

	// A tap, down and up between two frames: it still reaches the rider as a press and a release, the hop.
	StartRide();
	TestTrue(TEXT("Back on the water for the tap"), OnTheWaterNow() && !Board->IsLoadHeld());
	Model.PointerDown(1, Jump);
	Model.PointerUp(1, Jump);
	Step(3);
	TestFalse(TEXT("A tap on JUMP pops a hop"), OnTheWaterNow());
	TestFalse(TEXT("and leaves no load held"), Board->IsLoadHeld());

	// The left thumb holds the power down on the board stick while the right works JUMP: the bar stays
	// the stick's, the pop is JUMP's, and the load gets its tail weight without the stick.
	StartRide();
	Model.PointerDown(2, StickAt(L, 0.0f, -1.0f));
	Step(30);
	TestNearlyEqual(TEXT("The board stick held down: the bar is fully in"), Pawn->GetCurrentSheetInput(), 1.0f, 1e-3f);
	TestTrue(TEXT("and that alone neither loads nor pops"), !Board->IsLoadHeld() && OnTheWaterNow());
	TestNearlyEqual(TEXT("nor shifts the rider's weight"), Board->GetWeightShift(), 0.0f, 1e-4f);
	Model.PointerDown(1, Jump);
	Step(20);
	TestTrue(TEXT("JUMP held with the power held: loading"), Board->IsLoadHeld());
	TestNearlyEqual(TEXT("leaning back on the tail, as a load is taught"), Board->GetWeightShift(), KiteTouchSizes::LoadTailWeight, 1e-3f);
	Model.PointerUp(1, Jump);
	Step(2);
	TestFalse(TEXT("JUMP let go with the power still held in: the pop"), OnTheWaterNow());
	TestNearlyEqual(TEXT("and the bar is still fully in through the jump"), Pawn->GetCurrentSheetInput(), 1.0f, 1e-3f);
	Step(30);
	TestNearlyEqual(TEXT("for as long as the thumb holds it in the air"), Pawn->GetCurrentSheetInput(), 1.0f, 1e-3f);
	Model.PointerUp(2, FVector2D::ZeroVector);
	Step(30);
	TestNearlyEqual(TEXT("The thumb lifted in the air: the power stays in until the landing"), Pawn->GetCurrentSheetInput(), 1.0f, 1e-3f);

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchPitchNoPower, "KiteSurf.Touch.PitchNoLongerPowersByDefault", TouchTest::Flags)

bool FKiteSurfTouchPitchNoPower::RunTest(const FString& Parameters)
{
	using namespace TouchTest;
	const float Hold = KiteTilt::DefaultHoldPitchDeg;
	FKiteTiltBar Bar;
	Bar.Calibrate(KiteTilt::ScreenUpFor(0.0f, Hold));
	const FVector Tipped = KiteTilt::ScreenUpFor(16.0f, Hold + 15.0f);
	TestTrue(FString::Printf(TEXT("The hold used here would be power on the tilt bar (%.2f)"), Bar.GetSheet(Tipped)), Bar.GetSheet(Tipped) > 0.5f);

	// The default (the power on the board stick): the roll steers and the pitch does nothing.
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

	// TOUCH POWER: TILT brings the pitch back.
	Model.SetPowerMode(EKiteTouchPowerMode::Tilt);
	Frame = Model.ConsumeFrame();
	Out = KiteTouch::ApplyTiltToFrame(Bar, Tipped, Model.GetPowerMode(), Frame);
	TestNearlyEqual(TEXT("With TOUCH POWER: TILT the pitch is the power again"), Frame.Sheet, Bar.GetSheet(Tipped), 1e-5f);
	TestNearlyEqual(TEXT("and is what the tilt reports"), static_cast<float>(Out.Y), Frame.Sheet, 1e-5f);
	TestTrue(TEXT("with the steering unchanged"), Frame.Steer > 0.3f);
	return true;
}

// The controls' own labels (POWER 70, BOARD, KITE, TRICK, BOTH, LEVEL, HOOK IN, the grab buttons, JUMP) are at
// least the HUD's caption floor on an iPhone 17 Pro, the same physical height on the tablet and the phone
// preview window, and still fit inside their buttons, which keep their sizes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfTouchLabelsReadable, "KiteSurf.Touch.LabelsAreReadable", TouchTest::Flags)

bool FKiteSurfTouchLabelsReadable::RunTest(const FString& Parameters)
{
	struct FScreen { const TCHAR* Name; float UnitsPerMm; bool bPhonePoints; };
	const FScreen Screens[] = {
		{ TEXT("iPhone 17 Pro"), KiteTouch::UnitsPerMm(460.0f, 3.0f), true },
		{ TEXT("iPad Pro 13"), KiteTouch::UnitsPerMm(264.0f, 2.0f), false },
		{ TEXT("preview 1311x603"), 1311.0f / 145.0f, false },
	};
	struct FLabel { const TCHAR* Text; float Mm; float FitRadiusMm; };
	// FitRadiusMm: the disc the word sits inside (0: beside a stick or the chord, nothing to fit).
	const FLabel Labels[] = {
		{ TEXT("BOARD"), KiteTouchLabel::HintMm, 0.0f },
		{ TEXT("POWER 100"), KiteTouchLabel::HintMm, 0.0f },
		{ TEXT("KITE"), KiteTouchLabel::HintMm, 0.0f },
		{ TEXT("TRICK"), KiteTouchLabel::TrickHeldMm, 0.0f },
		{ TEXT("BOTH"), KiteTouchLabel::BothMm, 0.0f },
		{ TEXT("LEVEL"), KiteTouchLabel::LevelMm, KiteTouchSizes::TopRadiusMm },
		{ TEXT("HOOK IN"), KiteTouchLabel::HookMm, KiteTouchSizes::SmallRadiusMm },
		{ TEXT("UNHOOK"), KiteTouchLabel::HookMm, KiteTouchSizes::SmallRadiusMm },
		{ TEXT("GRAB F"), KiteTouchLabel::ButtonMm, KiteTouchSizes::SmallRadiusMm },
		{ TEXT("1 FOOT"), KiteTouchLabel::ButtonMm, KiteTouchSizes::SmallRadiusMm },
		{ TEXT("PASS"), KiteTouchLabel::ButtonMm, KiteTouchSizes::SmallRadiusMm },
		{ TEXT("TUCK"), KiteTouchLabel::JumpMm, KiteTouchSizes::JumpRadiusMm },
	};
	// The buttons are not made bigger to fit the type (the sizes from before the labels grew).
	TestEqual(TEXT("the trick buttons stay 11 mm across"), KiteTouchSizes::SmallRadiusMm, 5.5f);
	TestEqual(TEXT("II and LEVEL stay 7.2 mm across"), KiteTouchSizes::TopRadiusMm, 3.6f);
	TestEqual(TEXT("JUMP stays 20 mm across"), KiteTouchSizes::JumpRadiusMm, 10.0f);
	for (const FScreen& Screen : Screens)
	{
		for (const FLabel& Label : Labels)
		{
			const float Font = KiteTouchLabel::FontSize(Label.Mm, Screen.UnitsPerMm);
			const float EmMm = KiteTouchLabel::EmUnits(Font) / Screen.UnitsPerMm;
			const FString Where = FString::Printf(TEXT("%s, %s"), Screen.Name, Label.Text);
			TestEqual(FString::Printf(TEXT("%s: a whole font size"), *Where), Font, FMath::RoundToFloat(Font));
			TestTrue(FString::Printf(TEXT("%s: at least %.2f mm tall (%.2f mm)"), *Where, KiteTouchLabel::MinMm, EmMm), EmMm >= KiteTouchLabel::MinMm - 0.001f);
			if (Screen.bPhonePoints)
			{
				// The phone's Slate units are points.
				TestTrue(FString::Printf(TEXT("%s: at least the HUD's %.1f pt caption floor (%.1f pt)"), *Where, KiteHUDType::PhoneMinCaptionPt, KiteTouchLabel::EmUnits(Font)),
					KiteTouchLabel::EmUnits(Font) >= KiteHUDType::PhoneMinCaptionPt);
			}
			// Subtle: the idle hints are not blown up past the floor's next whole size.
			if (Label.Mm <= KiteTouchLabel::MinMm)
			{
				TestTrue(FString::Printf(TEXT("%s: no bigger than the floor needs (%.2f mm)"), *Where, EmMm), EmMm <= KiteTouchLabel::MinMm + KiteTouchLabel::EmUnits(1.0f) / Screen.UnitsPerMm + 0.001f);
			}
			if (Label.FitRadiusMm > 0.0f)
			{
				// Bold Roboto capitals are at most about 0.68 em wide; the word keeps a margin inside the disc.
				const float WidthMm = 0.68f * EmMm * FCString::Strlen(Label.Text);
				TestTrue(FString::Printf(TEXT("%s: fits inside its %.1f mm button (%.1f mm wide)"), *Where, 2.0f * Label.FitRadiusMm, WidthMm), WidthMm <= 1.8f * Label.FitRadiusMm);
			}
		}
	}
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
