#include "Capture/KiteSurfPerf.h"
#include "KiteSurf.h"
#include "KiteGear.h"
#include "KiteRiderPawn.h"
#include "RiderCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "SceneManagement.h"
#include "StaticMeshResources.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/UObjectIterator.h"

namespace KiteSurfPerf
{
	namespace
	{
		float Percentile95(TArray<float> Values)
		{
			if (Values.Num() == 0)
			{
				return 0.0f;
			}
			Values.Sort();
			return Values[FMath::Clamp(FMath::CeilToInt(0.95f * Values.Num()) - 1, 0, Values.Num() - 1)];
		}
	}

	int32 LodForScreenSize(TConstArrayView<float> LodScreenSizes, float ScreenSize, int32 MinLod)
	{
		// As the engine picks it (ComputeStaticMeshLOD): the last LOD whose screen size is still above the mesh's.
		for (int32 Lod = LodScreenSizes.Num() - 1; Lod > MinLod; --Lod)
		{
			if (LodScreenSizes[Lod] > ScreenSize)
			{
				return Lod;
			}
		}
		return FMath::Clamp(MinLod, 0, FMath::Max(LodScreenSizes.Num() - 1, 0));
	}

	FSceneCount CountScene(const UWorld* World, const FVector& ViewOrigin, const FMatrix& ProjectionMatrix, float RecentSeconds)
	{
		FSceneCount Count;
		if (!World)
		{
			return Count;
		}
		for (TObjectIterator<UMeshComponent> It; It; ++It)
		{
			const UMeshComponent* Component = *It;
			if (Component->GetWorld() != World || !Component->IsRegistered() || !Component->WasRecentlyRendered(RecentSeconds))
			{
				continue;
			}
			if (const UStaticMeshComponent* StaticComponent = Cast<UStaticMeshComponent>(Component))
			{
				const UStaticMesh* Mesh = StaticComponent->GetStaticMesh();
				const FStaticMeshRenderData* RenderData = Mesh ? Mesh->GetRenderData() : nullptr;
				if (!RenderData || RenderData->LODResources.Num() == 0)
				{
					continue;
				}
				TArray<float, TInlineAllocator<8>> ScreenSizes;
				for (int32 Lod = 0; Lod < RenderData->LODResources.Num(); ++Lod)
				{
					ScreenSizes.Add(RenderData->ScreenSize[Lod].GetValue());
				}
				const FBoxSphereBounds& Bounds = StaticComponent->Bounds;
				const float ScreenSize = ComputeBoundsScreenSize(Bounds.Origin, static_cast<float>(Bounds.SphereRadius), ViewOrigin, ProjectionMatrix);
				// An instanced mesh picks a LOD per instance; the component's bounds give the coarsest of them, so
				// its LOD 0 is counted: an upper bound, and the instanced meshes here (wake, spray, streaks) have one LOD.
				const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(StaticComponent);
				const int32 Lod = Instanced ? 0 : LodForScreenSize(ScreenSizes, ScreenSize, FMath::Max(StaticComponent->MinLOD, 0));
				const int32 Instances = Instanced ? Instanced->GetInstanceCount() : 1;
				if (Instances == 0)
				{
					continue;
				}
				const FStaticMeshLODResources& Resources = RenderData->LODResources[Lod];
				Count.Triangles += Resources.GetNumTriangles() * Instances;
				Count.MeshDrawCalls += Resources.Sections.Num();
				++Count.Meshes;
			}
			else if (const USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(Component))
			{
				const USkinnedAsset* Asset = Skinned->GetSkinnedAsset();
				const FSkeletalMeshRenderData* RenderData = Asset ? Asset->GetResourceForRendering() : nullptr;
				if (!RenderData || RenderData->LODRenderData.Num() == 0)
				{
					continue;
				}
				const int32 Lod = FMath::Clamp(Skinned->GetPredictedLODLevel(), 0, RenderData->LODRenderData.Num() - 1);
				Count.Triangles += RenderData->LODRenderData[Lod].GetTotalFaces();
				Count.MeshDrawCalls += RenderData->LODRenderData[Lod].RenderSections.Num();
				++Count.Meshes;
			}
		}
		return Count;
	}

	FSummary Summarise(const TArray<FPerfFrame>& Frames, const TArray<FSceneCount>& Scene)
	{
		FSummary Summary;
		Summary.Frames = Frames.Num();
		if (Scene.Num() > 0)
		{
			double Triangles = 0.0, Calls = 0.0, Meshes = 0.0;
			for (const FSceneCount& S : Scene)
			{
				Triangles += S.Triangles;
				Calls += S.MeshDrawCalls;
				Meshes += S.Meshes;
				Summary.SceneTrianglesMax = FMath::Max(Summary.SceneTrianglesMax, S.Triangles);
				Summary.SceneMeshDrawCallsMax = FMath::Max(Summary.SceneMeshDrawCallsMax, S.MeshDrawCalls);
			}
			Summary.SceneTriangles = static_cast<float>(Triangles / Scene.Num());
			Summary.SceneMeshDrawCalls = static_cast<float>(Calls / Scene.Num());
			Summary.SceneMeshes = static_cast<float>(Meshes / Scene.Num());
		}
		if (Frames.Num() == 0)
		{
			return Summary;
		}
		TArray<float> FrameTimes;
		TArray<float> GpuTimes;
		double Frame = 0.0, Game = 0.0, Draw = 0.0, Rhi = 0.0, Gpu = 0.0, Calls = 0.0, Triangles = 0.0;
		for (const FPerfFrame& F : Frames)
		{
			Frame += F.FrameMs;
			Game += F.GameMs;
			Draw += F.DrawMs;
			Rhi += F.RhiMs;
			Gpu += F.GpuMs;
			Calls += F.DrawCalls;
			Triangles += F.Triangles;
			FrameTimes.Add(F.FrameMs);
			GpuTimes.Add(F.GpuMs);
			Summary.FrameMsMax = FMath::Max(Summary.FrameMsMax, F.FrameMs);
			Summary.DrawCallsMax = FMath::Max(Summary.DrawCallsMax, F.DrawCalls);
			Summary.TrianglesMax = FMath::Max(Summary.TrianglesMax, F.Triangles);
		}
		const double Count = Frames.Num();
		Summary.FrameMs = static_cast<float>(Frame / Count);
		Summary.GameMs = static_cast<float>(Game / Count);
		Summary.DrawMs = static_cast<float>(Draw / Count);
		Summary.RhiMs = static_cast<float>(Rhi / Count);
		Summary.GpuMs = static_cast<float>(Gpu / Count);
		Summary.DrawCalls = static_cast<float>(Calls / Count);
		Summary.Triangles = static_cast<float>(Triangles / Count);
		Summary.FrameMsP95 = Percentile95(MoveTemp(FrameTimes));
		Summary.GpuMsP95 = Percentile95(MoveTemp(GpuTimes));
		return Summary;
	}

	FString SummaryCsvHeader()
	{
		return TEXT("name,map,platform,width,height,stress_copies,frames,frame_ms,frame_ms_p95,frame_ms_max,game_ms,draw_ms,rhi_ms,gpu_ms,gpu_ms_p95,rhi_draw_calls,rhi_draw_calls_max,rhi_triangles,rhi_triangles_max,scene_triangles,scene_triangles_max,scene_mesh_draw_calls,scene_mesh_draw_calls_max,scene_meshes");
	}

	FString SummaryCsvRow(const FContext& Context, const FSummary& S)
	{
		return FString::Printf(TEXT("%s,%s,%s,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f,%d,%.0f,%d,%.0f,%d,%.1f,%d,%.1f"),
			*Context.Name, *Context.Map, *Context.Platform, Context.Width, Context.Height, Context.StressCopies, S.Frames,
			S.FrameMs, S.FrameMsP95, S.FrameMsMax, S.GameMs, S.DrawMs, S.RhiMs, S.GpuMs, S.GpuMsP95,
			S.DrawCalls, S.DrawCallsMax, S.Triangles, S.TrianglesMax,
			S.SceneTriangles, S.SceneTrianglesMax, S.SceneMeshDrawCalls, S.SceneMeshDrawCallsMax, S.SceneMeshes);
	}

	FString FramesCsv(const TArray<FPerfFrame>& Frames)
	{
		FString Csv = TEXT("frame,frame_ms,game_ms,draw_ms,rhi_ms,gpu_ms,rhi_draw_calls,rhi_triangles\n");
		for (int32 Index = 0; Index < Frames.Num(); ++Index)
		{
			const FPerfFrame& F = Frames[Index];
			Csv += FString::Printf(TEXT("%d,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d\n"), Index, F.FrameMs, F.GameMs, F.DrawMs, F.RhiMs, F.GpuMs, F.DrawCalls, F.Triangles);
		}
		return Csv;
	}

	FString OutputDir()
	{
		return FPaths::ProjectSavedDir() / TEXT("Perf");
	}

	AActor* SpawnStressLoad(UWorld* World, const FVector& Centre, int32 Copies, float SpacingCm, FStressCopyCost* OutCost)
	{
		if (!World || Copies <= 0)
		{
			return nullptr;
		}
		UStaticMesh* Board = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_KiteBoard"));
		UStaticMesh* Bar = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_ControlBar"));
		TArray<USkeletalMesh*> Riders;
		for (int32 Index = 0; Index < static_cast<int32>(ERiderCharacter::Count); ++Index)
		{
			if (USkeletalMesh* Rider = LoadObject<USkeletalMesh>(nullptr, RiderCharacter::GetSkeletalMeshPath(static_cast<ERiderCharacter>(Index))))
			{
				Riders.Add(Rider);
			}
		}
		TArray<UStaticMesh*> Kites;
		for (int32 Index = 0; Index < static_cast<int32>(EKiteModel::Count); ++Index)
		{
			if (UStaticMesh* Kite = LoadObject<UStaticMesh>(nullptr, KiteGear::GetMeshPath(static_cast<EKiteModel>(Index))))
			{
				Kites.Add(Kite);
			}
		}
		if (!Board || !Bar || Riders.Num() == 0 || Kites.Num() == 0)
		{
			UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.Stress: a rider, kite, board or bar mesh is missing"));
			return nullptr;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Load = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Centre), Params);
		if (!Load)
		{
			return nullptr;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Load, TEXT("StressRoot"));
		Load->SetRootComponent(Root);
		Root->SetMobility(EComponentMobility::Movable);
		Root->RegisterComponent();
		Root->SetWorldLocation(Centre);
		Load->SetActorEnableCollision(false);
		Load->Tags.Add(TEXT("KiteSurfStress"));

		auto Prepare = [Root](UPrimitiveComponent* Component, const FVector& Offset, const FRotator& Rotation)
		{
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetGenerateOverlapEvents(false);
			Component->SetCanEverAffectNavigation(false);
			Component->PrimaryComponentTick.bCanEverTick = false;
			Component->SetupAttachment(Root);
			Component->SetRelativeLocationAndRotation(Offset, Rotation);
			Component->RegisterComponent();
		};

		// Rings round the centre, the first copy 1 spacing out: ring r holds 6 r copies, about a spacing apart.
		int32 Placed = 0;
		for (int32 Ring = 1; Placed < Copies; ++Ring)
		{
			const int32 InRing = 6 * Ring;
			for (int32 Slot = 0; Slot < InRing && Placed < Copies; ++Slot, ++Placed)
			{
				const float Angle = 2.0f * UE_PI * (static_cast<float>(Slot) + 0.5f * static_cast<float>(Ring % 2)) / static_cast<float>(InRing);
				const FVector Offset(FMath::Cos(Angle) * SpacingCm * Ring, FMath::Sin(Angle) * SpacingCm * Ring, 0.0f);
				const FRotator Facing(0.0f, FMath::RadiansToDegrees(Angle) + 90.0f, 0.0f);

				UStaticMeshComponent* BoardCopy = NewObject<UStaticMeshComponent>(Load);
				BoardCopy->SetStaticMesh(Board);
				Prepare(BoardCopy, Offset, Facing);

				USkeletalMeshComponent* RiderCopy = NewObject<USkeletalMeshComponent>(Load);
				RiderCopy->SetSkeletalMesh(Riders[Placed % Riders.Num()]);
				Prepare(RiderCopy, Offset + FVector(0.0f, 0.0f, 3.0f), Facing);

				UStaticMeshComponent* BarCopy = NewObject<UStaticMeshComponent>(Load);
				BarCopy->SetStaticMesh(Bar);
				Prepare(BarCopy, Offset + FVector(0.0f, 0.0f, 140.0f) + Facing.RotateVector(FVector(60.0f, 0.0f, 0.0f)), Facing);

				// The kites fly low (12 m, not the 24 m of the lines) so the chase camera keeps them in view.
				UStaticMeshComponent* KiteCopy = NewObject<UStaticMeshComponent>(Load);
				KiteCopy->SetStaticMesh(Kites[Placed % Kites.Num()]);
				Prepare(KiteCopy, Offset + FVector(0.0f, 0.0f, 1200.0f) + Facing.RotateVector(FVector(400.0f, 0.0f, 0.0f)), FRotator(-50.0f, Facing.Yaw, 0.0f));
			}
		}

		if (OutCost)
		{
			OutCost->Components = 4;
			const FSkeletalMeshRenderData* RiderData = Riders[0]->GetResourceForRendering();
			const int32 RiderTriangles = RiderData && RiderData->LODRenderData.Num() > 0 ? RiderData->LODRenderData[0].GetTotalFaces() : 0;
			OutCost->Triangles = Board->GetNumTriangles(0) + Bar->GetNumTriangles(0) + Kites[0]->GetNumTriangles(0) + RiderTriangles;
		}
		return Load;
	}

	namespace
	{
		UWorld* FindGameWorld()
		{
			if (GEngine)
			{
				for (const FWorldContext& Context : GEngine->GetWorldContexts())
				{
					if (Context.World() && Context.World()->IsGameWorld())
					{
						return Context.World();
					}
				}
			}
			return nullptr;
		}

		AKiteRiderPawn* FindPlayerRider()
		{
			for (TObjectIterator<AKiteRiderPawn> It; It; ++It)
			{
				if (It->GetWorld() && It->GetWorld()->IsGameWorld() && It->IsPlayerControlled())
				{
					return *It;
				}
			}
			return nullptr;
		}

		/** The running capture, the stress load and the command line's plan. One of each. */
		struct FState
		{
			FTSTicker::FDelegateHandle CaptureHandle;
			FString CaptureName;
			TArray<FPerfFrame> Frames;
			TArray<FSceneCount> Scene;
			int32 WarmupLeft = 0;
			int32 FramesWanted = 0;
			double LastSeconds = 0.0;
			bool bExitWhenDone = false;

			TWeakObjectPtr<AActor> StressLoad;
			int32 StressCopies = 0;
			FTSTicker::FDelegateHandle StressFollowHandle;

			FTSTicker::FDelegateHandle AutoHandle;
		};
		FState State;

		void RemoveStress()
		{
			if (State.StressFollowHandle.IsValid())
			{
				FTSTicker::GetCoreTicker().RemoveTicker(State.StressFollowHandle);
				State.StressFollowHandle.Reset();
			}
			if (AActor* Load = State.StressLoad.Get())
			{
				Load->Destroy();
			}
			State.StressLoad.Reset();
			State.StressCopies = 0;
		}

		void ApplyStress(int32 Copies, float SpacingCm)
		{
			RemoveStress();
			if (Copies <= 0)
			{
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.Stress: off"));
				return;
			}
			UWorld* World = FindGameWorld();
			const AKiteRiderPawn* Rider = FindPlayerRider();
			if (!World || !Rider)
			{
				UE_LOG(LogKiteSurf, Warning, TEXT("kitesurf.Stress: no rider to put the copies round"));
				return;
			}
			FStressCopyCost Cost;
			AActor* Load = SpawnStressLoad(World, Rider->GetActorLocation(), Copies, SpacingCm, &Cost);
			if (!Load)
			{
				return;
			}
			State.StressLoad = Load;
			State.StressCopies = Copies;
			// The load rides along with the player, so it stays in view for the whole capture. It follows by
			// position only: it is not attached to the pawn, and nothing in the simulation knows about it.
			State.StressFollowHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
			{
				AActor* Following = State.StressLoad.Get();
				const AKiteRiderPawn* Player = FindPlayerRider();
				if (!Following)
				{
					return false;
				}
				if (Player && Player->GetWorld() == Following->GetWorld())
				{
					const FVector Location = Player->GetActorLocation();
					Following->SetActorLocation(FVector(Location.X, Location.Y, Following->GetActorLocation().Z));
				}
				return true;
			}));
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.Stress: %d copies (%d components and %d triangles each at LOD 0: %d triangles in all), %.1f m apart"),
				Copies, Cost.Components, Cost.Triangles, Copies * Cost.Triangles, SpacingCm / 100.0f);
		}

		void FinishCapture()
		{
			const UWorld* World = FindGameWorld();
			FContext Context;
			Context.Name = State.CaptureName;
			Context.Map = World ? World->GetMapName() : FString(TEXT("none"));
			Context.Platform = FPlatformProperties::IniPlatformName();
			Context.StressCopies = State.StressLoad.IsValid() ? State.StressCopies : 0;
			if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
			{
				const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
				Context.Width = Size.X;
				Context.Height = Size.Y;
			}
			const FSummary Summary = Summarise(State.Frames, State.Scene);
			const FString Dir = OutputDir();
			IFileManager::Get().MakeDirectory(*Dir, true);
			const FString SummaryPath = Dir / (State.CaptureName + TEXT(".csv"));
			const FString FramesPath = Dir / (State.CaptureName + TEXT("_frames.csv"));
			const bool bWrote = FFileHelper::SaveStringToFile(SummaryCsvHeader() + TEXT("\n") + SummaryCsvRow(Context, Summary) + TEXT("\n"), *SummaryPath)
				&& FFileHelper::SaveStringToFile(FramesCsv(State.Frames), *FramesPath);
			// The absolute path is logged because a device keeps Saved inside the app's container.
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.PerfCapture %s: %s %s"), *State.CaptureName, bWrote ? TEXT("wrote") : TEXT("could NOT write"),
				*IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*SummaryPath));
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.PerfCapture %s: %s %dx%d, %d frames: frame %.2f ms (p95 %.2f, max %.2f), game %.2f, draw %.2f, rhi %.2f, gpu %.2f (p95 %.2f); RHI draw calls %.0f (max %d), RHI triangles %.0f (max %d); in view %.0f triangles (max %d) in %.0f mesh draw calls (max %d) of %.0f meshes; stress %d"),
				*State.CaptureName, *Context.Map, Context.Width, Context.Height, Summary.Frames, Summary.FrameMs, Summary.FrameMsP95, Summary.FrameMsMax,
				Summary.GameMs, Summary.DrawMs, Summary.RhiMs, Summary.GpuMs, Summary.GpuMsP95, Summary.DrawCalls, Summary.DrawCallsMax, Summary.Triangles, Summary.TrianglesMax,
				Summary.SceneTriangles, Summary.SceneTrianglesMax, Summary.SceneMeshDrawCalls, Summary.SceneMeshDrawCallsMax, Summary.SceneMeshes,
				Context.StressCopies);
			State.Frames.Reset();
			State.Scene.Reset();
			if (State.bExitWhenDone)
			{
				UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.PerfCapture complete. Requesting exit."));
				FPlatformMisc::RequestExit(false);
			}
		}

		void SampleScene()
		{
			const UWorld* World = FindGameWorld();
			const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
			if (!Controller || !Controller->PlayerCameraManager || !GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
			{
				return;
			}
			const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
			if (Size.X <= 0 || Size.Y <= 0)
			{
				return;
			}
			const float HalfFov = FMath::DegreesToRadians(Controller->PlayerCameraManager->GetFOVAngle()) * 0.5f;
			const FMatrix Projection = FReversedZPerspectiveMatrix(HalfFov, static_cast<float>(Size.X), static_cast<float>(Size.Y), 10.0f);
			State.Scene.Add(CountScene(World, Controller->PlayerCameraManager->GetCameraLocation(), Projection));
		}

		bool TickCapture(float)
		{
			const double Now = FPlatformTime::Seconds();
			const float FrameMs = static_cast<float>((Now - State.LastSeconds) * 1000.0);
			State.LastSeconds = Now;
			if (State.WarmupLeft > 0)
			{
				--State.WarmupLeft;
				return true;
			}
			FPerfFrame Frame;
			Frame.FrameMs = FrameMs;
			Frame.GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
			Frame.DrawMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
			Frame.RhiMs = FPlatformTime::ToMilliseconds(GRHIThreadTime);
			Frame.GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
			Frame.DrawCalls = GNumDrawCallsRHI[0];
			Frame.Triangles = GNumPrimitivesDrawnRHI[0];
			// The scene count walks every mesh component, so it is taken every 30th frame, after that frame's
			// times were read: its own cost lands in the next frame's game time, one frame in 30.
			if (State.Frames.Num() % 30 == 0)
			{
				SampleScene();
			}
			State.Frames.Add(Frame);
			if (State.Frames.Num() >= State.FramesWanted)
			{
				State.CaptureHandle.Reset();
				FinishCapture();
				return false;
			}
			return true;
		}

		void StartCapture(const FString& Name, int32 Frames, int32 Warmup, bool bExitWhenDone)
		{
			if (State.CaptureHandle.IsValid())
			{
				FTSTicker::GetCoreTicker().RemoveTicker(State.CaptureHandle);
			}
			State.CaptureName = FPaths::MakeValidFileName(Name);
			State.FramesWanted = FMath::Max(Frames, 1);
			State.WarmupLeft = FMath::Max(Warmup, 1);   // at least one, so the first frame time has a start
			State.Frames.Reset(State.FramesWanted);
			State.Scene.Reset();
			State.LastSeconds = FPlatformTime::Seconds();
			State.bExitWhenDone = bExitWhenDone;
			State.CaptureHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickCapture));
			UE_LOG(LogKiteSurf, Display, TEXT("kitesurf.PerfCapture %s: %d frames after %d of warm-up"), *State.CaptureName, State.FramesWanted, State.WarmupLeft);
		}

		/** -KiteSurfPerf=<name> and -KiteSurfStress=<copies>: the same as the commands, for a device with no console. */
		void ReadCommandLine()
		{
			FString Name;
			int32 Copies = 0;
			const bool bCapture = FParse::Value(FCommandLine::Get(), TEXT("KiteSurfPerf="), Name) && !Name.IsEmpty();
			FParse::Value(FCommandLine::Get(), TEXT("KiteSurfStress="), Copies);
			if (!bCapture && Copies <= 0)
			{
				return;
			}
			int32 Delay = 300;
			int32 Frames = 600;
			FParse::Value(FCommandLine::Get(), TEXT("KiteSurfPerfDelay="), Delay);
			FParse::Value(FCommandLine::Get(), TEXT("KiteSurfPerfFrames="), Frames);
			const bool bExit = FParse::Param(FCommandLine::Get(), TEXT("KiteSurfPerfExit"));
			// Counted from the frame the player's rider exists, so the menu and the level load do not eat the delay.
			TSharedRef<int32> RideFrames = MakeShared<int32>(0);
			State.AutoHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float)
			{
				if (!FindPlayerRider())
				{
					return true;
				}
				const int32 Frame = ++(*RideFrames);
				if (Frame == 30 && Copies > 0)
				{
					ApplyStress(Copies, 600.0f);
				}
				if (Frame >= FMath::Max(Delay, 31))
				{
					if (bCapture)
					{
						StartCapture(Name, Frames, 30, bExit);
					}
					State.AutoHandle.Reset();
					return false;
				}
				return true;
			}));
			UE_LOG(LogKiteSurf, Display, TEXT("Command line: perf capture '%s' (%d frames, %d after the ride starts), stress %d"), *Name, Frames, Delay, Copies);
		}
	}

	void Startup()
	{
		IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("kitesurf.PerfCapture"),
			TEXT("Records frame, game, draw, RHI and GPU time, draw calls and triangles, then writes Saved/Perf/<Name>.csv (summary) and <Name>_frames.csv. Usage: kitesurf.PerfCapture <Name> [Frames=300] [WarmupFrames=60]"),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				const FString Name = Args.IsValidIndex(0) ? Args[0] : FString(TEXT("perf"));
				const int32 Frames = Args.IsValidIndex(1) ? FCString::Atoi(*Args[1]) : 300;
				const int32 Warmup = Args.IsValidIndex(2) ? FCString::Atoi(*Args[2]) : 60;
				StartCapture(Name, Frames, Warmup, false);
			}),
			ECVF_Default);
		IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("kitesurf.Stress"),
			TEXT("Draws N extra riders, each with a kite, board and bar, round the player's rider, to find where the frame time breaks; 0 removes them. Usage: kitesurf.Stress <Copies> [SpacingMetres=6]"),
			FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
			{
				const int32 Copies = Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 0;
				const float SpacingM = Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 6.0f;
				ApplyStress(Copies, FMath::Max(SpacingM, 1.0f) * 100.0f);
			}),
			ECVF_Default);
		ReadCommandLine();
	}

	void Shutdown()
	{
		IConsoleManager::Get().UnregisterConsoleObject(TEXT("kitesurf.PerfCapture"));
		IConsoleManager::Get().UnregisterConsoleObject(TEXT("kitesurf.Stress"));
		for (FTSTicker::FDelegateHandle* Handle : { &State.CaptureHandle, &State.StressFollowHandle, &State.AutoHandle })
		{
			if (Handle->IsValid())
			{
				FTSTicker::GetCoreTicker().RemoveTicker(*Handle);
				Handle->Reset();
			}
		}
	}
}
