#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfGameMode.h"
#include "KiteSurfHUD.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfJumpGuide.h"
#include "UI/KiteSurfSaveGame.h"
#include "UI/KiteSurfTouchInput.h"

#if WITH_DEV_AUTOMATION_TESTS

// The jump guide (UI/KiteSurfJumpGuide.h, docs/jumping.md "Jump guide"): the state machine from made-up
// inputs, what hides it, the setting, and where the HUD puts it. Its POP window against the sim is
// KiteSurf.Jump.GuideWindowFindsMaxPop (JumpGuideSweepTests.cpp).
namespace JumpGuideTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A rider cruising in 20 kn with the kite low and nothing held. */
	FJumpGuideInput Cruising()
	{
		FJumpGuideInput In;
		In.bEnabled = true;
		In.bRiding = true;
		In.SpeedKnots = 14.0f;
		In.WindKnots = 20.0f;
		In.UpwindOfBeamDeg = -8.0f;
		In.KiteClockDeg = 55.0f;
		In.EdgeLoadBW = 0.3f;
		return In;
	}

	/** Puts the console variable back when the test leaves. */
	struct FScopedGuideCVar
	{
		IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("kitesurf.HUD.JumpGuide"));
		int32 Before = Var ? Var->GetInt() : -1;
		void Set(int32 Value) { if (Var) { Var->Set(Value, ECVF_SetByCode); } }
		~FScopedGuideCVar() { Set(Before); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpGuideStages, "KiteSurf.HUD.JumpGuide.BuildSendPop", JumpGuideTest::Flags)

bool FKiteSurfJumpGuideStages::RunTest(const FString& Parameters)
{
	using namespace JumpGuideTest;
	FJumpGuideInput In = Cruising();

	// BUILD: riding along, nothing held.
	FJumpGuideView View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("Cruising, the guide is building"), View.Stage, EJumpGuideStage::Build);
	TestEqual(TEXT("and says to ride upwind and hold JUMP"), View.Hint, FString(TEXT("RIDE UPWIND  ·  HOLD JUMP")));
	const float CruiseMeter = View.Meter;
	TestTrue(TEXT("The meter is part full from the speed and the low kite, and under half without JUMP"), CruiseMeter > 0.3f && CruiseMeter < 0.5f);

	In.SpeedKnots = 5.0f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("Slow, it asks for speed first"), View.Hint, FString(TEXT("BUILD SPEED")));
	TestTrue(TEXT("and the meter is lower"), View.Meter < CruiseMeter);
	In.SpeedKnots = 14.0f;

	In.KiteClockDeg = 20.0f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("With the kite high and JUMP not held, it asks for the kite lower"), View.Hint, FString(TEXT("KITE LOWER")));
	TestTrue(TEXT("and the meter is lower"), View.Meter < CruiseMeter);
	In.KiteClockDeg = 55.0f;

	In.UpwindOfBeamDeg = 12.0f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("Edging upwind, it only asks for JUMP"), View.Hint, FString(TEXT("HOLD JUMP")));
	TestTrue(TEXT("and the meter is higher"), View.Meter > CruiseMeter);
	In.UpwindOfBeamDeg = 0.0f;

	// JUMP held: the meter fills over LoadTearOffSeconds.
	In.bLoadHeld = true;
	In.LoadHeldSeconds = 0.5f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("JUMP just held, still building"), View.Stage, EJumpGuideStage::Build);
	TestEqual(TEXT("and it says to edge harder"), View.Hint, FString(TEXT("EDGE HARDER")));
	const float HalfHeldMeter = View.Meter;
	TestTrue(TEXT("Holding JUMP fills the meter"), HalfHeldMeter > CruiseMeter);
	In.LoadHeldSeconds = 1.5f;
	TestTrue(TEXT("and holding longer fills it more"), KiteJumpGuide::Evaluate(In).Meter > HalfHeldMeter);

	// SEND: held for as long as the board's tear-off time.
	In.LoadHeldSeconds = 2.0f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("Held 2 s, it says to send the kite"), View.Stage, EJumpGuideStage::Send);
	TestEqual(TEXT("to 12"), View.Hint, FString(TEXT("SEND KITE TO 12")));
	const float SendMeter = View.Meter;
	In.KiteClockDeg = 42.0f;
	In.EdgeLoadBW = 1.2f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("The kite climbing and the lines loading, still SEND"), View.Stage, EJumpGuideStage::Send);
	TestTrue(TEXT("with the meter following the load"), View.Meter > SendMeter && View.Meter < 1.0f);

	// A kite sent before the meter was full is a send all the same.
	FJumpGuideInput Early = Cruising();
	Early.bLoadHeld = true;
	Early.LoadHeldSeconds = 0.3f;
	Early.KiteClockDeg = 38.0f;
	TestEqual(TEXT("JUMP held and the kite already on its way up is SEND"), KiteJumpGuide::Evaluate(Early).Stage, EJumpGuideStage::Send);

	// POP: loaded, the kite inside the window.
	In.KiteClockDeg = 30.0f;
	In.EdgeLoadBW = 2.4f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("Loaded with the kite 30 deg short of 12: POP"), View.Stage, EJumpGuideStage::Pop);
	TestEqual(TEXT("POP!"), View.Hint, FString(TEXT("POP!")));
	TestEqual(TEXT("with a full meter"), View.Meter, 1.0f);
	In.EdgeLoadBW = 1.5f;
	TestEqual(TEXT("The kite in the window but the lines not loaded: still SEND"), KiteJumpGuide::Evaluate(In).Stage, EJumpGuideStage::Send);
	In.EdgeLoadBW = 2.4f;
	In.KiteClockDeg = KiteJumpGuide::PopMaxClockDeg + 3.0f;
	TestEqual(TEXT("Loaded with the kite still below the window: SEND"), KiteJumpGuide::Evaluate(In).Stage, EJumpGuideStage::Send);
	In.KiteClockDeg = KiteJumpGuide::PopMinClockDeg + 1.0f;
	TestEqual(TEXT("The window's far end is still POP"), KiteJumpGuide::Evaluate(In).Stage, EJumpGuideStage::Pop);
	In.bLoadHeld = false;
	TestEqual(TEXT("Without JUMP held there is nothing to let go: no POP"), KiteJumpGuide::Evaluate(In).Stage, EJumpGuideStage::Build);
	In.bLoadHeld = true;

	// Late: past the window with the edge still loaded.
	In.KiteClockDeg = 2.0f;
	View = KiteJumpGuide::Evaluate(In);
	TestEqual(TEXT("The kite past the window: late"), View.Stage, EJumpGuideStage::Late);
	TestEqual(TEXT("and it says to pop now"), View.Hint, FString(TEXT("POP NOW")));

	// In the air: gone.
	In.bRiding = false;
	TestEqual(TEXT("Off the water the guide hides"), KiteJumpGuide::Evaluate(In).Stage, EJumpGuideStage::Hidden);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpGuideOff, "KiteSurf.HUD.JumpGuide.OffHidesIt", JumpGuideTest::Flags)

bool FKiteSurfJumpGuideOff::RunTest(const FString& Parameters)
{
	using namespace JumpGuideTest;
	FJumpGuideInput In = Cruising();
	TestTrue(TEXT("On and riding, the guide shows"), KiteJumpGuide::Evaluate(In).IsVisible());
	In.bEnabled = false;
	TestFalse(TEXT("Switched off, it does not"), KiteJumpGuide::Evaluate(In).IsVisible());
	In.bLoadHeld = true;
	In.KiteClockDeg = 30.0f;
	In.EdgeLoadBW = 2.5f;
	TestFalse(TEXT("not even in the POP window"), KiteJumpGuide::Evaluate(In).IsVisible());
	In.bEnabled = true;
	TestEqual(TEXT("(which it is)"), KiteJumpGuide::Evaluate(In).Stage, EJumpGuideStage::Pop);
	In.bLesson = true;
	TestFalse(TEXT("A lesson has its own prompts: hidden"), KiteJumpGuide::Evaluate(In).IsVisible());

	// The console variable overrides the setting; -1 follows it.
	{
		FScopedGuideCVar CVar;
		if (TestNotNull(TEXT("kitesurf.HUD.JumpGuide exists"), CVar.Var))
		{
			CVar.Set(-1);
			TestTrue(TEXT("-1: the setting on is on"), KiteJumpGuide::IsEnabled(true));
			TestFalse(TEXT("-1: the setting off is off"), KiteJumpGuide::IsEnabled(false));
			CVar.Set(0);
			TestFalse(TEXT("0: off whatever the setting"), KiteJumpGuide::IsEnabled(true));
			CVar.Set(1);
			TestTrue(TEXT("1: on whatever the setting"), KiteJumpGuide::IsEnabled(false));
		}
	}

	// The real ride, through the HUD: riding shows it, the setting and the air hide it.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	AKiteSurfHUD* HUD = World ? World->SpawnActor<AKiteSurfHUD>() : nullptr;
	if (TestNotNull(TEXT("Rider spawned"), Pawn) && TestNotNull(TEXT("HUD spawned"), HUD))
	{
		FScopedGuideCVar CVar;
		Pawn->GetKite()->SetKiteSize(9.0f);
		AKiteSurfGameMode::InitializeRide(Pawn, 12.0f * 51.44f, 1.0f);
		for (int32 Frame = 0; Frame < 120; ++Frame)
		{
			Pawn->Tick(1.0f / 60.0f);
		}
		CVar.Set(1);
		HUD->UpdateJumpGuide(Pawn, false);
		TestEqual(TEXT("Riding with the guide on, the HUD has it building"), HUD->GetJumpGuideView().Stage, EJumpGuideStage::Build);
		HUD->UpdateJumpGuide(Pawn, true);
		TestFalse(TEXT("In a lesson the HUD hides it"), HUD->GetJumpGuideView().IsVisible());
		CVar.Set(0);
		HUD->UpdateJumpGuide(Pawn, false);
		TestFalse(TEXT("Off, the HUD hides it"), HUD->GetJumpGuideView().IsVisible());
		CVar.Set(1);
		HUD->UpdateJumpGuide(nullptr, false);
		TestFalse(TEXT("With no rider there is nothing to guide"), HUD->GetJumpGuideView().IsVisible());

		Pawn->SetLoadHeld(true);
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			Pawn->Tick(1.0f / 60.0f);
		}
		const FJumpGuideInput Held = KiteJumpGuide::ReadRide(Pawn);
		TestTrue(TEXT("JUMP held is read off the board"), Held.bLoadHeld);
		TestNearlyEqual(TEXT("with how long it has been held (s)"), Held.LoadHeldSeconds, 0.5f, 0.05f);
		Pawn->ReleaseLoadAndPop();
		for (int32 Frame = 0; Frame < 6; ++Frame)
		{
			Pawn->Tick(1.0f / 60.0f);
		}
		TestEqual(TEXT("The pop left the water"), Pawn->GetBoardMovement()->GetBoardState(), EBoardState::Airborne);
		HUD->UpdateJumpGuide(Pawn, false);
		TestFalse(TEXT("In the air the HUD hides it"), HUD->GetJumpGuideView().IsVisible());
	}
	if (World)
	{
		World->DestroyWorld(false);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpGuideSetting, "KiteSurf.HUD.JumpGuide.SettingPersists", JumpGuideTest::Flags)

bool FKiteSurfJumpGuideSetting::RunTest(const FString& Parameters)
{
	UKiteSurfGameInstance* GI = NewObject<UKiteSurfGameInstance>();
	TestTrue(TEXT("The jump guide is on in a new game"), GI->bJumpGuide);
	TestTrue(TEXT("and in a new save"), NewObject<UKiteSurfSaveGame>()->bJumpGuide);

	GI->SetJumpGuide(false);
	UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
	GI->WriteToSaveGame(*Save);
	TestFalse(TEXT("Switched off, the save says off"), Save->bJumpGuide);

	// Through the save's bytes, as a slot on disk holds them.
	TArray<uint8> Bytes;
	UGameplayStatics::SaveGameToMemory(Save, Bytes);
	UKiteSurfSaveGame* Loaded = Cast<UKiteSurfSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("The save loads"), Loaded))
	{
		return false;
	}
	TestFalse(TEXT("Loaded again, it is still off"), Loaded->bJumpGuide);
	UKiteSurfGameInstance* Next = NewObject<UKiteSurfGameInstance>();
	Next->ApplySaveGame(*Loaded);
	TestFalse(TEXT("and the next game starts with it off"), Next->bJumpGuide);

	Next->SetJumpGuide(true);
	Next->WriteToSaveGame(*Loaded);
	TestTrue(TEXT("Switched on again, the save says on"), Loaded->bJumpGuide);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpGuidePlacement, "KiteSurf.HUD.JumpGuide.ClearOfTouchControls", JumpGuideTest::Flags)

bool FKiteSurfJumpGuidePlacement::RunTest(const FString& Parameters)
{
	// As AKiteSurfHUD lays a frame out (SchoolTouchLayoutTests' Lay): the HUD's Canvas inside the platform's
	// safe zone, the touch controls' boxes in Reserved.
	struct FCase { const TCHAR* Name; FVector2D View; FVector4f Insets; float UnitsPerMm; float PixelsPerUnit; bool bTouch; };
	const FCase Cases[] = {
		{ TEXT("iPhone 17 Pro, 2622x1206"), FVector2D(874.0, 402.0), FVector4f(59.0f, 0.0f, 59.0f, 21.0f), KiteTouch::UnitsPerMm(460.0f, 3.0f), 3.0f, true },
		{ TEXT("iPad Pro 13, 2752x2064"), FVector2D(1376.0, 1032.0), FVector4f(0.0f, 24.0f, 0.0f, 20.0f), KiteTouch::UnitsPerMm(264.0f, 2.0f), 2.0f, true },
		{ TEXT("desktop, 1920x1080"), FVector2D(1920.0, 1080.0), FVector4f(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, 1.0f, false },
		{ TEXT("desktop, 1280x720"), FVector2D(1280.0, 720.0), FVector4f(0.0f, 0.0f, 0.0f, 0.0f), 0.0f, 1.0f, false },
	};
	for (const FCase& Case : Cases)
	{
		const float P = Case.PixelsPerUnit;
		const FVector4f& In = Case.Insets;
		const FMargin SafePx(In.X * P, In.Y * P, In.Z * P, In.W * P);
		const FVector2D Canvas = Case.View * P - FVector2D(SafePx.Left + SafePx.Right, SafePx.Top + SafePx.Bottom);
		FKiteHUDLayout Layout = FKiteHUDLayout::Compute(Canvas, SafePx, Case.bTouch);
		FKiteTouchModel Touch;
		if (Case.bTouch)
		{
			Touch.SetLayout(KiteTouch::ComputeLayout(Case.View, In, Case.UnitsPerMm, KiteTouch::HUDCanvasToView(Layout.Safe.Min, Canvas, Case.View, In, P)));
			TArray<FBox2D> KeepOut;
			for (const FBox2D& Box : KiteTouch::GaugeKeepOutBoxes(Touch))
			{
				KeepOut.Add(FBox2D(KiteTouch::ViewToHUDCanvas(Box.Min, Canvas, Case.View, In, P), KiteTouch::ViewToHUDCanvas(Box.Max, Canvas, Case.View, In, P)));
			}
			Layout = FKiteHUDLayout::Compute(Canvas, SafePx, true, 1.0f, KeepOut);
			// Everything the controls can draw round JUMP and the stick, not only what shows on the water.
			Layout.Reserved = KeepOut;
			for (const FBox2D& Box : KiteTouch::ReservedBoxes(Touch))
			{
				Layout.Reserved.Add(FBox2D(KiteTouch::ViewToHUDCanvas(Box.Min, Canvas, Case.View, In, P), KiteTouch::ViewToHUDCanvas(Box.Max, Canvas, Case.View, In, P)));
			}
		}
		// The longest line at the POP size, measured generously: 26 characters of a bold 20 px face.
		const FVector2D TextSize(Layout.Px(26.0f * 13.0f), Layout.Px(26.0f));
		const FVector2D Size = KiteJumpGuide::ContentSize(Layout, TextSize);
		const FBox2D Box = KiteJumpGuide::Place(Layout, Size);
		const FString Name(Case.Name);
		TestTrue(Name + TEXT(": the guide is inside the safe area"), Box.Min.X >= Layout.Safe.Min.X && Box.Max.X <= Layout.Safe.Max.X && Box.Min.Y >= Layout.Safe.Min.Y && Box.Max.Y <= Layout.Safe.Max.Y);
		TestFalse(Name + TEXT(": the guide is clear of the stick, JUMP and the trick buttons"), Layout.OverlapsReserved(Box));
		for (const FBox2D& Gauge : Layout.GetGaugeBoxes())
		{
			TestFalse(Name + TEXT(": the guide is clear of the gauges"), Gauge.Intersect(Box) && Gauge.Overlap(Box).GetArea() > 1.0);
		}
		TestTrue(Name + FString::Printf(TEXT(": the guide keeps a readable width (%.0f px of %.0f)"), Box.GetSize().X, Size.X), Box.GetSize().X >= 0.6 * Size.X);
		TestTrue(Name + TEXT(": the guide is small: under a quarter of the screen wide and a tenth high"), Box.GetSize().X < 0.25 * Canvas.X + Layout.Px(120.0f) && Box.GetSize().Y < 0.1 * Canvas.Y);
		TestTrue(Name + TEXT(": the guide is below the middle of the screen, under the rider"), Box.Min.Y > 0.5 * Canvas.Y);
		AddInfo(FString::Printf(TEXT("%s: guide %.0f,%.0f to %.0f,%.0f on a %.0fx%.0f canvas (scale %.2f)"), *Name, Box.Min.X, Box.Min.Y, Box.Max.X, Box.Max.Y, Canvas.X, Canvas.Y, Layout.Scale));
		// Every line at the size AKiteSurfHUD::DrawJumpGuide draws it (caption, POP at body size) fits its pill
		// without shrinking, so on a phone or tablet it reads at least KiteHUDType::PhoneMinCaptionPt.
		const TCHAR* Hints[] = { TEXT("RIDE UPWIND  ·  HOLD JUMP"), TEXT("SEND KITE TO 12"), TEXT("HOLD THE EDGE"), TEXT("BUILD SPEED"), TEXT("POP NOW"), TEXT("POP!") };
		for (const TCHAR* Hint : Hints)
		{
			const bool bPop = FString(Hint).StartsWith(TEXT("POP"));
			const float HintPx = Layout.Type(bPop ? KiteHUDType::Body : KiteHUDType::Caption);
			const FVector2D HintSize = KiteHUDDraw::TextSize(Hint, HintPx, EKiteHUDFont::Bold);
			const FBox2D Pill = KiteJumpGuide::Place(Layout, KiteJumpGuide::ContentSize(Layout, HintSize));
			TestTrue(Name + FString::Printf(TEXT(": \"%s\" fits its pill unshrunk"), Hint), HintSize.X <= Pill.GetSize().X - Layout.Px(32.0f) + 0.5);
			TestFalse(Name + FString::Printf(TEXT(": \"%s\"'s pill is clear of the touch controls"), Hint), Layout.OverlapsReserved(Pill));
			if (Case.bTouch)
			{
				TestTrue(Name + FString::Printf(TEXT(": \"%s\" is at least %.1f pt (%.1f)"), Hint, KiteHUDType::PhoneMinCaptionPt, HintPx / P), HintPx / P >= KiteHUDType::PhoneMinCaptionPt);
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
