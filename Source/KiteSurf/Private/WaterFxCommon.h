#pragma once

#include "CoreMinimal.h"
#include "BoardMovementComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/DirectionalLightComponent.h"
#include "UObject/UObjectIterator.h"

/** What the water effect components share: their instanced pools and how foam lies on the swell. */
namespace WaterFx
{
	/** Basic shape meshes and SM_SprayPuff are 100 cm across. */
	inline constexpr float MeshSizeCm = 100.0f;
	/** Foam sits just above the surface so it does not z-fight with the water. */
	inline constexpr float FoamLiftCm = 4.0f;

	/** M_WaterFoam's per-instance data: opacity, how far the foam has broken up (0..1), and the hole in its middle (0 a patch, towards 1 a thin ring). */
	inline constexpr int32 FoamCustomFloats = 3;
	/** M_WaterSpray's: opacity. */
	inline constexpr int32 SprayCustomFloats = 1;

	inline const TCHAR* FoamMaterialPath = TEXT("/Game/Materials/M_WaterFoam");
	inline const TCHAR* SprayMaterialPath = TEXT("/Game/Materials/M_WaterSpray");
	inline const TCHAR* PlaneMeshPath = TEXT("/Engine/BasicShapes/Plane");

	/** kitesurf.WaterFx 0 hides every water effect and stops their simulation: for measuring what they cost. */
	bool IsEnabled();

	inline void SetPoolVisible(UInstancedStaticMeshComponent* Pool, bool bVisible)
	{
		if (Pool && Pool->IsVisible() != bVisible)
		{
			Pool->SetVisibility(bVisible);
		}
	}

	inline FTransform HiddenTransform()
	{
		return FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	}

	/** SM_SprayPuff is a smooth ball of about 100 triangles (scripts/editor/world_props.py); the engine's sphere, the fallback, has thousands. */
	inline const TCHAR* SprayMeshPath()
	{
		return LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_SprayPuff")) ? TEXT("/Game/Meshes/SM_SprayPuff") : TEXT("/Engine/BasicShapes/Sphere");
	}

	/**
	 * How bright the unlit foam and spray should be in this world: what a white, matte, level surface
	 * would show under the world's sun and sky, so foam sits in the picture at midday and in a storm
	 * alike. Negative when the world has no sun (a test world): keep the material's own value.
	 */
	inline float FoamBrightness(const UWorld* World)
	{
		float Brightest = -1.0f;
		for (TObjectIterator<UDirectionalLightComponent> It; It; ++It)
		{
			if (It->GetWorld() != World || !It->IsVisible())
			{
				continue;
			}
			const float SinElevation = FMath::Max(-It->GetForwardVector().Z, 0.0f);
			Brightest = FMath::Max(Brightest, FMath::Clamp(0.9f * It->Intensity * SinElevation / UE_PI + 0.3f, 0.45f, 2.6f));
		}
		return Brightest;
	}

	/**
	 * A pool of Count hidden instances owned by Owner but not attached to it: the effect stays where
	 * it was laid down, in world space. Null when the mesh is missing or there is nothing to make.
	 */
	inline UInstancedStaticMeshComponent* CreatePool(AActor* Owner, const TCHAR* Name, const TCHAR* MeshPath, const TCHAR* MaterialPath, int32 Count, int32 NumCustomFloats)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
		if (!Owner || !Mesh || Count <= 0)
		{
			return nullptr;
		}
		UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Owner, Name);
		Instances->SetStaticMesh(Mesh);
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, MaterialPath))
		{
			const float Brightness = FoamBrightness(Owner->GetWorld());
			if (Brightness > 0.0f)
			{
				UMaterialInstanceDynamic* Lit = UMaterialInstanceDynamic::Create(Material, Instances);
				Lit->SetScalarParameterValue(TEXT("Brightness"), Brightness);
				Material = Lit;
			}
			Instances->SetMaterial(0, Material);
		}
		Instances->SetMobility(EComponentMobility::Movable);
		Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Instances->SetCastShadow(false);
		Instances->SetNumCustomDataFloats(NumCustomFloats);
		Instances->RegisterComponent();

		TArray<FTransform> Hidden;
		Hidden.Init(HiddenTransform(), Count);
		Instances->AddInstances(Hidden, false, true);
		return Instances;
	}

	/**
	 * Where a patch of foam lies: on the water at Position, tilted to the swell, LengthCm along
	 * YawDeg and WidthCm across. Flat at Z = 0 without a board to ask about the water.
	 */
	inline FTransform FoamTransform(const UBoardMovementComponent* Board, const FVector2D& Position, float YawDeg, float LengthCm, float WidthCm)
	{
		float WaterHeight = 0.0f;
		FVector WaterNormal = FVector::UpVector;
		if (Board)
		{
			Board->SampleWaterSurface(FVector(Position, 0.0f), WaterHeight, WaterNormal);
		}
		const FVector Along = FRotator(0.0f, YawDeg, 0.0f).Vector();
		const FQuat Rotation = FRotationMatrix::MakeFromZX(WaterNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Along).ToQuat();
		return FTransform(Rotation, FVector(Position, WaterHeight + FoamLiftCm), FVector(LengthCm / MeshSizeCm, WidthCm / MeshSizeCm, 1.0f));
	}

	/** A puff of spray: a soft ball stretched along the way it flies. */
	inline FTransform PuffTransform(const FVector& Position, const FVector& Velocity, float SizeCm, float StretchPerCmS = 0.0015f, float MaxStretch = 2.6f, float MinStretch = 1.0f)
	{
		const float Stretch = FMath::Clamp(1.0f + Velocity.Size() * StretchPerCmS, MinStretch, MaxStretch);
		const FQuat Rotation = Velocity.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromX(Velocity).ToQuat();
		return FTransform(Rotation, Position, FVector(SizeCm * Stretch, SizeCm, SizeCm) / MeshSizeCm);
	}
}
