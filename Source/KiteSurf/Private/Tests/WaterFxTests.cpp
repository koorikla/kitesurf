#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "KiteRiderPawn.h"
#include "BoardMovementComponent.h"
#include "BoardWakeComponent.h"
#include "WaterSplashComponent.h"
#include "WaveFoamComponent.h"
#include "WindStreakComponent.h"
#include "OceanSurfaceComponent.h"
#include "KiteWaterSurface.h"
#include "KiteSurfUnits.h"
#include "WaterFxBudget.h"
#include "WindComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"

#if WITH_DEV_AUTOMATION_TESTS

// The water effects of the graphics epic's stream C (docs/graphics-epic.md): the splash's triggers
// and its scaling with the landing's g, the wake's V, the whitecaps, and the cap on live instances.

namespace WaterFxTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Step = 1.0f / 60.0f;

	/**
	 * A pawn in a throwaway world, begun, so the effect components are bound to the board's events;
	 * GAllowActorScriptExecutionInEditor lets a broadcast reach them (see TrickFeedbackTests.cpp).
	 */
	struct FFixture
	{
		UWorld* World = nullptr;
		AKiteRiderPawn* Pawn = nullptr;
		UBoardMovementComponent* Board = nullptr;
		UBoardWakeComponent* Wake = nullptr;
		UWaterSplashComponent* Splash = nullptr;
		UWaveFoamComponent* WaveFoam = nullptr;
		TGuardValue<bool> ScriptExecutionGuard;

		FFixture()
			: ScriptExecutionGuard(GAllowActorScriptExecutionInEditor, true)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
			if (Pawn)
			{
				Pawn->DispatchBeginPlay();
				Board = Pawn->GetBoardMovement();
				Wake = Pawn->GetWake();
				Splash = Pawn->GetSplash();
				WaveFoam = Pawn->GetWaveFoam();
			}
		}

		~FFixture()
		{
			if (World)
			{
				World->DestroyWorld(false);
			}
		}

		bool IsValid() const { return World && Pawn && Board && Wake && Splash && WaveFoam; }

		/** The board riding at Knots along +X; the effects are stepped by hand, the pawn is not ticked. */
		void Ride(float Knots, float EdgeInput = 0.0f)
		{
			Board->SetBoardState(EBoardState::Planing);
			Board->Velocity = FVector(KiteUnits::KnotsToCmS(Knots), 0.0f, 0.0f);
			Board->SetEdgeInput(EdgeInput);
		}
	};

	template <typename ComponentType>
	void Run(ComponentType* Component, float Seconds)
	{
		for (float Elapsed = 0.0f; Elapsed < Seconds; Elapsed += Step)
		{
			Component->Simulate(Step);
		}
	}

	float LargestRingRadiusCm(const UWaterSplashComponent* Splash)
	{
		float Radius = 0.0f;
		for (const FSplashFoam& Patch : Splash->GetFoam())
		{
			if (Patch.bRing)
			{
				Radius = FMath::Max(Radius, Patch.GetRadiusCm());
			}
		}
		return Radius;
	}
}

// A take-off throws a burst and a landing a splash with a ring of foam; riding along throws neither.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSplashTriggers, "KiteSurf.Splash.TakeoffAndLandingTrigger", WaterFxTest::Flags)

bool FKiteSurfSplashTriggers::RunTest(const FString& Parameters)
{
	WaterFxTest::FFixture F;
	TestTrue(TEXT("The pawn has its water effect components"), F.IsValid());
	if (!F.IsValid())
	{
		return false;
	}
	UWaterSplashComponent* Splash = F.Splash;

	F.Ride(20.0f);
	WaterFxTest::Run(Splash, 2.0f);
	TestEqual(TEXT("Riding along throws no splash"), Splash->GetNumDrops(), 0);
	TestEqual(TEXT("and leaves no splash foam"), Splash->GetFoam().Num(), 0);

	// The board's own events are the trigger: nothing calls the splash directly.
	F.Board->OnBoardTakeoff.Broadcast(false);
	TestEqual(TEXT("A take-off throws a burst"), Splash->GetNumTakeoffBursts(), 1);
	const int32 LiftedDrops = Splash->GetNumDrops();
	TestTrue(FString::Printf(TEXT("with spray off the tail (%d drops)"), LiftedDrops), LiftedDrops >= 5);
	TestEqual(TEXT("and froth where the board left"), Splash->GetFoam().Num(), 1);
	TestEqual(TEXT("A take-off is not a landing"), Splash->GetNumLandingSplashes(), 0);

	WaterFxTest::Run(Splash, 4.0f);
	TestEqual(TEXT("The burst falls back"), Splash->GetNumDrops(), 0);
	TestEqual(TEXT("and its froth fades"), Splash->GetFoam().Num(), 0);

	F.Board->OnBoardTakeoff.Broadcast(true);
	TestTrue(FString::Printf(TEXT("A pop throws more than the kite lifting the rider off (%d against %d drops)"), Splash->GetNumDrops(), LiftedDrops), Splash->GetNumDrops() > LiftedDrops);
	WaterFxTest::Run(Splash, 4.0f);

	F.Board->OnBoardLanding.Broadcast(2.5f);
	TestEqual(TEXT("A landing throws a splash"), Splash->GetNumLandingSplashes(), 1);
	TestTrue(FString::Printf(TEXT("with a crown of spray (%d drops)"), Splash->GetNumDrops()), Splash->GetNumDrops() >= 8);
	int32 Rings = 0;
	for (const FSplashFoam& Patch : Splash->GetFoam())
	{
		Rings += Patch.bRing ? 1 : 0;
	}
	TestEqual(TEXT("and one ring of foam left on the surface"), Rings, 1);

	const float RadiusAtFirst = WaterFxTest::LargestRingRadiusCm(Splash);
	WaterFxTest::Run(Splash, 1.0f);
	const float RadiusLater = WaterFxTest::LargestRingRadiusCm(Splash);
	TestTrue(FString::Printf(TEXT("The ring runs outwards (%.0f cm, then %.0f cm)"), RadiusAtFirst, RadiusLater), RadiusLater > RadiusAtFirst + 50.0f);
	WaterFxTest::Run(Splash, Splash->RingLifetime);
	TestEqual(TEXT("The spray has fallen back"), Splash->GetNumDrops(), 0);
	TestEqual(TEXT("and the ring has faded"), Splash->GetFoam().Num(), 0);

	F.Board->OnBoardCrash.Broadcast(1.0f);
	TestTrue(TEXT("A crash splashes too"), Splash->GetNumDrops() >= 8);
	return true;
}

// The splash grows with the landing's load: more spray and a wider ring for a hard landing than a soft one.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSplashScalesWithG, "KiteSurf.Splash.ScalesWithLandingG", WaterFxTest::Flags)

bool FKiteSurfSplashScalesWithG::RunTest(const FString& Parameters)
{
	WaterFxTest::FFixture F;
	if (!F.IsValid())
	{
		AddError(TEXT("No pawn with water effects"));
		return false;
	}
	UWaterSplashComponent* Splash = F.Splash;

	TestEqual(TEXT("A feather-light landing throws the smallest splash"), Splash->GetIntensityForLandingG(0.5f), Splash->MinIntensity);
	TestEqual(TEXT("A 12 g landing throws the largest and no more"), Splash->GetIntensityForLandingG(12.0f), Splash->MaxIntensity);
	float Previous = 0.0f;
	for (float G = 1.0f; G <= 8.0f; G += 0.5f)
	{
		const float Intensity = Splash->GetIntensityForLandingG(G);
		TestTrue(FString::Printf(TEXT("The splash never shrinks as the landing gets harder (%.1f g)"), G), Intensity >= Previous);
		Previous = Intensity;
	}

	auto Land = [&](float G, int32& OutDrops, float& OutRingCm)
	{
		WaterFxTest::Run(Splash, 6.0f); // clear the water
		F.Board->OnBoardLanding.Broadcast(G);
		OutDrops = Splash->GetNumDrops();
		WaterFxTest::Run(Splash, Splash->RingLifetime * 0.9f);
		OutRingCm = WaterFxTest::LargestRingRadiusCm(Splash);
	};
	int32 SoftDrops = 0;
	int32 HardDrops = 0;
	float SoftRingCm = 0.0f;
	float HardRingCm = 0.0f;
	Land(1.5f, SoftDrops, SoftRingCm);
	const float SoftIntensity = Splash->GetLastLandingIntensity();
	Land(5.5f, HardDrops, HardRingCm);
	TestTrue(FString::Printf(TEXT("A 5.5 g landing is a bigger splash than a 1.5 g one (intensity %.2f against %.2f)"), Splash->GetLastLandingIntensity(), SoftIntensity), Splash->GetLastLandingIntensity() > SoftIntensity * 1.5f);
	TestTrue(FString::Printf(TEXT("with more spray (%d against %d drops)"), HardDrops, SoftDrops), HardDrops >= SoftDrops + 6);
	TestTrue(FString::Printf(TEXT("and a wider ring (%.0f against %.0f cm)"), HardRingCm, SoftRingCm), HardRingCm > SoftRingCm * 1.25f);
	return true;
}

// The wake is a V: two arms that open behind the board, wider at speed and narrower on an edge.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfWakeIsAVee, "KiteSurf.Wake.OpensIntoAVee", WaterFxTest::Flags)

bool FKiteSurfWakeIsAVee::RunTest(const FString& Parameters)
{
	auto SpreadAfter = [this](float Knots, float EdgeInput) -> float
	{
		WaterFxTest::FFixture F;
		if (!F.IsValid())
		{
			AddError(TEXT("No pawn with water effects"));
			return 0.0f;
		}
		F.Ride(Knots, EdgeInput);
		// The pawn stays put: only the wake is stepped, and what matters is how far the arms drift apart.
		WaterFxTest::Run(F.Wake, 3.0f);
		TestTrue(FString::Printf(TEXT("The wake stays inside its pool at %.0f kn (%d of %d)"), Knots, F.Wake->GetNumFoamPatches(), F.Wake->MaxFoamPatches), F.Wake->GetNumFoamPatches() <= F.Wake->MaxFoamPatches);
		return F.Wake->GetWakeSpreadCm();
	};

	const float Flat = SpreadAfter(20.0f, 0.0f);
	const float Edged = SpreadAfter(20.0f, 1.0f);
	const float Slow = SpreadAfter(10.0f, 0.0f);
	const float BoardWidthCm = 42.0f;
	TestTrue(FString::Printf(TEXT("At 20 kn the arms are far wider apart than the board after 3 s (%.0f cm)"), Flat), Flat > 5.0f * BoardWidthCm);
	TestTrue(FString::Printf(TEXT("The wake is thinner on an edge (%.0f cm against %.0f cm)"), Edged, Flat), Edged < Flat * 0.75f && Edged > 0.0f);
	TestTrue(FString::Printf(TEXT("and narrower when slow (%.0f cm at 10 kn against %.0f cm)"), Slow, Flat), Slow < Flat * 0.75f && Slow > 0.0f);

	WaterFxTest::FFixture F;
	if (F.IsValid())
	{
		TestTrue(TEXT("The half angle is the widest with the board flat"), F.Wake->GetWakeHalfAngleDeg(0.0f) > F.Wake->GetWakeHalfAngleDeg(0.5f) && F.Wake->GetWakeHalfAngleDeg(0.5f) > F.Wake->GetWakeHalfAngleDeg(1.0f));
		TestTrue(TEXT("and the same on either edge"), FMath::IsNearlyEqual(F.Wake->GetWakeHalfAngleDeg(-1.0f), F.Wake->GetWakeHalfAngleDeg(1.0f)));
	}
	return true;
}

// Whitecaps: on the crests in a big sea, the odd one in a small sea, none on flat water.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfWaveFoamOnCrests, "KiteSurf.WaveFoam.CrestsCarryFoam", WaterFxTest::Flags)

bool FKiteSurfWaveFoamOnCrests::RunTest(const FString& Parameters)
{
	auto FoamOn = [this](float AmplitudeCm, float Seconds, TArray<FCrestFoam>& OutFoam, float& OutSeaState, float& OutClearCm) -> bool
	{
		WaterFxTest::FFixture F;
		if (!F.IsValid())
		{
			AddError(TEXT("No pawn with water effects"));
			return false;
		}
		// A swell running along +X, so its crests lie along Y.
		F.Board->SetWaterSurface(MakeShared<FKiteWaveWaterSurface>(0.0f, AmplitudeCm, 4000.0f, FVector2D(1.0f, 0.0f)));
		WaterFxTest::Run(F.WaveFoam, Seconds);
		OutFoam = F.WaveFoam->GetFoam();
		OutSeaState = F.WaveFoam->GetSeaState();
		OutClearCm = F.WaveFoam->ClearRadiusCm;
		TestTrue(FString::Printf(TEXT("The whitecaps stay inside their pool (%d of %d)"), OutFoam.Num(), F.WaveFoam->MaxPatches), OutFoam.Num() <= F.WaveFoam->MaxPatches);
		return true;
	};

	TArray<FCrestFoam> Storm;
	TArray<FCrestFoam> Light;
	TArray<FCrestFoam> Lagoon;
	float StormState = 0.0f;
	float LightState = 0.0f;
	float LagoonState = 0.0f;
	float ClearCm = 0.0f;
	if (!FoamOn(250.0f, 8.0f, Storm, StormState, ClearCm) || !FoamOn(35.0f, 8.0f, Light, LightState, ClearCm) || !FoamOn(1.0f, 8.0f, Lagoon, LagoonState, ClearCm))
	{
		return false;
	}

	TestEqual(TEXT("A lagoon has no whitecaps"), Lagoon.Num(), 0);
	TestEqual(TEXT("and reads as a calm sea"), LagoonState, 0.0f);
	TestTrue(FString::Printf(TEXT("A 2.5 m swell reads as a storm (sea state %.2f)"), StormState), StormState > 0.95f);
	TestTrue(FString::Printf(TEXT("and carries foam on its crests (%d whitecaps)"), Storm.Num()), Storm.Num() >= 40);
	TestTrue(FString::Printf(TEXT("A 35 cm chop has the odd whitecap (%d), far fewer than the storm (%d)"), Light.Num(), Storm.Num()), Light.Num() >= 1 && Light.Num() * 3 < Storm.Num());

	int32 OnCrest = 0;
	int32 AlongCrest = 0;
	int32 TooNear = 0;
	for (const FCrestFoam& Patch : Storm)
	{
		// The upper part of the wave: above the mean by a good share of the amplitude.
		OnCrest += Patch.BirthHeightCm > 0.4f * 250.0f ? 1 : 0;
		const float OffCrestDeg = FMath::Abs(FRotator::NormalizeAxis(2.0f * (Patch.YawDeg - 90.0f))) * 0.5f;
		AlongCrest += OffCrestDeg < 25.0f ? 1 : 0;
		TooNear += Patch.Position.Size() < ClearCm - 1.0f ? 1 : 0;
	}
	TestEqual(TEXT("Every whitecap was laid on the upper part of a wave"), OnCrest, Storm.Num());
	TestTrue(FString::Printf(TEXT("They lie along the crests (%d of %d)"), AlongCrest, Storm.Num()), AlongCrest >= Storm.Num() * 9 / 10);
	TestEqual(TEXT("None is laid on top of the rider"), TooNear, 0);
	return true;
}

// docs/graphics-budget.md: at most 400 live effect instances, however hard the effects are driven.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfWaterFxCaps, "KiteSurf.WaterFx.EffectCaps", WaterFxTest::Flags)

bool FKiteSurfWaterFxCaps::RunTest(const FString& Parameters)
{
	WaterFxTest::FFixture F;
	UWindStreakComponent* Streaks = F.Pawn ? F.Pawn->GetWindStreaks() : nullptr;
	if (!F.IsValid() || !Streaks)
	{
		AddError(TEXT("No pawn with water effects"));
		return false;
	}

	const int32 Pools = F.Wake->MaxFoamPatches + F.Wake->MaxSprayDrops + F.Splash->MaxDrops + F.Splash->MaxFoam + F.WaveFoam->MaxPatches + Streaks->StreakCount;
	TestTrue(FString::Printf(TEXT("The pools add up to no more than the budget (%d of %d instances)"), Pools, WaterFxBudget::MaxLiveInstances), Pools <= WaterFxBudget::MaxLiveInstances);

	// The worst case: a storm swell, 45 kn hard on an edge, and a landing or a take-off every few frames.
	F.Board->SetWaterSurface(MakeShared<FKiteWaveWaterSurface>(0.0f, 300.0f, 3000.0f, FVector2D(1.0f, 0.0f)));
	F.Ride(45.0f, 1.0f);
	int32 MostLive = 0;
	for (int32 Frame = 0; Frame < 900; ++Frame)
	{
		if (Frame % 6 == 0)
		{
			F.Board->OnBoardLanding.Broadcast(9.0f);
		}
		if (Frame % 6 == 3)
		{
			F.Board->OnBoardTakeoff.Broadcast(true);
		}
		F.Wake->Simulate(WaterFxTest::Step);
		F.Splash->Simulate(WaterFxTest::Step);
		F.WaveFoam->Simulate(WaterFxTest::Step);
		Streaks->Simulate(WaterFxTest::Step);

		TestTrue(TEXT("Wake foam within its pool"), F.Wake->GetNumFoamPatches() <= F.Wake->MaxFoamPatches);
		TestTrue(TEXT("Rail spray within its pool"), F.Wake->GetNumSprayDrops() <= F.Wake->MaxSprayDrops);
		TestTrue(TEXT("Splash drops within their pool"), F.Splash->GetNumDrops() <= F.Splash->MaxDrops);
		TestTrue(TEXT("Splash foam within its pool"), F.Splash->GetFoam().Num() <= F.Splash->MaxFoam);
		TestTrue(TEXT("Whitecaps within their pool"), F.WaveFoam->GetFoam().Num() <= F.WaveFoam->MaxPatches);
		MostLive = FMath::Max(MostLive, F.Wake->GetNumFoamPatches() + F.Wake->GetNumSprayDrops() + F.Splash->GetNumDrops() + F.Splash->GetFoam().Num() + F.WaveFoam->GetFoam().Num() + Streaks->GetStreaks().Num());
	}
	TestTrue(FString::Printf(TEXT("Never more than the budget live at once (%d of %d)"), MostLive, WaterFxBudget::MaxLiveInstances), MostLive <= WaterFxBudget::MaxLiveInstances);
	TestTrue(FString::Printf(TEXT("and the stress did drive the effects (%d live)"), MostLive), MostLive > 250);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

// The gust patches M_Ocean draws are the wind's own gusts: dark where the wind is up, clear where it is
// at its mean or in a lull, nothing at the square's edge, and carried downwind as time passes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfWaterFxGustField, "KiteSurf.WaterFx.GustFieldFollowsWind", WaterFxTest::Flags)

bool FKiteSurfWaterFxGustField::RunTest(const FString& Parameters)
{
	WaterFxTest::FFixture F;
	UWindComponent* Wind = F.Pawn ? F.Pawn->GetWind() : nullptr;
	if (!F.IsValid() || !Wind)
	{
		AddError(TEXT("No pawn with wind"));
		return false;
	}
	Wind->BaseWind = FVector(KiteUnits::KnotsToCmS(25.0f), 0.0f, 0.0f);
	Wind->GustStrength = 0.3f;

	const int32 Size = 48;
	const float CellCm = 1000.0f;
	const float Time = 40.0f;
	TArray<uint8> Values;
	const FBox2D Square = UWindStreakComponent::FillGustField(Wind, FVector2D(12345.0f, -6789.0f), Time, Size, CellCm, Values);
	TestEqual(TEXT("One value a cell"), Values.Num(), Size * Size);
	TestEqual(TEXT("The square is Size cells across"), static_cast<float>(Square.GetSize().X), Size * CellCm);
	TestTrue(TEXT("The square is snapped to whole cells"), FMath::IsNearlyZero(FMath::Fmod(static_cast<float>(Square.Min.X), CellCm)) && FMath::IsNearlyZero(FMath::Fmod(static_cast<float>(Square.Min.Y), CellCm)));
	TestTrue(TEXT("The rider is in the middle of it"), Square.GetCenter().Equals(FVector2D(12345.0f, -6789.0f), CellCm));

	int32 Dark = 0;
	int32 Clear = 0;
	int32 Wrong = 0;
	int32 Edge = 0;
	for (int32 Row = 0; Row < Size; ++Row)
	{
		for (int32 Column = 0; Column < Size; ++Column)
		{
			const uint8 Value = Values[Row * Size + Column];
			const bool bEdge = Row == 0 || Column == 0 || Row == Size - 1 || Column == Size - 1;
			Edge += (bEdge && Value != 0) ? 1 : 0;
			const bool bInner = FMath::Min(FMath::Min(Row, Size - 1 - Row), FMath::Min(Column, Size - 1 - Column)) >= Size / 6;
			if (!bInner)
			{
				continue;
			}
			const FVector Place(Square.Min.X + (Column + 0.5f) * CellCm, Square.Min.Y + (Row + 0.5f) * CellCm, Wind->ReferenceHeightCm);
			const float Factor = Wind->GetGustFactorAtTime(Place, Time);
			Dark += Value > 60 ? 1 : 0;
			Clear += Value == 0 ? 1 : 0;
			// A lull is never dark; a strong gust always is.
			Wrong += ((Factor <= 1.0f && Value != 0) || (Factor > 1.0f + 0.7f * Wind->GustStrength && Value < 100)) ? 1 : 0;
		}
	}
	TestEqual(TEXT("Nothing at the edge of the square"), Edge, 0);
	TestEqual(TEXT("Dark only in the gusts, and dark in the strong ones"), Wrong, 0);
	TestTrue(FString::Printf(TEXT("Some of the sea is in a gust (%d cells)"), Dark), Dark > 20);
	TestTrue(FString::Printf(TEXT("Most of it is not: patches, not a tint (%d clear)"), Clear), Clear > Dark);

	// Later, the same patches have moved: the field is not frozen.
	TArray<uint8> Later;
	UWindStreakComponent::FillGustField(Wind, FVector2D(12345.0f, -6789.0f), Time + 4.0f, Size, CellCm, Later);
	int32 Changed = 0;
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		Changed += FMath::Abs(static_cast<int32>(Values[Index]) - static_cast<int32>(Later[Index])) > 20 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("The patches travel (%d cells changed in 4 s)"), Changed), Changed > 20);

	// No wind component: a clear sea.
	TArray<uint8> Calm;
	UWindStreakComponent::FillGustField(nullptr, FVector2D::ZeroVector, 0.0f, 8, CellCm, Calm);
	TestFalse(TEXT("No wind, no patches"), Calm.ContainsByPredicate([](uint8 Value) { return Value != 0; }));
	return true;
}

// Guards scripts/editor/make_world_materials.py's ocean: every spot's sea is an instance of M_Ocean (our
// copy of the plugin's water master with the stylised layers), and carries the layers' parameters.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfWaterFxOceanMaterial, "KiteSurf.WaterFx.OceanMaterialLayers", WaterFxTest::Flags)

bool FKiteSurfWaterFxOceanMaterial::RunTest(const FString& Parameters)
{
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Ocean.M_Ocean"));
	TestNotNull(TEXT("M_Ocean loads"), Master);
	for (const TCHAR* Spot : { TEXT("Open"), TEXT("Flat"), TEXT("Storm") })
	{
		for (const TCHAR* Prefix : { TEXT("MI_Ocean"), TEXT("MI_OceanLOD"), TEXT("MI_OceanFar") })
		{
			const FString Path = FString::Printf(TEXT("/Game/Materials/%s_%s.%s_%s"), Prefix, Spot, Prefix, Spot);
			UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *Path);
			if (!TestNotNull(*Path, Material))
			{
				continue;
			}
			TestTrue(FString::Printf(TEXT("%s is an M_Ocean"), *Path), Master && Material->GetBaseMaterial() == Master->GetBaseMaterial());
			float Sparkle = -1.0f;
			float Gust = -1.0f;
			float Shore = -1.0f;
			TestTrue(TEXT("Has SparkleStrength"), Material->GetScalarParameterValue(TEXT("SparkleStrength"), Sparkle) && Sparkle > 0.0f);
			TestTrue(TEXT("Has GustDarkness"), Material->GetScalarParameterValue(TEXT("GustDarkness"), Gust) && Gust > 0.0f && Gust <= 0.6f);
			TestTrue(TEXT("Has ShoreFoam"), Material->GetScalarParameterValue(TEXT("ShoreFoam"), Shore) && Shore > 0.0f);
			UTexture* Field = nullptr;
			TestTrue(TEXT("Has GustField"), Material->GetTextureParameterValue(TEXT("GustField"), Field));
			// Part 3: the foam kept off the board and kite, and the far whitecaps (heaviest in the storm).
			FLinearColor Exclude;
			TestTrue(TEXT("Has FoamExclude"), Material->GetVectorParameterValue(TEXT("FoamExclude"), Exclude));
			TestTrue(TEXT("Has FoamExclude2"), Material->GetVectorParameterValue(TEXT("FoamExclude2"), Exclude));
			float FarFoam = -1.0f;
			float WindFoam = -1.0f;
			TestTrue(TEXT("Has FarFoam"), Material->GetScalarParameterValue(TEXT("FarFoam"), FarFoam) && FarFoam >= 0.0f && FarFoam <= 1.0f);
			TestTrue(TEXT("Has WindFoam"), Material->GetScalarParameterValue(TEXT("WindFoam"), WindFoam));
			if (FCString::Strcmp(Spot, TEXT("Storm")) == 0)
			{
				TestTrue(TEXT("The storm has far whitecaps"), FarFoam >= 0.8f);
			}
		}
	}
	// The shelves of pale sand the shallows are seen over: looks only, small.
	for (const TCHAR* Path : { TEXT("/Game/Meshes/SM_IslandShallows.SM_IslandShallows"), TEXT("/Game/Meshes/SM_SandbarShallows.SM_SandbarShallows") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (TestNotNull(Path, Mesh))
		{
			TestTrue(FString::Printf(TEXT("%s is under the water"), Path), Mesh->GetBounds().Origin.Z + Mesh->GetBounds().BoxExtent.Z < -20.0f);
			TestTrue(FString::Printf(TEXT("%s is cheap"), Path), Mesh->GetNumTriangles(0) <= 1000);
		}
	}
	return true;
}

// The sea's per-frame parameters and the underwater look (UOceanSurfaceComponent).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfWaterFxOceanSurface, "KiteSurf.WaterFx.OceanSurfaceParameters", WaterFxTest::Flags)

bool FKiteSurfWaterFxOceanSurface::RunTest(const FString& Parameters)
{
	// The shoreline foam is kept off the board while it is on the water, and off nothing in the air.
	const FLinearColor OnWater = UOceanSurfaceComponent::MakeFoamExclusion(FVector(100.0f, -200.0f, 20.0f), 0.0f, 260.0f, 250.0f);
	TestEqual(TEXT("Exclusion is centred on the board"), FVector2D(OnWater.R, OnWater.G), FVector2D(100.0f, -200.0f));
	TestEqual(TEXT("Exclusion radius on the water"), OnWater.B, 260.0f);
	const FLinearColor InAir = UOceanSurfaceComponent::MakeFoamExclusion(FVector(0.0f, 0.0f, 900.0f), 0.0f, 260.0f, 250.0f);
	TestEqual(TEXT("No exclusion in the air"), InAir.B, 0.0f);

	// Underwater: nothing above the surface, a fade under it, full past the fade; no step at the waterline.
	TestEqual(TEXT("Above the surface"), UOceanSurfaceComponent::GetUnderwaterWeight(50.0f, 0.0f, 35.0f), 0.0f);
	TestEqual(TEXT("At the surface"), UOceanSurfaceComponent::GetUnderwaterWeight(0.0f, 0.0f, 35.0f), 0.0f);
	const float Half = UOceanSurfaceComponent::GetUnderwaterWeight(-17.5f, 0.0f, 35.0f);
	TestTrue(TEXT("Half way through the fade"), FMath::IsNearlyEqual(Half, 0.5f, 0.01f));
	TestEqual(TEXT("Deep under"), UOceanSurfaceComponent::GetUnderwaterWeight(-200.0f, 0.0f, 35.0f), 1.0f);

	// Far whitecaps grow with the wind: none in light air, full in a gale.
	const UOceanSurfaceComponent* Ocean = GetDefault<UOceanSurfaceComponent>();
	TestEqual(TEXT("No far foam at 10 kn"), Ocean->GetWindFoamForWind(10.0f), 0.0f);
	TestTrue(TEXT("Some at 30 kn"), Ocean->GetWindFoamForWind(30.0f) > 0.3f && Ocean->GetWindFoamForWind(30.0f) < 1.0f);
	TestEqual(TEXT("Full at 45 kn"), Ocean->GetWindFoamForWind(45.0f), 1.0f);
	TestTrue(TEXT("Grows with the wind"), Ocean->GetWindFoamForWind(25.0f) < Ocean->GetWindFoamForWind(35.0f));

	// The underwater post process material exists and is a post process.
	const UMaterialInterface* Underwater = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Underwater.M_Underwater"));
	if (TestNotNull(TEXT("M_Underwater loads"), Underwater))
	{
		TestTrue(TEXT("M_Underwater is a post process"), Underwater->GetMaterial()->MaterialDomain == MD_PostProcess);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
