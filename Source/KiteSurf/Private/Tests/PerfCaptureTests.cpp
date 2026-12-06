#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Capture/KiteSurfPerf.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

#if WITH_DEV_AUTOMATION_TESTS

// The performance capture's arithmetic and file format, and the stress load (docs/graphics-budget.md).
// The timers themselves need a renderer and are checked in a -game run, not here.

namespace PerfCaptureTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfPerfSummaryAndCsv, "KiteSurf.Perf.SummaryAndCsv", PerfCaptureTest::Flags)

bool FKiteSurfPerfSummaryAndCsv::RunTest(const FString& Parameters)
{
	using namespace KiteSurfPerf;

	const FSummary Empty = Summarise({});
	TestEqual(TEXT("No frames: a summary of zero frames"), Empty.Frames, 0);
	TestEqual(TEXT("No frames: zero frame time, not a division by zero"), Empty.FrameMs, 0.0f);

	// 100 frames of 1..100 ms, with the other columns in step.
	TArray<FPerfFrame> Frames;
	for (int32 Index = 1; Index <= 100; ++Index)
	{
		FPerfFrame Frame;
		Frame.FrameMs = static_cast<float>(Index);
		Frame.GameMs = 2.0f;
		Frame.DrawMs = 3.0f;
		Frame.RhiMs = 1.0f;
		Frame.GpuMs = static_cast<float>(Index) * 0.5f;
		Frame.DrawCalls = 100 + Index;
		Frame.Triangles = 1000 * Index;
		Frames.Add(Frame);
	}
	TArray<FSceneCount> Scene;
	for (int32 Index = 1; Index <= 4; ++Index)
	{
		FSceneCount Count;
		Count.Triangles = 10000 * Index;
		Count.MeshDrawCalls = 10 * Index;
		Count.Meshes = 5 * Index;
		Scene.Add(Count);
	}
	const FSummary Summary = Summarise(Frames, Scene);
	TestNearlyEqual(TEXT("Mean triangles in view"), Summary.SceneTriangles, 25000.0f, 1.0f);
	TestEqual(TEXT("Most triangles in view"), Summary.SceneTrianglesMax, 40000);
	TestNearlyEqual(TEXT("Mean mesh draw calls in view"), Summary.SceneMeshDrawCalls, 25.0f, 1e-3f);
	TestEqual(TEXT("Most mesh draw calls in view"), Summary.SceneMeshDrawCallsMax, 40);
	TestNearlyEqual(TEXT("Mean meshes in view"), Summary.SceneMeshes, 12.5f, 1e-3f);
	TestEqual(TEXT("No scene samples: zero, not a division by zero"), Summarise(Frames).SceneTriangles, 0.0f);

	// The LOD a mesh draws at for its size on screen: the board's screen sizes 1, 0.18, 0.05.
	const float BoardLods[] = { 1.0f, 0.18f, 0.05f };
	TestEqual(TEXT("Filling a third of the view: LOD 0"), LodForScreenSize(BoardLods, 0.33f), 0);
	TestEqual(TEXT("A tenth of the view: LOD 1"), LodForScreenSize(BoardLods, 0.1f), 1);
	TestEqual(TEXT("A fiftieth of the view: LOD 2"), LodForScreenSize(BoardLods, 0.02f), 2);
	TestEqual(TEXT("A mesh held at LOD 1 or coarser, up close: LOD 1"), LodForScreenSize(BoardLods, 0.5f, 1), 1);
	const float OneLod[] = { 1.0f };
	TestEqual(TEXT("A mesh with one LOD: LOD 0 at any size"), LodForScreenSize(OneLod, 0.001f), 0);
	TestEqual(TEXT("Frames counted"), Summary.Frames, 100);
	TestNearlyEqual(TEXT("Mean frame time (ms)"), Summary.FrameMs, 50.5f, 1e-3f);
	TestNearlyEqual(TEXT("95th percentile frame time (ms): 95 of 100 frames are at or under it"), Summary.FrameMsP95, 95.0f, 1e-3f);
	TestNearlyEqual(TEXT("Longest frame (ms)"), Summary.FrameMsMax, 100.0f, 1e-3f);
	TestNearlyEqual(TEXT("Mean game thread time (ms)"), Summary.GameMs, 2.0f, 1e-4f);
	TestNearlyEqual(TEXT("Mean render thread time (ms)"), Summary.DrawMs, 3.0f, 1e-4f);
	TestNearlyEqual(TEXT("Mean RHI thread time (ms)"), Summary.RhiMs, 1.0f, 1e-4f);
	TestNearlyEqual(TEXT("Mean GPU time (ms)"), Summary.GpuMs, 25.25f, 1e-3f);
	TestNearlyEqual(TEXT("95th percentile GPU time (ms)"), Summary.GpuMsP95, 47.5f, 1e-3f);
	TestNearlyEqual(TEXT("Mean draw calls"), Summary.DrawCalls, 150.5f, 1e-2f);
	TestEqual(TEXT("Most draw calls in a frame"), Summary.DrawCallsMax, 200);
	TestNearlyEqual(TEXT("Mean triangles"), Summary.Triangles, 50500.0f, 1.0f);
	TestEqual(TEXT("Most triangles in a frame"), Summary.TrianglesMax, 100000);

	// The summary row has a value under every header column, so a spreadsheet or awk can read it.
	FContext Context;
	Context.Name = TEXT("baseline_L_OpenWater_phone");
	Context.Map = TEXT("L_OpenWater");
	Context.Platform = TEXT("Linux");
	Context.Width = 1311;
	Context.Height = 603;
	Context.StressCopies = 20;
	TArray<FString> Header;
	SummaryCsvHeader().ParseIntoArray(Header, TEXT(","), false);
	TArray<FString> Row;
	SummaryCsvRow(Context, Summary).ParseIntoArray(Row, TEXT(","), false);
	TestEqual(TEXT("The row has as many fields as the header"), Row.Num(), Header.Num());
	auto Field = [&](const TCHAR* Column) { const int32 Index = Header.IndexOfByKey(FString(Column)); return Row.IsValidIndex(Index) ? Row[Index] : FString(); };
	TestEqual(TEXT("name"), Field(TEXT("name")), FString(TEXT("baseline_L_OpenWater_phone")));
	TestEqual(TEXT("map"), Field(TEXT("map")), FString(TEXT("L_OpenWater")));
	TestEqual(TEXT("width"), Field(TEXT("width")), FString(TEXT("1311")));
	TestEqual(TEXT("stress_copies"), Field(TEXT("stress_copies")), FString(TEXT("20")));
	TestEqual(TEXT("frame_ms"), Field(TEXT("frame_ms")), FString(TEXT("50.500")));
	TestEqual(TEXT("gpu_ms"), Field(TEXT("gpu_ms")), FString(TEXT("25.250")));
	TestEqual(TEXT("rhi_draw_calls_max"), Field(TEXT("rhi_draw_calls_max")), FString(TEXT("200")));
	TestEqual(TEXT("rhi_triangles_max"), Field(TEXT("rhi_triangles_max")), FString(TEXT("100000")));
	TestEqual(TEXT("scene_triangles"), Field(TEXT("scene_triangles")), FString(TEXT("25000")));
	TestEqual(TEXT("scene_mesh_draw_calls_max"), Field(TEXT("scene_mesh_draw_calls_max")), FString(TEXT("40")));

	TArray<FString> Lines;
	FramesCsv(Frames).ParseIntoArrayLines(Lines);
	TestEqual(TEXT("The per-frame file has a header and a line a frame"), Lines.Num(), 101);
	TestEqual(TEXT("Its first frame"), Lines.IsValidIndex(1) ? Lines[1] : FString(), FString(TEXT("0,1.000,2.000,3.000,1.000,0.500,101,1000")));
	TestTrue(TEXT("Captures go to Saved/Perf"), OutputDir().EndsWith(TEXT("Saved/Perf")));
	return true;
}

// kitesurf.Stress: N riders, each with a kite, board and bar, that draw but do not collide or tick.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfPerfStressLoad, "KiteSurf.Perf.StressLoad", PerfCaptureTest::Flags)

bool FKiteSurfPerfStressLoad::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("A world to spawn in"), World))
	{
		return false;
	}
	TestNull(TEXT("No copies: nothing spawned"), KiteSurfPerf::SpawnStressLoad(World, FVector::ZeroVector, 0));

	const FVector Centre(1000.0f, -2000.0f, 50.0f);
	constexpr int32 Copies = 25;
	KiteSurfPerf::FStressCopyCost Cost;
	AActor* Load = KiteSurfPerf::SpawnStressLoad(World, Centre, Copies, 600.0f, &Cost);
	if (TestNotNull(TEXT("25 copies spawn"), Load))
	{
		TArray<USkeletalMeshComponent*> Riders;
		Load->GetComponents(Riders);
		TArray<UStaticMeshComponent*> Gear;
		Load->GetComponents(Gear);
		TestEqual(TEXT("A skinned rider per copy"), Riders.Num(), Copies);
		TestEqual(TEXT("A kite, a board and a bar per copy"), Gear.Num(), 3 * Copies);
		TestEqual(TEXT("Four components a copy"), Cost.Components, 4);
		TestTrue(FString::Printf(TEXT("A copy is a rider's worth of triangles (%d)"), Cost.Triangles), Cost.Triangles > 5000);
		TestTrue(TEXT("The load does not tick"), !Load->PrimaryActorTick.bCanEverTick || !Load->IsActorTickEnabled());

		TArray<UPrimitiveComponent*> Primitives;
		Load->GetComponents(Primitives);
		bool bAnyCollides = false;
		bool bAnyMissingMesh = false;
		float NearestCm = TNumericLimits<float>::Max();
		float FurthestCm = 0.0f;
		for (const UPrimitiveComponent* Primitive : Primitives)
		{
			bAnyCollides |= Primitive->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
		}
		for (const USkeletalMeshComponent* Rider : Riders)
		{
			bAnyMissingMesh |= Rider->GetSkeletalMeshAsset() == nullptr;
			const float Distance = FVector::Dist2D(Rider->GetComponentLocation(), Centre);
			NearestCm = FMath::Min(NearestCm, Distance);
			FurthestCm = FMath::Max(FurthestCm, Distance);
		}
		for (const UStaticMeshComponent* Part : Gear)
		{
			bAnyMissingMesh |= Part->GetStaticMesh() == nullptr;
		}
		TestFalse(TEXT("Nothing in the load collides, so the ride cannot touch it"), bAnyCollides);
		TestFalse(TEXT("Every copy has its meshes"), bAnyMissingMesh);
		// Rings of 6, 12 and 18 hold 36: 25 copies fill two rings and start the third.
		TestTrue(FString::Printf(TEXT("The copies ring the centre, clear of the player's rider (%.0f..%.0f cm out)"), NearestCm, FurthestCm),
			NearestCm > 590.0f && FurthestCm < 1810.0f);
	}
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
