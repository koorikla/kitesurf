#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "HAL/IConsoleManager.h"
#include "RideFeelComponent.h"
#include "Capture/KiteSurfCinematicCamera.h"

namespace RideFeelTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** What the feel showed at one moment of the scripted jump. */
	struct FSample
	{
		float FovAddDeg = 0.0f;
		float ArmAddCm = 0.0f;
		float Trauma = 0.0f;
		float Stretch = 0.0f;
		float MaxAbsPitchDeg = 0.0f;
		float MinStretch = 0.0f;
		float MaxStretch = 0.0f;
	};

	/**
	 * A scripted big air at a fixed frame rate: 1 s riding, a pop, 2 s in the air with the height
	 * rising to Apex and back, a landing at LandingG with Grade, 1 s riding on. Samples at the apex
	 * (2 s) and 0.25 s after the landing.
	 */
	void RunJump(URideFeelComponent& Feel, float Fps, float ApexCm, float LandingG, ELandingGrade Grade, FSample& AtApex, FSample& AfterLanding)
	{
		const float Dt = 1.0f / Fps;
		const int32 Frames = FMath::RoundToInt(4.0f * Fps);
		FSample Running;
		Running.MinStretch = Running.MaxStretch = 0.0f;
		for (int32 Index = 1; Index <= Frames; ++Index)
		{
			const float T = Index * Dt;
			FRideFeelInputs In;
			In.bAirborne = T > 1.0f && T <= 3.0f;
			In.bTakeoffPopped = true;
			In.HeightAboveWaterCm = In.bAirborne ? ApexCm * FMath::Sin(PI * (T - 1.0f) / 2.0f) : 0.0f;
			In.LandingCount = T > 3.0f ? 1 : 0;
			In.LandingG = LandingG;
			In.LandingGrade = Grade;
			Feel.Advance(In, Dt);
			Running.MaxAbsPitchDeg = FMath::Max(Running.MaxAbsPitchDeg, FMath::Abs(Feel.GetViewPitchAddDeg()));
			Running.MinStretch = FMath::Min(Running.MinStretch, Feel.GetBodyStretch());
			Running.MaxStretch = FMath::Max(Running.MaxStretch, Feel.GetBodyStretch());
			auto Take = [&](FSample& Out)
			{
				Out = Running;
				Out.FovAddDeg = Feel.GetFovAddDeg();
				Out.ArmAddCm = Feel.GetArmAddCm();
				Out.Trauma = Feel.GetTrauma();
				Out.Stretch = Feel.GetBodyStretch();
			};
			if (FMath::IsNearlyEqual(T, 2.0f, 0.5f * Dt))
			{
				Take(AtApex);
			}
			if (FMath::IsNearlyEqual(T, 3.25f, 0.5f * Dt))
			{
				Take(AfterLanding);
			}
		}
	}

	URideFeelComponent* NewFeel(bool bReduced = false)
	{
		URideFeelComponent* Feel = NewObject<URideFeelComponent>();
		Feel->bForceReducedMotion = bReduced;
		return Feel;
	}
}

// The camera feel eases exponentially in time, not per frame: the same jump at 30 and at 120 frames
// a second widens, pulls back, shakes and squashes the same amount at the same moments.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCameraFeelIsFrameRateIndependent, "KiteSurf.Camera.FeelIsFrameRateIndependent", RideFeelTest::Flags)

bool FKiteSurfCameraFeelIsFrameRateIndependent::RunTest(const FString& Parameters)
{
	using namespace RideFeelTest;
	FSample ApexSlow, LandSlow, ApexFast, LandFast;
	RunJump(*NewFeel(), 30.0f, 1500.0f, 5.0f, ELandingGrade::Sketchy, ApexSlow, LandSlow);
	RunJump(*NewFeel(), 120.0f, 1500.0f, 5.0f, ELandingGrade::Sketchy, ApexFast, LandFast);
	TestTrue(FString::Printf(TEXT("Precondition: the apex widened the view (%.2f deg)"), ApexFast.FovAddDeg), ApexFast.FovAddDeg > 4.0f);
	TestTrue(FString::Printf(TEXT("FOV at the apex: %.3f at 30 fps, %.3f at 120"), ApexSlow.FovAddDeg, ApexFast.FovAddDeg), FMath::IsNearlyEqual(ApexSlow.FovAddDeg, ApexFast.FovAddDeg, 0.3f));
	TestTrue(FString::Printf(TEXT("Pull-back at the apex: %.1f at 30 fps, %.1f at 120"), ApexSlow.ArmAddCm, ApexFast.ArmAddCm), FMath::IsNearlyEqual(ApexSlow.ArmAddCm, ApexFast.ArmAddCm, 15.0f));
	TestTrue(FString::Printf(TEXT("FOV after the landing: %.3f at 30 fps, %.3f at 120"), LandSlow.FovAddDeg, LandFast.FovAddDeg), FMath::IsNearlyEqual(LandSlow.FovAddDeg, LandFast.FovAddDeg, 0.3f));
	TestTrue(FString::Printf(TEXT("Trauma after the landing: %.3f at 30 fps, %.3f at 120"), LandSlow.Trauma, LandFast.Trauma), FMath::IsNearlyEqual(LandSlow.Trauma, LandFast.Trauma, 0.05f));
	TestTrue(FString::Printf(TEXT("Deepest squash: %.3f at 30 fps, %.3f at 120"), LandSlow.MinStretch, LandFast.MinStretch), FMath::IsNearlyEqual(LandSlow.MinStretch, LandFast.MinStretch, 0.015f));
	TestTrue(FString::Printf(TEXT("Pop stretch: %.3f at 30 fps, %.3f at 120"), ApexSlow.MaxStretch, ApexFast.MaxStretch), FMath::IsNearlyEqual(ApexSlow.MaxStretch, ApexFast.MaxStretch, 0.015f));
	return true;
}

// Higher is wider: the widening and pull-back grow with the height, the pop stretches the rider, and
// a harder landing squashes deeper and shakes harder.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCameraFeelGrowsWithHeightAndG, "KiteSurf.Camera.FeelGrowsWithHeightAndG", RideFeelTest::Flags)

bool FKiteSurfCameraFeelGrowsWithHeightAndG::RunTest(const FString& Parameters)
{
	using namespace RideFeelTest;
	FSample LowApex, LowLand, HighApex, HighLand;
	RunJump(*NewFeel(), 60.0f, 300.0f, 2.0f, ELandingGrade::Clean, LowApex, LowLand);
	RunJump(*NewFeel(), 60.0f, 2500.0f, 7.0f, ELandingGrade::Clean, HighApex, HighLand);
	TestTrue(FString::Printf(TEXT("A 25 m apex is wider than a 3 m one (%.2f against %.2f deg)"), HighApex.FovAddDeg, LowApex.FovAddDeg), HighApex.FovAddDeg > LowApex.FovAddDeg + 4.0f);
	TestTrue(FString::Printf(TEXT("and further back (%.0f against %.0f cm)"), HighApex.ArmAddCm, LowApex.ArmAddCm), HighApex.ArmAddCm > LowApex.ArmAddCm + 200.0f);
	TestTrue(FString::Printf(TEXT("The pop stretches the rider (%.3f)"), LowApex.MaxStretch), LowApex.MaxStretch > 0.04f);
	TestTrue(FString::Printf(TEXT("A 7 g landing squashes deeper than a 2 g one (%.3f against %.3f)"), HighLand.MinStretch, LowLand.MinStretch), HighLand.MinStretch < LowLand.MinStretch - 0.02f);
	TestTrue(FString::Printf(TEXT("and shakes: trauma %.2f against %.2f"), HighLand.Trauma, LowLand.Trauma), HighLand.Trauma > 0.3f && LowLand.Trauma < 0.05f);
	TestTrue(FString::Printf(TEXT("The shake stays small (%.2f deg)"), HighLand.MaxAbsPitchDeg), HighLand.MaxAbsPitchDeg < 2.5f);
	return true;
}

// REDUCED MOTION (kitesurf.ReducedMotion): no shake and no punch, half the height widening.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCameraReducedMotionTurnsShakeDown, "KiteSurf.Camera.ReducedMotionTurnsShakeDown", RideFeelTest::Flags)

bool FKiteSurfCameraReducedMotionTurnsShakeDown::RunTest(const FString& Parameters)
{
	using namespace RideFeelTest;
	FSample FullApex, FullLand, CalmApex, CalmLand;
	RunJump(*NewFeel(false), 60.0f, 2500.0f, 7.0f, ELandingGrade::Sketchy, FullApex, FullLand);
	RunJump(*NewFeel(true), 60.0f, 2500.0f, 7.0f, ELandingGrade::Sketchy, CalmApex, CalmLand);
	TestTrue(FString::Printf(TEXT("Precondition: the full feel shakes on the landing (%.2f deg)"), FullLand.MaxAbsPitchDeg), FullLand.MaxAbsPitchDeg > 0.2f);
	TestTrue(FString::Printf(TEXT("Reduced motion: no shake at all (%.4f deg)"), CalmLand.MaxAbsPitchDeg), CalmLand.MaxAbsPitchDeg == 0.0f);
	TestTrue(FString::Printf(TEXT("Reduced motion: at most half the widening (%.2f against %.2f deg)"), CalmApex.FovAddDeg, FullApex.FovAddDeg), CalmApex.FovAddDeg <= 0.5f * FullApex.FovAddDeg + 0.01f);
	TestTrue(FString::Printf(TEXT("Reduced motion: still some (%.2f deg)"), CalmApex.FovAddDeg), CalmApex.FovAddDeg > 1.0f);

	// The cvar is the switch the settings menu sets.
	IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("kitesurf.ReducedMotion"));
	TestNotNull(TEXT("kitesurf.ReducedMotion exists"), Var);
	if (Var)
	{
		const int32 Was = Var->GetInt();
		URideFeelComponent* Feel = NewFeel(false);
		Var->Set(1, ECVF_SetByCode);
		TestTrue(TEXT("kitesurf.ReducedMotion 1 turns reduced motion on"), Feel->IsReducedMotion());
		Var->Set(0, ECVF_SetByCode);
		TestFalse(TEXT("kitesurf.ReducedMotion 0 turns it off"), Feel->IsReducedMotion());
		Var->Set(Was, ECVF_SetByCode);
	}
	return true;
}

// The cinematic Wide and Low shots are lifted clear of a wave crest under the camera, and left alone
// where the water is already well below.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCameraCinematicStaysAboveWater, "KiteSurf.Camera.CinematicStaysAboveWater", RideFeelTest::Flags)

bool FKiteSurfCameraCinematicStaysAboveWater::RunTest(const FString& Parameters)
{
	const float Clear = AKiteSurfCinematicCamera::MinClearanceAboveWaterCm;
	for (const EKiteSurfShot Shot : { EKiteSurfShot::Low, EKiteSurfShot::Wide })
	{
		// The shot as composed on flat water at the rider, then a 3 m crest under the camera.
		const FKiteSurfShotFrame Frame = AKiteSurfCinematicCamera::ComputeShotFrame(Shot, FVector(0.0, 0.0, 30.0), FVector(1000.0, 0.0, 0.0),
			FVector(500.0, 1800.0, 1500.0), 0.5f, FVector::ZeroVector, 0.0f);
		const FVector OnCrest = AKiteSurfCinematicCamera::ClampAboveWater(Frame.Location, 300.0f);
		TestTrue(FString::Printf(TEXT("Shot %d over a 3 m crest: camera at %.0f cm"), static_cast<int32>(Shot), OnCrest.Z), OnCrest.Z >= 300.0f + Clear - 0.01f);
		const FVector OnTrough = AKiteSurfCinematicCamera::ClampAboveWater(Frame.Location, -300.0f);
		TestTrue(FString::Printf(TEXT("Shot %d over a trough: left where composed"), static_cast<int32>(Shot)), OnTrough.Equals(Frame.Location));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
