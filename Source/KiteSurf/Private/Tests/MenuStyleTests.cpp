#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "UI/KiteSurfMainMenuWidget.h"
#include "UI/KiteSurfMenuNavigator.h"
#include "UI/KiteSurfMenuStyle.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "Widgets/Input/SButton.h"

// The menus' look (KiteSurfMenuStyle): eased button motion, the screen intro, the line icons, and
// one primary button per menu.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuStyleButtonMotionTest, "KiteSurf.UI.Style.ButtonMotionEasesIn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuStyleButtonMotionTest::RunTest(const FString& Parameters)
{
	auto Run = [](FKiteButtonMotion& Motion, float Seconds, bool bHovered, bool bPressed, float Step = 1.0f / 60.0f)
	{
		for (float Time = 0.0f; Time < Seconds - KINDA_SMALL_NUMBER; Time += Step)
		{
			Motion.Step(Step, bHovered, bPressed);
		}
	};

	FKiteButtonMotion Motion;
	TestEqual(TEXT("At rest a button is its own size"), Motion.GetScale(), 1.0f);
	TestEqual(TEXT("and not lit"), Motion.GetHighlight(), 0.0f);
	TestTrue(TEXT("and settled"), Motion.IsSettled(false, false));

	// Selected by the keys or the D-pad: grows and lights up within about 130 ms, not in one frame.
	Motion.bSelected = true;
	Motion.Step(1.0f / 60.0f, false, false);
	TestTrue(TEXT("One frame in, the selection is still easing"), Motion.Select > 0.1f && Motion.Select < 0.6f);
	Run(Motion, 0.13f, false, false);
	TestTrue(TEXT("By 130 ms the selection is at least 95% there"), Motion.Select >= 0.95f);
	TestTrue(TEXT("A selected button is larger"), Motion.GetScale() > 1.0f + 0.9f * FKiteButtonMotion::GrowBy);
	TestTrue(TEXT("and lit"), Motion.GetHighlight() > 0.9f);
	TestTrue(TEXT("It never grows past its full size"), Motion.GetScale() <= 1.0f + FKiteButtonMotion::GrowBy + KINDA_SMALL_NUMBER);

	// Pressed: shrinks under the finger.
	Run(Motion, 0.2f, false, true);
	TestTrue(TEXT("A pressed button is smaller than a selected one"), Motion.GetScale() < 1.0f + FKiteButtonMotion::GrowBy - 0.5f * FKiteButtonMotion::PressShrinkBy);

	// Let go and moved off: back to rest, the same at 30 and 144 frames a second.
	Motion.bSelected = false;
	FKiteButtonMotion Slow = Motion;
	FKiteButtonMotion Fast = Motion;
	Run(Slow, 0.3f, false, false, 1.0f / 30.0f);
	Run(Fast, 0.3f, false, false, 1.0f / 144.0f);
	TestTrue(TEXT("Released and deselected, it settles back to rest"), Slow.IsSettled(false, false) && FMath::IsNearlyEqual(Slow.GetScale(), 1.0f, 0.003f));
	TestTrue(TEXT("at any frame rate"), FMath::IsNearlyEqual(Slow.GetScale(), Fast.GetScale(), 0.002f));

	// Hover lights it most of the way, so the selection still reads as the stronger state.
	FKiteButtonMotion Hovered;
	Run(Hovered, 0.3f, true, false);
	TestTrue(TEXT("Hover grows the button"), Hovered.GetScale() > 1.0f + 0.9f * FKiteButtonMotion::GrowBy);
	TestTrue(TEXT("and lights it less than a selection"), Hovered.GetHighlight() > 0.5f && Hovered.GetHighlight() < 0.9f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuStyleScreenIntroTest, "KiteSurf.UI.Style.ScreenIntroFadesAndSlides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuStyleScreenIntroTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuStyle;
	TestEqual(TEXT("A screen opens transparent"), ScreenIntroAlpha(0.0f), 0.0f);
	TestEqual(TEXT("a little below its place"), ScreenIntroOffset(0.0f), IntroSlide);
	TestEqual(TEXT("and is fully shown by the end of the intro"), ScreenIntroAlpha(IntroSeconds), 1.0f);
	TestEqual(TEXT("in its place"), ScreenIntroOffset(IntroSeconds), 0.0f);
	TestTrue(TEXT("The intro is short: under a quarter of a second"), IntroSeconds > 0.08f && IntroSeconds < 0.25f);

	bool bMonotonic = true;
	float LastAlpha = -1.0f;
	float LastOffset = IntroSlide + 1.0f;
	for (int32 Step = 0; Step <= 40; ++Step)
	{
		const float Age = IntroSeconds * 1.2f * Step / 40.0f;
		const float Alpha = ScreenIntroAlpha(Age);
		const float Offset = ScreenIntroOffset(Age);
		bMonotonic &= Alpha >= LastAlpha && Offset <= LastOffset && Alpha >= 0.0f && Alpha <= 1.0f;
		LastAlpha = Alpha;
		LastOffset = Offset;
	}
	TestTrue(TEXT("It fades in and slides up without going back"), bMonotonic);
	TestTrue(TEXT("The slide eases out: more than half done at a third of the time"), ScreenIntroOffset(IntroSeconds / 3.0f) < 0.5f * IntroSlide);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuStyleIconsTest, "KiteSurf.UI.Style.IconsFitTheirBox",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuStyleIconsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("No icon draws nothing"), KiteSurfMenuStyle::GetIconStrokes(EKiteMenuIcon::None).Num(), 0);
	for (int32 Index = 1; Index < static_cast<int32>(EKiteMenuIcon::Count); ++Index)
	{
		const EKiteMenuIcon Icon = static_cast<EKiteMenuIcon>(Index);
		const TArray<TArray<FVector2D>> Strokes = KiteSurfMenuStyle::GetIconStrokes(Icon);
		TestTrue(FString::Printf(TEXT("Icon %d has strokes"), Index), Strokes.Num() > 0);
		FBox2D Bounds(ForceInit);
		for (const TArray<FVector2D>& Stroke : Strokes)
		{
			TestTrue(FString::Printf(TEXT("Icon %d: every stroke is a line, not a dot"), Index), Stroke.Num() >= 2);
			for (const FVector2D& Point : Stroke)
			{
				Bounds += Point;
			}
		}
		TestTrue(FString::Printf(TEXT("Icon %d stays inside its unit box"), Index),
			Bounds.Min.X >= -0.001 && Bounds.Min.Y >= -0.001 && Bounds.Max.X <= 1.001 && Bounds.Max.Y <= 1.001);
		TestTrue(FString::Printf(TEXT("Icon %d fills most of it, so icons read at the same size"), Index),
			Bounds.GetSize().GetMax() > 0.6);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuStyleButtonKindsTest, "KiteSurf.UI.Style.ButtonKindsReadApart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuStyleButtonKindsTest::RunTest(const FString& Parameters)
{
	using namespace KiteSurfMenuStyle;
	for (EKiteButtonKind Kind : { EKiteButtonKind::Primary, EKiteButtonKind::Secondary, EKiteButtonKind::Quiet, EKiteButtonKind::Danger })
	{
		const FLinearColor Rest = GetButtonFill(Kind, 0.0f);
		const FLinearColor Lit = GetButtonFill(Kind, 1.0f);
		const float Change = FMath::Abs(Rest.R - Lit.R) + FMath::Abs(Rest.G - Lit.G) + FMath::Abs(Rest.B - Lit.B) + FMath::Abs(Rest.A - Lit.A);
		TestTrue(FString::Printf(TEXT("Kind %d: a selected button looks different from one at rest"), static_cast<int32>(Kind)), Change > 0.15f);
	}
	TestEqual(TEXT("The primary button is solid"), GetButtonFill(EKiteButtonKind::Primary, 0.0f).A, 1.0f);
	TestTrue(TEXT("Secondary buttons are glass"), GetButtonFill(EKiteButtonKind::Secondary, 0.0f).A < 0.3f);
	TestTrue(TEXT("Quiet buttons are fainter than secondary ones"), GetButtonFill(EKiteButtonKind::Quiet, 0.0f).A < GetButtonFill(EKiteButtonKind::Secondary, 0.0f).A);
	TestTrue(TEXT("The primary label is dark on the light fill"), GetButtonInk(EKiteButtonKind::Primary).GetLuminance() < 0.2f);
	TestTrue(TEXT("Other labels are light on glass"), GetButtonInk(EKiteButtonKind::Secondary).GetLuminance() > 0.8f);

	// A styled button reports its kind and takes the navigator's selection; a plain one does not.
	TSharedPtr<SButton> Styled;
	const TSharedRef<SWidget> Made = MakeButton(Styled, EKiteButtonKind::Quiet, FText::FromString(TEXT("BACK")), EKiteMenuIcon::Back, 16, 44.0f, []() {});
	TestTrue(TEXT("MakeButton makes a button"), Styled.IsValid());
	TestTrue(TEXT("styled as asked"), GetButtonKind(Styled) == TOptional<EKiteButtonKind>(EKiteButtonKind::Quiet));
	TestTrue(TEXT("and it takes the selection"), SetButtonSelected(Styled, true));
	const TSharedPtr<SButton> Plain = SNew(SButton);
	TestFalse(TEXT("A plain button has no kind"), GetButtonKind(Plain).IsSet());
	TestFalse(TEXT("and is left to the navigator's own highlight"), SetButtonSelected(Plain, true));

	FKiteMenuNavigator Navigator;
	Navigator.AddButton(Styled, []() {});
	Navigator.Select(0);
	TestTrue(TEXT("The navigator knows the control on screen"), Navigator.GetItemWidget(0) == Styled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfMenuStyleOnePrimaryTest, "KiteSurf.UI.Style.OnePrimaryButtonPerMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfMenuStyleOnePrimaryTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World created"), World))
	{
		return false;
	}

	auto CountKinds = [this](FKiteMenuNavigator& Navigator, const TCHAR* Menu)
	{
		int32 Primary = 0;
		int32 FirstPrimary = INDEX_NONE;
		int32 Styled = 0;
		for (int32 Index = 0; Index < Navigator.Num(); ++Index)
		{
			const TOptional<EKiteButtonKind> Kind = KiteSurfMenuStyle::GetButtonKind(Navigator.GetItemWidget(Index));
			Styled += Kind.IsSet() ? 1 : 0;
			if (Kind == TOptional<EKiteButtonKind>(EKiteButtonKind::Primary))
			{
				FirstPrimary = Primary++ == 0 ? Index : FirstPrimary;
			}
		}
		TestEqual(FString::Printf(TEXT("%s: one primary button"), Menu), Primary, 1);
		TestEqual(FString::Printf(TEXT("%s: the primary is the first item, where the menu opens"), Menu), FirstPrimary, 0);
		TestEqual(FString::Printf(TEXT("%s: every item is a styled button"), Menu), Styled, Navigator.Num());
	};

	// Each menu's Slate tree is held for the check: out of the viewport nothing else keeps it alive.
	if (UKiteSurfMainMenuWidget* MainMenu = CreateWidget<UKiteSurfMainMenuWidget>(World, UKiteSurfMainMenuWidget::StaticClass()))
	{
		const TSharedRef<SWidget> Held = MainMenu->TakeWidget();
		CountKinds(MainMenu->GetNavigator(), TEXT("Main menu"));
	}
	if (UKiteSurfPauseMenuWidget* Pause = CreateWidget<UKiteSurfPauseMenuWidget>(World, UKiteSurfPauseMenuWidget::StaticClass()))
	{
		const TSharedRef<SWidget> Held = Pause->TakeWidget();
		CountKinds(Pause->GetNavigator(), TEXT("Pause menu"));
	}

	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
