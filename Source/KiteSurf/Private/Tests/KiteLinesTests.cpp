#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "KiteLinesComponent.h"
#include "FeelBench.h"
#include "KiteRiderPawn.h"
#include "KiteComponent.h"
#include "KiteSurfGameMode.h"
#include "KiteSurfUnits.h"
#include "WindComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS

// The flying lines are drawn, not simulated (UKiteLinesComponent): straight under load, one smooth bow
// when the load goes, the same shape at any frame rate, and always from the bar to the kite.

namespace KiteLinesTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float KnotCmS = KiteUnits::CmPerKnot;
	/** The rig in these tests: 24 m lines. */
	constexpr float LineLengthCm = 2400.0f;
	constexpr EKiteLine AllLines[] = { EKiteLine::SteerLeft, EKiteLine::SteerRight, EKiteLine::PowerLeft, EKiteLine::PowerRight };
	const TCHAR* const LineNames[] = { TEXT("left steering line"), TEXT("right steering line"), TEXT("left power line"), TEXT("right power line") };

	/** The lines on their own: a bare actor with the component, fed by the test. */
	struct FLinesFixture
	{
		UWorld* World = nullptr;
		UKiteLinesComponent* Lines = nullptr;

		FLinesFixture()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			AActor* Actor = World ? World->SpawnActor<AActor>() : nullptr;
			Lines = Actor ? NewObject<UKiteLinesComponent>(Actor, TEXT("KiteLines")) : nullptr;
			if (Lines)
			{
				Lines->RegisterComponent();
			}
		}

		~FLinesFixture()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}
	};

	/**
	 * A 9 m kite on 24 m lines seen from a bar at head height: the kite at ElevationDeg above the horizon,
	 * downwind along +X and SideCm to the right, DistanceCm from the bar.
	 */
	FKiteLinesInput MakeInput(float DistanceCm, float ElevationDeg, float TensionN, float SideCm = 0.0f, float WindKnots = 20.0f)
	{
		FKiteLinesInput Input;
		const FVector BarCentre(0.0f, 0.0f, 150.0f);
		const float ElevationRad = FMath::DegreesToRadians(ElevationDeg);
		const FVector Kite = BarCentre + FVector(FMath::Cos(ElevationRad) * DistanceCm, SideCm, FMath::Sin(ElevationRad) * DistanceCm);
		Input.Start[static_cast<int32>(EKiteLine::SteerLeft)] = BarCentre + FVector(0.0f, -25.0f, 0.0f);
		Input.Start[static_cast<int32>(EKiteLine::SteerRight)] = BarCentre + FVector(0.0f, 25.0f, 0.0f);
		Input.Start[static_cast<int32>(EKiteLine::PowerLeft)] = BarCentre + FVector(-20.0f, 0.0f, -40.0f);
		Input.Start[static_cast<int32>(EKiteLine::PowerRight)] = BarCentre + FVector(-20.0f, 0.0f, -40.0f);
		Input.End[static_cast<int32>(EKiteLine::SteerLeft)] = Kite + FVector(-60.0f, -330.0f, -180.0f);
		Input.End[static_cast<int32>(EKiteLine::SteerRight)] = Kite + FVector(-60.0f, 330.0f, -180.0f);
		Input.End[static_cast<int32>(EKiteLine::PowerLeft)] = Kite + FVector(40.0f, -150.0f, -60.0f);
		Input.End[static_cast<int32>(EKiteLine::PowerRight)] = Kite + FVector(40.0f, 150.0f, -60.0f);
		Input.LineLengthCm = LineLengthCm;
		Input.KiteDistanceCm = DistanceCm;
		Input.TensionN = TensionN;
		Input.AirVelocity = FVector(WindKnots * KnotCmS, 0.0f, 0.0f);
		return Input;
	}

	float PolylineLengthCm(const TArray<FVector>& Points)
	{
		float LengthCm = 0.0f;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			LengthCm += FVector::Dist(Points[Index - 1], Points[Index]);
		}
		return LengthCm;
	}

	/** The largest turn between neighbouring pieces of the drawn line (deg): a kink or a wiggle shows here. */
	float MaxBendDeg(const TArray<FVector>& Points)
	{
		float MaxDeg = 0.0f;
		for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
		{
			const FVector A = (Points[Index] - Points[Index - 1]).GetSafeNormal();
			const FVector B = (Points[Index + 1] - Points[Index]).GetSafeNormal();
			MaxDeg = FMath::Max(MaxDeg, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(FVector::DotProduct(A, B)), -1.0f, 1.0f))));
		}
		return MaxDeg;
	}

	/** True if every piece of the line bends the same way as the sag: one bow, no S and no wiggle. */
	bool IsOneBow(const TArray<FVector>& Points, const FVector& Sag)
	{
		for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
		{
			const FVector Curvature = Points[Index - 1] + Points[Index + 1] - 2.0f * Points[Index];
			if (FVector::DotProduct(Curvature, Sag) > 0.01f)
			{
				return false;
			}
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesStraightWhenTaut, "KiteSurf.Gear.LinesStraightWhenTaut", KiteLinesTest::Flags)

bool FKiteSurfLinesStraightWhenTaut::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;

	// The formula first: 0.12 N/m of wind on 24 m at 300 N is 0.12 * 24^2 / (8 * 300) m.
	TestNearlyEqual(TEXT("Sag of a loaded line (cm)"), KiteLineShape::TensionSagCm(2400.0f, 300.0f, 0.12f), 2.88f, 0.01f);
	TestNearlyEqual(TEXT("A straight line is as long as its chord (cm)"), KiteLineShape::ArcLengthCm(2300.0f, 0.0f), 2300.0f, 0.001f);
	TestNearlyEqual(TEXT("A shallow parabola is 8 s^2 / (3 d) longer than its chord (cm)"), KiteLineShape::ArcLengthCm(2300.0f, 100.0f), 2300.0f + 8.0f * 100.0f * 100.0f / (3.0f * 2300.0f), 0.1f);
	for (const float SlackCm : { 1.0f, 100.0f, 600.0f, 1500.0f })
	{
		const float SagCm = KiteLineShape::SlackSagCm(2300.0f, SlackCm);
		TestNearlyEqual(FString::Printf(TEXT("The sag for %.0f cm of slack (%.1f cm) makes a curve exactly that much longer than the chord (cm)"), SlackCm, SagCm),
			KiteLineShape::ArcLengthCm(2300.0f, SagCm), 2300.0f + SlackCm, 0.05f);
	}

	FLinesFixture Fixture;
	UKiteLinesComponent* Lines = Fixture.Lines;
	TestNotNull(TEXT("Lines component created"), Lines);
	if (!Lines)
	{
		return false;
	}

	// Riding: a rider's weight and more in the lines, 20 kn across them, at every height of the kite.
	for (const float ElevationDeg : { 15.0f, 45.0f, 80.0f })
	{
		float SagAt[3] = { 0.0f, 0.0f, 0.0f };
		int32 Case = 0;
		for (const float TensionN : { 2500.0f, 800.0f, 250.0f })
		{
			Lines->SetInput(MakeInput(2400.0f, ElevationDeg, TensionN));
			for (int32 Frame = 0; Frame < 120; ++Frame)
			{
				Lines->Advance(1.0f / 60.0f);
			}
			for (const EKiteLine Line : AllLines)
			{
				const float DeviationCm = Lines->GetMaxDeviationCm(Line);
				const float ChordCm = FVector::Dist(Lines->GetLineStart(Line), Lines->GetLineEnd(Line));
				// Under 0.5 % of the line at a riding load: less than the line's own drawn width at the chase camera's distance.
				const float LimitCm = TensionN >= 800.0f ? 12.0f : 40.0f;
				TestTrue(FString::Printf(TEXT("Kite at %.0f deg, %.0f N: the %s is straight (%.1f cm off its %.0f cm chord, limit %.0f)"),
					ElevationDeg, TensionN, LineNames[static_cast<int32>(Line)], DeviationCm, ChordCm, LimitCm), DeviationCm < LimitCm);
			}
			SagAt[Case++] = Lines->GetLineSag(EKiteLine::SteerLeft).Size();
		}
		TestTrue(FString::Printf(TEXT("Kite at %.0f deg: less tension shows as more curve (%.2f < %.2f < %.2f cm)"), ElevationDeg, SagAt[0], SagAt[1], SagAt[2]),
			SagAt[0] < SagAt[1] && SagAt[1] < SagAt[2]);
	}

	// A line at full length never hangs like a slack one, even with nothing in it.
	Lines->SetInput(MakeInput(2400.0f, 45.0f, 0.0f));
	for (int32 Frame = 0; Frame < 240; ++Frame)
	{
		Lines->Advance(1.0f / 60.0f);
	}
	for (const EKiteLine Line : AllLines)
	{
		const float ChordCm = FVector::Dist(Lines->GetLineStart(Line), Lines->GetLineEnd(Line));
		TestTrue(FString::Printf(TEXT("No tension but full length: the %s bows at most %.0f %% of its length (%.1f cm)"), LineNames[static_cast<int32>(Line)],
			Lines->MaxTautSagFraction * 100.0f, Lines->GetMaxDeviationCm(Line)), Lines->GetMaxDeviationCm(Line) <= Lines->MaxTautSagFraction * ChordCm + 0.1f);
		TestEqual(FString::Printf(TEXT("and the %s has no slack (cm)"), LineNames[static_cast<int32>(Line)]), Lines->GetSlackCm(), 0.0f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesSagSmoothlyWhenSlack, "KiteSurf.Gear.LinesSagSmoothlyWhenSlack", KiteLinesTest::Flags)

bool FKiteSurfLinesSagSmoothlyWhenSlack::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;
	FLinesFixture Fixture;
	UKiteLinesComponent* Lines = Fixture.Lines;
	TestNotNull(TEXT("Lines component created"), Lines);
	if (!Lines)
	{
		return false;
	}
	constexpr float Dt = 1.0f / 60.0f;
	constexpr EKiteLine Watched = EKiteLine::PowerLeft;

	// Flying, then the kite drops a metre towards the rider with nothing in the lines, in light air.
	Lines->SetInput(MakeInput(2400.0f, 50.0f, 900.0f, 0.0f, 4.0f));
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		Lines->Advance(Dt);
	}
	const float TautSagCm = Lines->GetLineSag(Watched).Size();
	Lines->SetInput(MakeInput(2300.0f, 50.0f, 0.0f, 0.0f, 4.0f));

	const float ChordCm = FVector::Dist(Lines->GetLineStart(Watched), Lines->GetLineEnd(Watched));
	float LastSagCm = TautSagCm;
	float LargestStepCm = 0.0f;
	float LargestBendDeg = 0.0f;
	bool bGrewEveryFrame = true;
	bool bOneBow = true;
	float SagAfterTenthCm = 0.0f;
	TArray<FVector> Points;
	for (int32 Frame = 0; Frame < 180; ++Frame)
	{
		Lines->Advance(Dt);
		const float SagCm = Lines->GetLineSag(Watched).Size();
		bGrewEveryFrame &= SagCm > LastSagCm - 0.001f;
		LargestStepCm = FMath::Max(LargestStepCm, FMath::Abs(SagCm - LastSagCm));
		LastSagCm = SagCm;
		if (Frame == 5)
		{
			SagAfterTenthCm = SagCm;
		}
		for (const EKiteLine Line : AllLines)
		{
			Lines->GetLinePoints(Line, Points);
			bOneBow &= IsOneBow(Points, Lines->GetLineSag(Line));
			LargestBendDeg = FMath::Max(LargestBendDeg, MaxBendDeg(Points));
		}
	}
	const float SlackCm = Lines->GetSlackCm();
	const float ExpectedSagCm = KiteLineShape::SlackSagCm(ChordCm, SlackCm);
	TestTrue(FString::Printf(TEXT("The kite came a metre closer on the same lines (%.1f cm of slack)"), SlackCm), SlackCm > 80.0f && SlackCm < 120.0f);
	TestNearlyEqual(TEXT("The slack line settles in the sag that takes up its slack (cm)"), LastSagCm, ExpectedSagCm, 1.0f);
	TestTrue(FString::Printf(TEXT("which is a visible curve (%.0f cm on a %.0f cm chord)"), LastSagCm, ChordCm), LastSagCm > 200.0f);
	TestTrue(TEXT("The sag grows frame after frame without swinging back"), bGrewEveryFrame);
	TestTrue(FString::Printf(TEXT("It eases in: %.1f cm after a tenth of a second, at most %.1f cm in any frame"), SagAfterTenthCm, LargestStepCm),
		SagAfterTenthCm < 0.25f * ExpectedSagCm && LargestStepCm < 0.06f * ExpectedSagCm);
	TestTrue(TEXT("Every line is one bow all the way down: no S, no wiggle"), bOneBow);
	TestTrue(FString::Printf(TEXT("and smooth: neighbouring pieces turn at most %.1f deg"), LargestBendDeg), LargestBendDeg < 8.0f);
	TestTrue(FString::Printf(TEXT("A slack line hangs down (sag %s)"), *Lines->GetLineSag(Watched).ToString()), Lines->GetLineSag(Watched).Z < -0.5f * LastSagCm);
	Lines->GetLinePoints(Watched, Points);
	TestNearlyEqual(TEXT("The drawn line is as long as the line (cm)"), PolylineLengthCm(Points), ChordCm + SlackCm, 0.01f * ChordCm);

	// A breeze across a slack line carries its belly downwind.
	FKiteLinesInput Breeze = MakeInput(2300.0f, 50.0f, 0.0f, 0.0f, 4.0f);
	Breeze.AirVelocity = FVector(0.0f, 25.0f * KnotCmS, 0.0f);
	Lines->SetInput(Breeze);
	for (int32 Frame = 0; Frame < 180; ++Frame)
	{
		Lines->Advance(Dt);
	}
	TestTrue(FString::Printf(TEXT("25 kn from the left blows the slack line's belly to the right (sag %s)"), *Lines->GetLineSag(Watched).ToString()),
		Lines->GetLineSag(Watched).Y > 100.0f);
	TestNearlyEqual(TEXT("with the same sag: the slack decides how much, the air only where (cm)"), static_cast<float>(Lines->GetLineSag(Watched).Size()), ExpectedSagCm, 1.0f);

	// The kite catches the wind again: the line pulls straight quickly and does not whip through to the other side.
	const FVector SagBefore = Lines->GetLineSag(Watched);
	Lines->SetInput(MakeInput(2400.0f, 50.0f, 900.0f, 0.0f, 4.0f));
	bool bShrankEveryFrame = true;
	bool bStayedOnItsSide = true;
	LastSagCm = SagBefore.Size();
	float SagAfterQuarterSecondCm = 0.0f;
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		Lines->Advance(Dt);
		const FVector Sag = Lines->GetLineSag(Watched);
		bShrankEveryFrame &= Sag.Size() < LastSagCm + 0.5f; // the last centimetres settle on the load's own small bow
		bStayedOnItsSide &= FVector::DotProduct(Sag, SagBefore) > -1.0f;
		LastSagCm = Sag.Size();
		if (Frame == 14)
		{
			SagAfterQuarterSecondCm = LastSagCm;
		}
	}
	TestTrue(TEXT("Taking load, the sag only shrinks"), bShrankEveryFrame);
	TestTrue(TEXT("and the line does not whip through to the other side"), bStayedOnItsSide);
	TestTrue(FString::Printf(TEXT("It is nearly straight a quarter of a second later (%.1f cm) and straight after a second (%.1f cm)"), SagAfterQuarterSecondCm, LastSagCm),
		SagAfterQuarterSecondCm < 0.1f * SagBefore.Size() && LastSagCm < 5.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesSameShapeAt30And120Fps, "KiteSurf.Gear.LinesSameShapeAt30And120Fps", KiteLinesTest::Flags)

bool FKiteSurfLinesSameShapeAt30And120Fps::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;

	// One scripted five seconds: the kite swings across the window, drops a metre and a half slack at
	// 1 s, drifts back out, and takes load again at 3 s.
	auto InputAt = [](float Time)
	{
		const float SideCm = 600.0f * FMath::Sin(Time * 1.7f);
		const float ElevationDeg = 45.0f + 20.0f * FMath::Sin(Time * 0.9f);
		if (Time < 1.0f)
		{
			return MakeInput(2400.0f, ElevationDeg, 900.0f, SideCm);
		}
		if (Time < 3.0f)
		{
			const float DropCm = 150.0f * FMath::Sin((Time - 1.0f) * UE_PI / 2.0f);
			return MakeInput(2400.0f - DropCm, ElevationDeg, 0.0f, SideCm);
		}
		return MakeInput(2400.0f, ElevationDeg, 600.0f + 300.0f * (Time - 3.0f), SideCm);
	};
	// The moments compared: flying, falling slack, deepest, coming tight, just tight, and settled.
	const float SampleTimes[] = { 0.5f, 1.2f, 1.5f, 2.0f, 2.6f, 3.1f, 3.5f, 5.0f };

	struct FRun
	{
		TArray<TArray<FVector>> Shapes; // per sample time, the four lines' points in a row
		float LargestSagCm = 0.0f;
		bool bFinite = true;
	};
	// FrameTime gives the length of each frame; every run lands exactly on the sample times.
	auto Play = [&](TFunctionRef<float(float)> FrameTime)
	{
		FRun Run;
		FLinesFixture Fixture;
		UKiteLinesComponent* Lines = Fixture.Lines;
		if (!Lines)
		{
			return Run;
		}
		Lines->SetInput(InputAt(0.0f));
		float Time = 0.0f;
		for (const float SampleTime : SampleTimes)
		{
			while (Time < SampleTime - 1.e-4f)
			{
				const float Dt = FMath::Min(FrameTime(Time), SampleTime - Time);
				Time += Dt;
				Lines->SetInput(InputAt(Time));
				Lines->Advance(Dt);
				for (const EKiteLine Line : AllLines)
				{
					const FVector Sag = Lines->GetLineSag(Line);
					Run.bFinite &= !Sag.ContainsNaN();
					Run.LargestSagCm = FMath::Max(Run.LargestSagCm, static_cast<float>(Sag.Size()));
				}
			}
			TArray<FVector>& Shape = Run.Shapes.AddDefaulted_GetRef();
			TArray<FVector> Points;
			for (const EKiteLine Line : AllLines)
			{
				Lines->GetLinePoints(Line, Points);
				Shape.Append(Points);
			}
		}
		return Run;
	};
	auto LargestDifferenceCm = [](const TArray<FVector>& A, const TArray<FVector>& B)
	{
		float Cm = A.Num() == B.Num() ? 0.0f : TNumericLimits<float>::Max();
		for (int32 Index = 0; Index < A.Num() && Index < B.Num(); ++Index)
		{
			Cm = FMath::Max(Cm, static_cast<float>(FVector::Dist(A[Index], B[Index])));
		}
		return Cm;
	};

	const FRun At120 = Play([](float) { return 1.0f / 120.0f; });
	const FRun At60 = Play([](float) { return 1.0f / 60.0f; });
	const FRun At30 = Play([](float) { return 1.0f / 30.0f; });
	// A loaded phone: 30 fps with a third-of-a-second hitch as the lines go slack and another as they come tight.
	const FRun Hitching = Play([](float Time)
	{
		return FMath::IsNearlyEqual(Time, 1.0f, 0.01f) || FMath::IsNearlyEqual(Time, 3.0f, 0.01f) ? 0.35f : 1.0f / 30.0f;
	});
	TestEqual(TEXT("Every run reached every sample"), At120.Shapes.Num() + At60.Shapes.Num() + At30.Shapes.Num() + Hitching.Shapes.Num(), 4 * static_cast<int32>(UE_ARRAY_COUNT(SampleTimes)));
	if (At120.Shapes.Num() != UE_ARRAY_COUNT(SampleTimes) || At60.Shapes.Num() != At120.Shapes.Num() || At30.Shapes.Num() != At120.Shapes.Num() || Hitching.Shapes.Num() != At120.Shapes.Num())
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("The scenario makes a real sag (%.0f cm at 120 fps)"), At120.LargestSagCm), At120.LargestSagCm > 250.0f);

	for (int32 Sample = 0; Sample < UE_ARRAY_COUNT(SampleTimes); ++Sample)
	{
		const float At30Cm = LargestDifferenceCm(At30.Shapes[Sample], At120.Shapes[Sample]);
		const float At60Cm = LargestDifferenceCm(At60.Shapes[Sample], At120.Shapes[Sample]);
		// 5 cm on a 24 m line with a sag of metres: a fifth of a percent, under a pixel in the chase view.
		TestTrue(FString::Printf(TEXT("t = %.1f s: the lines at 30 fps are where they are at 120 fps (%.2f cm apart)"), SampleTimes[Sample], At30Cm), At30Cm < 5.0f);
		TestTrue(FString::Printf(TEXT("t = %.1f s: and at 60 fps (%.2f cm apart)"), SampleTimes[Sample], At60Cm), At60Cm < 5.0f);
	}

	// Hitches: nothing blows up or overshoots, and once the frames flow again the lines are where they would have been.
	TestTrue(TEXT("Hitching frames keep every sag finite"), Hitching.bFinite && At30.bFinite && At120.bFinite);
	TestTrue(FString::Printf(TEXT("A hitch does not throw a line further out than the smooth run's deepest sag (%.0f against %.0f cm)"), Hitching.LargestSagCm, At120.LargestSagCm),
		Hitching.LargestSagCm < At120.LargestSagCm * 1.05f);
	const int32 Deepest = 3, Settled = UE_ARRAY_COUNT(SampleTimes) - 1;
	const float DeepestCm = LargestDifferenceCm(Hitching.Shapes[Deepest], At120.Shapes[Deepest]);
	const float SettledCm = LargestDifferenceCm(Hitching.Shapes[Settled], At120.Shapes[Settled]);
	TestTrue(FString::Printf(TEXT("A second after a hitch the lines are back on the smooth run's shape (%.1f cm apart)"), DeepestCm), DeepestCm < 15.0f);
	TestTrue(FString::Printf(TEXT("and settled they are the same (%.2f cm apart)"), SettledCm), SettledCm < 1.0f);

	// One enormous frame from rest lands on the target, not past it.
	{
		FLinesFixture Fixture;
		if (UKiteLinesComponent* Lines = Fixture.Lines)
		{
			Lines->SetInput(MakeInput(2400.0f, 45.0f, 900.0f));
			Lines->Advance(1.0f / 60.0f);
			Lines->SetInput(MakeInput(2300.0f, 45.0f, 0.0f));
			Lines->Advance(0.0f); // a paused frame changes nothing
			const float SagBeforeCm = Lines->GetLineSag(EKiteLine::PowerLeft).Size();
			Lines->Advance(5.0f);
			Lines->Advance(5.0f);
			const float ChordCm = FVector::Dist(Lines->GetLineStart(EKiteLine::PowerLeft), Lines->GetLineEnd(EKiteLine::PowerLeft));
			const float ExpectedCm = KiteLineShape::SlackSagCm(ChordCm, Lines->GetSlackCm());
			TestTrue(FString::Printf(TEXT("A zero-length frame leaves the line as it was (%.2f cm)"), SagBeforeCm), SagBeforeCm < 10.0f);
			TestNearlyEqual(TEXT("Two five-second frames land on the slack sag (cm)"), static_cast<float>(Lines->GetLineSag(EKiteLine::PowerLeft).Size()), ExpectedCm, 0.5f);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesStayAttached, "KiteSurf.Gear.LinesStayAttached", KiteLinesTest::Flags)

bool FKiteSurfLinesStayAttached::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;
	TGuardValue<bool> ScriptExecutionGuard(GAllowActorScriptExecutionInEditor, true);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	UKiteComponent* Kite = Pawn ? Pawn->GetKite() : nullptr;
	UWindComponent* Wind = Pawn ? Pawn->GetWind() : nullptr;
	TestTrue(TEXT("Pawn with a kite and wind spawned"), Kite && Wind);
	if (!Kite || !Wind)
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	Wind->BaseWind = FVector(20.0f * KnotCmS, 0.0f, 0.0f);
	Wind->GustStrength = 0.0f;
	Wind->DirectionDriftDeg = 0.0f;
	Pawn->DispatchBeginPlay();
	AKiteSurfGameMode::InitializeRide(Pawn, 12.0f * KnotCmS, 1.0f);
	UKiteLinesComponent* Lines = Kite->GetLines();
	const UStaticMeshComponent* Mesh = Kite->GetKiteMesh();
	TestTrue(TEXT("The kite draws its lines and its mesh"), Lines && Mesh);
	if (!Lines || !Mesh)
	{
		World->DestroyWorld(false);
		return false;
	}

	const TCHAR* const Sockets[] = { TEXT("LineBackLeft"), TEXT("LineBackRight"), TEXT("LineFrontLeft"), TEXT("LineFrontRight") };
	constexpr float Dt = 1.0f / 60.0f;
	float WorstKiteEndCm = 0.0f;
	float WorstBarEndCm = 0.0f;
	float WorstTautDeviationCm = 0.0f;
	int32 LoadedFrames = 0;
	float DeepestSlackSagCm = 0.0f;
	float LowestPointAboveWaterCm = TNumericLimits<float>::Max();
	bool bWasSlack = false;
	float WorstSlackWhileTautCm = 0.0f;
	float WorstLengthErrorCm = 0.0f;
	int32 Settled = 0;
	TArray<FVector> Points;
	// One frame of the game: the pawn (which flies the kite and gives the lines their ends), then the lines.
	auto Frame = [&](bool bRiding)
	{
		Pawn->Tick(Dt);
		Lines->Advance(Dt);
		Settled = Lines->GetSlackCm() > 0.0f ? Settled + 1 : 0;
		const FVector BarEnds[] = { Kite->GetBarEndWorldPosition(true), Kite->GetBarEndWorldPosition(false) };
		for (const EKiteLine Line : AllLines)
		{
			const int32 Index = static_cast<int32>(Line);
			Lines->GetLinePoints(Line, Points);
			WorstKiteEndCm = FMath::Max(WorstKiteEndCm, static_cast<float>(FVector::Dist(Points.Last(), Mesh->GetSocketLocation(Sockets[Index]))));
			if (Index < 2)
			{
				WorstBarEndCm = FMath::Max(WorstBarEndCm, static_cast<float>(FVector::Dist(Points[0], BarEnds[Index])));
			}
			if (bRiding && Kite->AreLinesTaut() && Kite->GetLineTensionN() >= 300.0f)
			{
				WorstTautDeviationCm = FMath::Max(WorstTautDeviationCm, Lines->GetMaxDeviationCm(Line));
				++LoadedFrames;
			}
			if (Kite->AreLinesTaut())
			{
				WorstSlackWhileTautCm = FMath::Max(WorstSlackWhileTautCm, Lines->GetSlackCm());
			}
			if (Lines->GetSlackCm() > 0.0f)
			{
				bWasSlack = true;
				// Above the water the drawn line is the rig's length: the chord plus the slack.
				if (Lines->GetSlackCm() < 300.0f && Points[0].Z > 600.0f && Points.Last().Z > 600.0f && Settled > 60)
				{
					WorstLengthErrorCm = FMath::Max(WorstLengthErrorCm, FMath::Abs(Lines->GetDrawnLengthCm(Line) - Lines->GetLineLengthCm(Line)));
				}
				DeepestSlackSagCm = FMath::Max(DeepestSlackSagCm, Lines->GetMaxDeviationCm(Line));
			}
			for (int32 Point = 1; Point + 1 < Points.Num(); ++Point)
			{
				// Flat water at Z = 0 in a bare world. A point may be lower than its clearance only where the straight chord is.
				const float ChordZ = FMath::Lerp(Points[0].Z, Points.Last().Z, static_cast<float>(Point) / (Points.Num() - 1));
				LowestPointAboveWaterCm = FMath::Min(LowestPointAboveWaterCm, static_cast<float>(Points[Point].Z) - FMath::Min(Lines->WaterClearanceCm, ChordZ));
			}
		}
	};

	// Riding in 20 kn: the lines are loaded.
	for (int32 Index = 0; Index < 6 * 60; ++Index)
	{
		Frame(Index > 120);
	}
	TestTrue(FString::Printf(TEXT("Riding in 20 kn the lines are taut (%.0f N now) and carried 300 N or more in %d line-frames"), Kite->GetLineTensionN(), LoadedFrames), Kite->AreLinesTaut() && LoadedFrames > 240);
	TestEqual(TEXT("While the kite reports taut lines, the rig has no slack to draw (cm)"), WorstSlackWhileTautCm, 0.0f);
	TestTrue(FString::Printf(TEXT("and with that load they are straight to the eye: at most %.1f cm off the chord"), WorstTautDeviationCm), WorstTautDeviationCm < 15.0f);
	TestTrue(FString::Printf(TEXT("Riding, every line ends on its socket on the kite (%.2f cm off) and the steering lines start at the bar ends (%.2f cm off)"), WorstKiteEndCm, WorstBarEndCm),
		WorstKiteEndCm < 1.0f && WorstBarEndCm < 0.01f);

	// The wind dies: the kite falls out of the sky, the lines go slack and the kite lands on the water.
	Wind->BaseWind = FVector(2.0f * KnotCmS, 0.0f, 0.0f);
	for (int32 Index = 0; Index < 15 * 60; ++Index)
	{
		Frame(false);
	}
	TestTrue(TEXT("With the wind gone the lines went slack"), bWasSlack);
	TestTrue(FString::Printf(TEXT("and showed it: a sag of up to %.0f cm"), DeepestSlackSagCm), DeepestSlackSagCm > 50.0f);
	TestTrue(FString::Printf(TEXT("Slack or taut, every line still ends on the kite (%.2f cm off) and at the bar (%.2f cm off)"), WorstKiteEndCm, WorstBarEndCm),
		WorstKiteEndCm < 1.0f && WorstBarEndCm < 0.01f);
	TestTrue(FString::Printf(TEXT("A sagging line lies on the water, not under it (lowest point %.2f cm from its floor)"), LowestPointAboveWaterCm), LowestPointAboveWaterCm > -0.01f);

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesKeepTheirLength, "KiteSurf.Gear.LinesKeepTheirLength", KiteLinesTest::Flags)

bool FKiteSurfLinesKeepTheirLength::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;
	FLinesFixture Fixture;
	UKiteLinesComponent* Lines = Fixture.Lines;
	TestNotNull(TEXT("Lines component created"), Lines);
	if (!Lines)
	{
		return false;
	}
	constexpr float Dt = 1.0f / 60.0f;
	auto Settle = [&](const FKiteLinesInput& Input, float Seconds)
	{
		Lines->SetInput(Input);
		for (int32 Frame = 0; Frame < FMath::RoundToInt(Seconds / Dt); ++Frame)
		{
			Lines->Advance(Dt);
		}
	};

	// Loaded at full length: each line is its chord, whatever the tension, and never longer.
	float RigLengthCm[UKiteLinesComponent::NumLines];
	for (const float TensionN : { 3000.0f, 900.0f, 300.0f })
	{
		Settle(MakeInput(LineLengthCm, 45.0f, TensionN), 2.0f);
		for (const EKiteLine Line : AllLines)
		{
			const int32 Index = static_cast<int32>(Line);
			const float ChordCm = FVector::Dist(Lines->GetLineStart(Line), Lines->GetLineEnd(Line));
			RigLengthCm[Index] = ChordCm;
			TestEqual(FString::Printf(TEXT("%.0f N: the %s is as long as its chord (cm)"), TensionN, LineNames[Index]), Lines->GetLineLengthCm(Line), ChordCm);
			TestNearlyEqual(FString::Printf(TEXT("%.0f N: the %s is drawn as long as its chord: no stretch (cm)"), TensionN, LineNames[Index]), Lines->GetDrawnLengthCm(Line), ChordCm, 0.001f * ChordCm);
		}
	}

	// The kite pulls away further than the lines reach (it cannot, but a frame may say so): a straight line, not a longer one.
	Settle(MakeInput(LineLengthCm + 40.0f, 45.0f, 900.0f), 1.0f);
	TestEqual(TEXT("A kite past the end of its lines has no slack (cm)"), Lines->GetSlackCm(), 0.0f);
	TestTrue(FString::Printf(TEXT("and its lines are drawn straight (%.2f cm off the chord)"), Lines->GetMaxDeviationCm(EKiteLine::PowerLeft)), Lines->GetMaxDeviationCm(EKiteLine::PowerLeft) < 5.0f);

	// The kite comes closer: the same length of line hangs between the ends. From a hand's width of slack to a kite two thirds of the way in.
	for (const float CloserCm : { 30.0f, 150.0f, 500.0f, 800.0f })
	{
		for (const float ElevationDeg : { 20.0f, 45.0f, 75.0f })
		{
			// Taut at this height first, for the length each line has there.
			Settle(MakeInput(LineLengthCm, ElevationDeg, 900.0f), 1.0f);
			for (const EKiteLine Line : AllLines)
			{
				RigLengthCm[static_cast<int32>(Line)] = Lines->GetDrawnLengthCm(Line);
			}
			Settle(MakeInput(LineLengthCm - CloserCm, ElevationDeg, 0.0f), 4.0f);
			TestNearlyEqual(TEXT("The slack is the line length less the kite's distance, past the kite's own 5 cm (cm)"), Lines->GetSlackCm(), CloserCm - UKiteLinesComponent::SlackDeadbandCm, 0.01f);
			for (const EKiteLine Line : AllLines)
			{
				const int32 Index = static_cast<int32>(Line);
				const float DrawnCm = Lines->GetDrawnLengthCm(Line);
				const float ChordCm = FVector::Dist(Lines->GetLineStart(Line), Lines->GetLineEnd(Line));
				TestTrue(FString::Printf(TEXT("Kite %.0f cm closer at %.0f deg: the %s is drawn %.1f cm long, the %.1f cm it was when taut (within 1 %%), on a %.1f cm chord"),
					CloserCm, ElevationDeg, LineNames[Index], DrawnCm, RigLengthCm[Index], ChordCm), FMath::Abs(DrawnCm - RigLengthCm[Index]) < 0.01f * RigLengthCm[Index]);
				TestTrue(FString::Printf(TEXT("and as long as the component says the line is (%.1f cm)"), Lines->GetLineLengthCm(Line)), FMath::Abs(DrawnCm - Lines->GetLineLengthCm(Line)) < 0.005f * DrawnCm);
				TestTrue(TEXT("and hangs: longer than its chord"), DrawnCm > ChordCm + 0.5f * (CloserCm - UKiteLinesComponent::SlackDeadbandCm));
			}
		}
	}

	// On the way into the sag and out of it the line is never drawn longer than it is.
	Settle(MakeInput(LineLengthCm, 45.0f, 900.0f), 1.0f);
	float LongestCm = 0.0f;
	const float TautCm = Lines->GetDrawnLengthCm(EKiteLine::PowerLeft);
	for (int32 Frame = 0; Frame < 360; ++Frame)
	{
		const bool bSlack = Frame >= 60 && Frame < 240;
		Lines->SetInput(MakeInput(bSlack ? LineLengthCm - 200.0f : LineLengthCm, 45.0f, bSlack ? 0.0f : 900.0f));
		Lines->Advance(Dt);
		LongestCm = FMath::Max(LongestCm, Lines->GetDrawnLengthCm(EKiteLine::PowerLeft));
	}
	TestTrue(FString::Printf(TEXT("Going slack and coming tight, the line is never drawn longer than it is (%.1f of %.1f cm)"), LongestCm, TautCm), LongestCm < TautCm * 1.002f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesAreThinAndQuiet, "KiteSurf.Gear.LinesAreThinAndQuiet", KiteLinesTest::Flags)

bool FKiteSurfLinesAreThinAndQuiet::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;
	FLinesFixture Fixture;
	UKiteLinesComponent* Lines = Fixture.Lines;
	TestNotNull(TEXT("Lines component created"), Lines);
	if (!Lines)
	{
		return false;
	}
	Lines->SetInput(MakeInput(2400.0f, 45.0f, 900.0f));
	Lines->Advance(1.0f / 60.0f);

	// Cheap: one section, one material, a few hundred triangles, no shadow, no collision.
	TestEqual(TEXT("All four lines are one mesh section"), Lines->GetNumSections(), 1);
	const FProcMeshSection* Section = Lines->GetProcMeshSection(0);
	TestNotNull(TEXT("The section exists"), Section);
	if (Section)
	{
		TestEqual(TEXT("Triangles in the four lines"), Section->ProcIndexBuffer.Num() / 3, UKiteLinesComponent::NumTriangles);
		TestTrue(FString::Printf(TEXT("The lines are within a phone's budget (%d triangles)"), Section->ProcIndexBuffer.Num() / 3), Section->ProcIndexBuffer.Num() / 3 <= 2000);
		bool bFinite = true;
		for (const FProcMeshVertex& Vertex : Section->ProcVertexBuffer)
		{
			bFinite &= !Vertex.Position.ContainsNaN() && Vertex.Normal.IsNormalized();
		}
		TestTrue(TEXT("Every vertex is finite with a unit normal for the material to widen it along"), bFinite);
		TestFalse(TEXT("The lines have no collision"), Section->bEnableCollision);
		// The tube's first ring is LineRadiusCm round the left steering line's start.
		const FVector First = Lines->GetComponentTransform().TransformPosition(Section->ProcVertexBuffer[0].Position);
		TestNearlyEqual(TEXT("A line's own radius (cm)"), static_cast<float>(FVector::Dist(First, Lines->GetLineStart(EKiteLine::SteerLeft))), UKiteLinesComponent::LineRadiusCm, 0.001f);
	}
	TestTrue(TEXT("A real line is 1 to 1.5 mm thick"), UKiteLinesComponent::LineRadiusCm >= 0.05f && UKiteLinesComponent::LineRadiusCm <= 0.075f);
	TestFalse(TEXT("The lines cast no shadow"), Lines->CastShadow);
	TestEqual(TEXT("The lines draw with one material"), Lines->GetNumMaterials(), 1);

	// Barely there: the material draws the tube a pixel wide and as faint as the share of that pixel a 1.2 mm
	// line covers, so it has to know the tube's radius.
	const UMaterialInterface* Material = Lines->GetMaterial(0);
	TestTrue(TEXT("The lines use M_KiteLines"), Material && Material->GetName() == TEXT("M_KiteLines"));
	if (Material)
	{
		float MinPixels = 0.0f, Radius = 0.0f, VertexColour = 0.0f, Gain = 0.0f, Floor = 0.0f, Max = 0.0f;
		TestTrue(TEXT("M_KiteLines has MinPixels, Radius and VertexColour"), Material->GetScalarParameterValue(TEXT("MinPixels"), MinPixels)
			&& Material->GetScalarParameterValue(TEXT("Radius"), Radius) && Material->GetScalarParameterValue(TEXT("VertexColour"), VertexColour));
		TestTrue(TEXT("and OpacityGain, OpacityFloor and OpacityMax"), Material->GetScalarParameterValue(TEXT("OpacityGain"), Gain)
			&& Material->GetScalarParameterValue(TEXT("OpacityFloor"), Floor) && Material->GetScalarParameterValue(TEXT("OpacityMax"), Max));
		TestTrue(FString::Printf(TEXT("A line is drawn a pixel or so wide far away, enough not to break into dots (%.2f)"), MinPixels), MinPixels >= 1.0f && MinPixels <= 1.5f);
		TestNearlyEqual(TEXT("The material's radius is the tube's (cm)"), Radius, UKiteLinesComponent::LineRadiusCm, 0.001f);
		TestNearlyEqual(TEXT("The lines take their colour from the mesh"), VertexColour, 1.0f, 0.001f);
		TestTrue(TEXT("The lines are translucent and lit"), Material->GetBlendMode() == BLEND_Translucent && Material->GetShadingModels().HasShadingModel(MSM_DefaultLit));
		// The rule the material's graph computes, on a phone (1311 pixels across a 90 degree view): how wide a line reads, in pixels.
		auto EffectivePixels = [&](float DistanceCm, float ViewWidthPx)
		{
			const float TruePixels = Radius / (DistanceCm / ViewWidthPx);
			return FMath::Max(TruePixels, MinPixels) * FMath::Clamp(Gain * TruePixels / MinPixels, Floor, Max);
		};
		const float At10m = EffectivePixels(1000.0f, 1311.0f);
		const float At25m = EffectivePixels(2500.0f, 1311.0f);
		TestTrue(FString::Printf(TEXT("On a phone a line reads as well under a pixel: %.2f px of ink at 10 m, %.2f px at 25 m"), At10m, At25m), At10m < 0.5f && At25m < 0.3f && At25m <= At10m);
		TestTrue(FString::Printf(TEXT("and never vanishes: at least %.2f of a pixel however far"), Floor * MinPixels), Floor >= 0.08f && Floor <= 0.25f && EffectivePixels(20000.0f, 1311.0f) >= 0.08f);
		TestTrue(FString::Printf(TEXT("nor is ever solid, even at arm's length (%.2f)"), Max), Max > Floor && Max <= 0.8f);
#if WITH_EDITORONLY_DATA // the material's graph only exists with editor data
		const UMaterial* Base = Material->GetMaterial();
		TestTrue(TEXT("The lines give off no light of their own: nothing to bloom"), Base && !Base->GetEditorOnlyData()->EmissiveColor.IsConnected());
#endif
	}
	const UMaterialInterface* Bridle = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_KiteBridle.M_KiteBridle"));
	TestNotNull(TEXT("The bridle material loads"), Bridle);
	if (Bridle)
	{
		float VertexColour = 1.0f;
		FLinearColor Colour = FLinearColor::White;
		TestTrue(TEXT("The bridle on the kite takes its colour as a parameter, the kite meshes having no vertex colours"),
			Bridle->GetScalarParameterValue(TEXT("VertexColour"), VertexColour) && VertexColour == 0.0f && Bridle->GetVectorParameterValue(TEXT("Colour"), Colour));
		TestTrue(FString::Printf(TEXT("and is opaque grey cord (%s)"), *Colour.ToString()), Bridle->GetBlendMode() == BLEND_Opaque
			&& Colour.GetLuminance() > 0.08f && Colour.GetLuminance() < 0.4f && FMath::Max3(Colour.R, Colour.G, Colour.B) - FMath::Min3(Colour.R, Colour.G, Colour.B) < 0.06f);
	}

	// Quiet: a soft grey, not white, with the steering lines' ends a muted red on the left and blue on the right.
	const FLinearColor Grey = UKiteLinesComponent::GetLineColour(EKiteLine::PowerLeft, 0.0f);
	TestTrue(FString::Printf(TEXT("The lines are a soft grey, well short of white (luminance %.2f)"), Grey.GetLuminance()), Grey.GetLuminance() > 0.2f && Grey.GetLuminance() < 0.45f);
	TestTrue(TEXT("and nearly colourless"), FMath::Max3(Grey.R, Grey.G, Grey.B) - FMath::Min3(Grey.R, Grey.G, Grey.B) < 0.06f);
	const FLinearColor Left = UKiteLinesComponent::GetLineColour(EKiteLine::SteerLeft, 0.0f);
	const FLinearColor Right = UKiteLinesComponent::GetLineColour(EKiteLine::SteerRight, 0.0f);
	TestTrue(TEXT("The left steering line leaves the bar red"), Left.R > 2.0f * Left.G && Left.R > 2.0f * Left.B);
	TestTrue(TEXT("The right steering line leaves the bar blue"), Right.B > 2.0f * Right.R && Right.B > 2.0f * Right.G);
	TestTrue(TEXT("Neither colour is bright enough to glow, and both are muted"), Left.R <= 0.6f && Right.B <= 0.6f && Left.G >= 0.1f && Right.R >= 0.1f);
	TestTrue(TEXT("The colour is a short section by the bar"), UKiteLinesComponent::ColouredLengthCm + UKiteLinesComponent::ColourFadeCm <= 400.0f);
	const float PastTheColour = UKiteLinesComponent::ColouredLengthCm + UKiteLinesComponent::ColourFadeCm;
	TestTrue(TEXT("Up the line both are the same grey as the power lines"),
		UKiteLinesComponent::GetLineColour(EKiteLine::SteerLeft, PastTheColour).Equals(Grey) && UKiteLinesComponent::GetLineColour(EKiteLine::SteerRight, PastTheColour).Equals(Grey));
	if (Section)
	{
		// As drawn: the first ring of the left line is red, the last grey.
		const int32 LastRing = UKiteLinesComponent::NumSegments * UKiteLinesComponent::NumSides;
		TestTrue(TEXT("The mesh carries the colours: red at the bar, grey at the kite"),
			Section->ProcVertexBuffer[0].Color.R > 2 * Section->ProcVertexBuffer[0].Color.B && FMath::Abs(Section->ProcVertexBuffer[LastRing].Color.R - Section->ProcVertexBuffer[LastRing].Color.B) < 16);
	}
	return true;
}

// The owner's report after #151: "the lines still look like they stretch". A scripted ride, a sent jump and
// a kite loop in the air, as the game runs them (the pawn's tick flies the kite and gives the lines their
// ends), measuring every drawn line against its rest length. "LINELEN" in the log is the table.
//
// What it found: the simulation holds the kite's centre at exactly the rig's 2400 cm from the rider's
// origin, but no line had a length of its own: each was drawn as the chord from the bar to its pigtail,
// 2141 to 2317 cm over this script as the bar moved on the rider and the canopy banked. Now each line has
// a rest length and the kite is drawn hanging on them (UKiteComponent::UpdateVisuals).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLinesNeverLongerThanRestLength, "KiteSurf.Gear.LinesNeverLongerThanRestLength", KiteLinesTest::Flags)

bool FKiteSurfLinesNeverLongerThanRestLength::RunTest(const FString& Parameters)
{
	using namespace KiteLinesTest;
	TGuardValue<bool> ScriptExecutionGuard(GAllowActorScriptExecutionInEditor, true);
	struct FRig { float WindKnots; bool bLoop; };
	for (const FRig& Rig : { FRig{ 20.0f, false }, FRig{ 20.0f, true }, FRig{ 35.0f, true } })
	{
		KiteFeel::FFeelRide Ride(Rig.WindKnots);
		TestTrue(TEXT("Ride created"), Ride.IsValid());
		if (!Ride.IsValid())
		{
			return false;
		}
		// The kite makes its lines and its mesh when play begins; the feel rides fly without them.
		Ride.Pawn->DispatchBeginPlay();
		AKiteSurfGameMode::InitializeRide(Ride.Pawn, KiteFeel::KnotsToCmS(12.0f), 1.0f);
		Ride.Pawn->SheetKite(Ride.StartSheet);
		UKiteLinesComponent* Lines = Ride.Kite->GetLines();
		TestNotNull(TEXT("The kite draws its lines"), Lines);
		if (!Lines)
		{
			return false;
		}
		const float RestCm = Ride.Kite->LineLengthCm;
		struct FPhase
		{
			const TCHAR* Name;
			int32 Frames = 0;
			float MinKiteCm = TNumericLimits<float>::Max();
			float MaxKiteCm = 0.0f;
			float MaxDrawnKiteCm = 0.0f;
			float MaxChordCm[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			float MaxDrawnCm[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			float MaxOverRestCm[4] = { -1.e9f, -1.e9f, -1.e9f, -1.e9f };
			float MinDrawnCm[4] = { 1.e9f, 1.e9f, 1.e9f, 1.e9f };
			float MinHangCm = 1.e9f;
			float MaxHangCm = -1.e9f;
			float MaxTautLongestShortCm = 0.0f;
		};
		FPhase Phases[] = { { TEXT("riding") }, { TEXT("airborne") }, { TEXT("landed") } };
		bool bWasAirborne = false;
		bool bLanded = false;
		auto Frame = [&]()
		{
			Ride.Frame();
			Lines->Advance(KiteFeel::FrameSeconds);
			bLanded |= bWasAirborne && !Ride.IsAirborne();
			bWasAirborne = Ride.IsAirborne();
			FPhase& Phase = Phases[Ride.IsAirborne() ? 1 : (bLanded ? 2 : 0)];
			++Phase.Frames;
			const float KiteCm = static_cast<float>(FVector::Dist(Ride.Kite->GetKiteWorldPosition(), Ride.Pawn->GetActorLocation()));
			Phase.MinKiteCm = FMath::Min(Phase.MinKiteCm, KiteCm);
			Phase.MaxKiteCm = FMath::Max(Phase.MaxKiteCm, KiteCm);
			Phase.MaxDrawnKiteCm = FMath::Max(Phase.MaxDrawnKiteCm, Lines->GetInput().KiteDistanceCm);
			Phase.MinHangCm = FMath::Min(Phase.MinHangCm, Ride.Kite->GetLineHangShiftCm());
			Phase.MaxHangCm = FMath::Max(Phase.MaxHangCm, Ride.Kite->GetLineHangShiftCm());
			float LongestOverCm = -1.e9f;
			for (const EKiteLine Line : AllLines)
			{
				LongestOverCm = FMath::Max(LongestOverCm, static_cast<float>(FVector::Dist(Lines->GetLineStart(Line), Lines->GetLineEnd(Line))) - Lines->GetRestLengthCm(Line));
			}
			if (Ride.Kite->AreLinesTaut() && Lines->GetSlackCm() <= 0.0f && Ride.Kite->GetLineHangShiftCm() < UKiteComponent::MaxHangOutCm - 1.0f)
			{
				Phase.MaxTautLongestShortCm = FMath::Max(Phase.MaxTautLongestShortCm, -LongestOverCm);
			}
			for (const EKiteLine Line : AllLines)
			{
				const int32 Index = static_cast<int32>(Line);
				Phase.MinDrawnCm[Index] = FMath::Min(Phase.MinDrawnCm[Index], Lines->GetDrawnLengthCm(Line));
				Phase.MaxChordCm[Index] = FMath::Max(Phase.MaxChordCm[Index], static_cast<float>(FVector::Dist(Lines->GetLineStart(Line), Lines->GetLineEnd(Line))));
				const float DrawnCm = Lines->GetDrawnLengthCm(Line);
				Phase.MaxDrawnCm[Index] = FMath::Max(Phase.MaxDrawnCm[Index], DrawnCm);
				Phase.MaxOverRestCm[Index] = FMath::Max(Phase.MaxOverRestCm[Index], DrawnCm - Lines->GetRestLengthCm(Line));
			}
		};

		const float Side = Ride.RidingSide();
		for (float T = 0.0f; T < 5.0f; T += KiteFeel::FrameSeconds)
		{
			Ride.HoldKiteBetween(Side, 45.0f, 60.0f, 0.5f);
			Frame();
		}
		// The sent jump of KiteSurf.Feel.Trace, with one kite loop begun as the climb runs out.
		Ride.Pawn->SetLoadHeld(true);
		Ride.Pawn->SteerKite(-Side);
		bool bPopped = false;
		bool bLoopStarted = false;
		bool bLoopDone = false;
		float Air = 0.0f;
		for (float T = 0.0f; T < 12.0f; T += KiteFeel::FrameSeconds)
		{
			Frame();
			if (!bPopped && (Ride.IsAirborne() || Ride.Kite->GetClockDeg() * Side <= 10.0f))
			{
				bPopped = true;
				Ride.Pop();
				Ride.Pawn->SheetKite(1.0f);
				Ride.Pawn->SteerKite(0.0f);
			}
			if (bPopped && Rig.bLoop)
			{
				Air += Ride.IsAirborne() ? KiteFeel::FrameSeconds : 0.0f;
				bLoopStarted |= Ride.IsAirborne() && Air >= 0.6f && Ride.Board->Velocity.Z < 200.0f;
				bLoopDone |= FMath::Abs(Ride.Kite->GetTurnDeg()) >= 345.0f || (bLoopStarted && !Ride.IsAirborne());
				Ride.Pawn->SteerKite(bLoopStarted && !bLoopDone ? -Side : 0.0f);
			}
		}

		const FString RigName = FString::Printf(TEXT("%.0f kn%s"), Rig.WindKnots, Rig.bLoop ? TEXT(" with a kite loop") : TEXT(""));
		TestTrue(FString::Printf(TEXT("%s: the script rode, jumped %.1f m and landed"), *RigName, Ride.MaxHeightCm / 100.0f), Phases[0].Frames > 0 && Phases[1].Frames > 30 && Phases[2].Frames > 0);
		for (const FPhase& Phase : Phases)
		{
			UE_LOG(LogKiteSurf, Display, TEXT("LINELEN %s %s (%d frames): rig %.0f cm, rest steer %.1f power %.1f | simulated kite %.1f to %.1f cm from the rider (interpolated up to %.1f), drawn %.1f to %.1f cm along the lines from there | drawn steerL %.1f-%.1f steerR %.1f-%.1f powerL %.1f-%.1f powerR %.1f-%.1f | most over rest %.2f %.2f %.2f %.2f | tight, the longest line is within %.2f cm of its rest length"),
				*RigName, Phase.Name, Phase.Frames, RestCm, Lines->GetRestLengthCm(EKiteLine::SteerLeft), Lines->GetRestLengthCm(EKiteLine::PowerLeft), Phase.MinKiteCm, Phase.MaxKiteCm, Phase.MaxDrawnKiteCm, Phase.MinHangCm, Phase.MaxHangCm,
				Phase.MinDrawnCm[0], Phase.MaxDrawnCm[0], Phase.MinDrawnCm[1], Phase.MaxDrawnCm[1], Phase.MinDrawnCm[2], Phase.MaxDrawnCm[2], Phase.MinDrawnCm[3], Phase.MaxDrawnCm[3],
				Phase.MaxOverRestCm[0], Phase.MaxOverRestCm[1], Phase.MaxOverRestCm[2], Phase.MaxOverRestCm[3], Phase.MaxTautLongestShortCm);
			for (const EKiteLine Line : AllLines)
			{
				const int32 Index = static_cast<int32>(Line);
				TestTrue(FString::Printf(TEXT("%s, %s: the %s is never drawn longer than its rest length of %.0f cm (%.2f cm over at worst)"), *RigName, Phase.Name, LineNames[Index], Lines->GetRestLengthCm(Line), Phase.MaxOverRestCm[Index]),
					Phase.MaxOverRestCm[Index] <= 0.0f);
			}
			// Within the few centimetres the kite counts as full length (SlackDeadbandCm): that much slack is in the rig and is not drawn.
			TestTrue(FString::Printf(TEXT("%s, %s: with the lines tight the kite hangs on them: the longest is within %.2f cm of its rest length"), *RigName, Phase.Name, Phase.MaxTautLongestShortCm),
				Phase.MaxTautLongestShortCm < UKiteLinesComponent::SlackDeadbandCm + 1.0f);
			TestTrue(FString::Printf(TEXT("%s, %s: the kite is drawn within a metre and a half of where it flies (%.0f to %.0f cm along the lines)"), *RigName, Phase.Name, Phase.MinHangCm, Phase.MaxHangCm),
				Phase.MinHangCm > -150.0f && Phase.MaxHangCm <= UKiteComponent::MaxHangOutCm);
		}
		TestFalse(TEXT("Nothing went NaN"), Ride.bNaN);
	}
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
