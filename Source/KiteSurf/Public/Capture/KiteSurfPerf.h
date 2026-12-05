#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * Performance capture and a stress load, for measuring the graphics budget (docs/graphics-budget.md).
 * Works in the editor's -game runs and in game builds, the iPhone's included: nothing here is editor-only.
 *
 *   kitesurf.PerfCapture <name> [frames] [warm-up frames]   records frames, then writes
 *       Saved/Perf/<name>.csv (one summary row) and Saved/Perf/<name>_frames.csv (a row a frame)
 *   kitesurf.Stress <copies> [spacing m]                     draws extra riders with kite, board and bar
 *       round the player's rider; 0 removes them
 *
 * A device has no console at hand, so the command line does the same: -KiteSurfPerf=<name> captures once
 * the ride has started (after -KiteSurfPerfDelay=<frames>, 300 by default, for -KiteSurfPerfFrames=<n>,
 * 600), -KiteSurfStress=<copies> adds the load first, and -KiteSurfPerfExit quits when the file is written.
 *
 * It reads the engine's timers and counters; it changes nothing in the simulation.
 */
namespace KiteSurfPerf
{
	/** One frame as the engine timed it. */
	struct FPerfFrame
	{
		/** Wall-clock time from the previous frame's tick to this one (ms). */
		float FrameMs = 0.0f;
		/** Game thread, render thread ("draw"), RHI thread and GPU time of the last finished frame (ms). */
		float GameMs = 0.0f;
		float DrawMs = 0.0f;
		float RhiMs = 0.0f;
		float GpuMs = 0.0f;
		/**
		 * Draw calls and primitives (triangles) the RHI counted, over every pass: shadows and depth count.
		 * A renderer that draws through GPU-built indirect calls (the desktop one) cannot count their
		 * triangles, so there this reads far too low; the phone's renderer draws directly and counts them.
		 */
		int32 DrawCalls = 0;
		int32 Triangles = 0;
	};

	/**
	 * What is in view, counted from the scene and not from the RHI: every mesh component drawn in the last
	 * few frames, at the LOD its size on screen selects, once (no shadow or depth passes). This is what the
	 * budget's "triangles in view" and "mesh draw calls in view" mean, and it reads the same on every renderer.
	 * The water surface and the HUD are not mesh components and are not in it.
	 */
	struct FSceneCount
	{
		/** Triangles of the visible static, instanced and skinned meshes (instances counted each). */
		int32 Triangles = 0;
		/** Their mesh sections: one draw call each in a single pass, instanced meshes one per section. */
		int32 MeshDrawCalls = 0;
		/** Visible mesh components. */
		int32 Meshes = 0;
	};

	/** What a capture comes to. Times are means unless named otherwise. */
	struct FSummary
	{
		int32 Frames = 0;
		float FrameMs = 0.0f;
		float FrameMsP95 = 0.0f;
		float FrameMsMax = 0.0f;
		float GameMs = 0.0f;
		float DrawMs = 0.0f;
		float RhiMs = 0.0f;
		float GpuMs = 0.0f;
		float GpuMsP95 = 0.0f;
		float DrawCalls = 0.0f;
		int32 DrawCallsMax = 0;
		float Triangles = 0.0f;
		int32 TrianglesMax = 0;
		/** The scene's own count (FSceneCount), mean and most over the samples taken. */
		float SceneTriangles = 0.0f;
		int32 SceneTrianglesMax = 0;
		float SceneMeshDrawCalls = 0.0f;
		int32 SceneMeshDrawCallsMax = 0;
		float SceneMeshes = 0.0f;
	};

	/** Where and how the capture ran: the columns in front of the numbers. */
	struct FContext
	{
		FString Name;
		FString Map;
		FString Platform;
		int32 Width = 0;
		int32 Height = 0;
		int32 StressCopies = 0;
	};

	KITESURF_API FSummary Summarise(const TArray<FPerfFrame>& Frames, const TArray<FSceneCount>& Scene = TArray<FSceneCount>());

	/** The LOD a static mesh draws at when its bounds cover ScreenSize of the view, from the mesh's LOD screen sizes (first is LOD 0's). */
	KITESURF_API int32 LodForScreenSize(TConstArrayView<float> LodScreenSizes, float ScreenSize, int32 MinLod = 0);

	/** Counts the meshes in World drawn within the last RecentSeconds, as seen from ViewOrigin with ProjectionMatrix. */
	KITESURF_API FSceneCount CountScene(const UWorld* World, const FVector& ViewOrigin, const FMatrix& ProjectionMatrix, float RecentSeconds = 0.15f);

	/** The header line of the summary CSV, and a row under it. */
	KITESURF_API FString SummaryCsvHeader();
	KITESURF_API FString SummaryCsvRow(const FContext& Context, const FSummary& Summary);
	/** The per-frame CSV, header included. */
	KITESURF_API FString FramesCsv(const TArray<FPerfFrame>& Frames);

	/** Saved/Perf, where the captures are written. */
	KITESURF_API FString OutputDir();

	/** What one stress copy is made of. */
	struct FStressCopyCost
	{
		int32 Components = 0;
		int32 Triangles = 0;
	};

	/**
	 * Spawns an actor with Copies riders (skinned, in the bind pose), each with a kite overhead, a board and
	 * a bar, in rings round Centre, SpacingCm apart. No collision, no tick. Null if Copies is 0 or a mesh is
	 * missing. OutCost, if given, is what one copy adds (LOD 0 triangles).
	 */
	KITESURF_API AActor* SpawnStressLoad(UWorld* World, const FVector& Centre, int32 Copies, float SpacingCm = 600.0f, FStressCopyCost* OutCost = nullptr);

	/** Registers the console commands and reads the command line. Called by the game module. */
	void Startup();
	void Shutdown();
}
