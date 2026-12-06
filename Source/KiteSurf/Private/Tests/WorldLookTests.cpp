#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Misc/PackageName.h"
#include "Materials/MaterialInterface.h"
#include "KiteSurfSpot.h"
#include "WaterBodyComponent.h"
#include "WaterBodyOceanActor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	template <typename ActorType>
	TArray<ActorType*> LevelActorsOf(const UWorld* World)
	{
		TArray<ActorType*> Found;
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (ActorType* Typed = Cast<ActorType>(Actor))
			{
				Found.Add(Typed);
			}
		}
		return Found;
	}
}

// Guards the output of scripts/editor/world_props.py, import_spot_assets.py and make_world_materials.py.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAssetsWorldProps, "KiteSurf.Assets.WorldProps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfAssetsWorldProps::RunTest(const FString& Parameters)
{
	struct FExpectedProp { const TCHAR* Path; float MinSizeCm; float MaxSizeCm; };
	const FExpectedProp Props[] =
	{
		// The island and sandbar are their sand ellipsoids (4000 x 3000 and 6000 x 800 cm, as in
		// KiteSurfSpot.cpp), plus the coral just off the island's beach.
		{ TEXT("/Game/Meshes/SM_Island.SM_Island"), 3900.0f, 5000.0f },
		{ TEXT("/Game/Meshes/SM_Sandbar.SM_Sandbar"), 5900.0f, 6300.0f },
		{ TEXT("/Game/Meshes/SM_Shark.SM_Shark"), 350.0f, 600.0f },
		{ TEXT("/Game/Meshes/SM_Dolphin.SM_Dolphin"), 280.0f, 500.0f },
		{ TEXT("/Game/Meshes/SM_Seagull.SM_Seagull"), 100.0f, 200.0f },
		{ TEXT("/Game/Meshes/SM_Rock.SM_Rock"), 150.0f, 800.0f },
		{ TEXT("/Game/Meshes/SM_Coral.SM_Coral"), 100.0f, 400.0f },
		{ TEXT("/Game/Meshes/SM_Boat.SM_Boat"), 600.0f, 1000.0f },
		{ TEXT("/Game/Meshes/SM_SprayPuff.SM_SprayPuff"), 99.0f, 101.0f },
	};
	for (const FExpectedProp& Prop : Props)
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Prop.Path);
		TestNotNull(FString::Printf(TEXT("%s loads"), Prop.Path), Mesh);
		if (!Mesh)
		{
			continue;
		}
		// The iPhone has no Nanite and would draw a Nanite mesh's coarse fallback: the props are
		// modest meshes drawn as they are, so their smooth shapes survive on every platform.
#if WITH_EDITORONLY_DATA // IsNaniteEnabled() only exists with editor data; game builds (iOS) have no Nanite settings
		TestFalse(FString::Printf(TEXT("%s is not a Nanite mesh"), Prop.Path), Mesh->IsNaniteEnabled());
#endif
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			TestTrue(FString::Printf(TEXT("%s slot %s uses a project material"), Prop.Path, *Slot.MaterialSlotName.ToString()),
				Slot.MaterialInterface && Slot.MaterialInterface->GetPathName().StartsWith(TEXT("/Game/Materials/")));
		}
		const float LargestCm = static_cast<float>(Mesh->GetBounds().BoxExtent.GetMax()) * 2.0f;
		TestTrue(FString::Printf(TEXT("%s is %.0f to %.0f cm across (%.0f)"), Prop.Path, Prop.MinSizeCm, Prop.MaxSizeCm, LargestCm),
			LargestCm >= Prop.MinSizeCm && LargestCm <= Prop.MaxSizeCm);
	}

	// The wake can have hundreds of spray puffs at once: each must stay cheap.
	if (const UStaticMesh* Puff = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_SprayPuff.SM_SprayPuff")))
	{
		TestTrue(FString::Printf(TEXT("A spray puff has under 200 triangles (%d)"), Puff->GetNumTriangles(0)), Puff->GetNumTriangles(0) < 200);
	}
	for (const TCHAR* Path : { TEXT("/Game/Materials/M_WaterFoam.M_WaterFoam"), TEXT("/Game/Materials/M_WaterSpray.M_WaterSpray"), TEXT("/Game/Materials/M_WindStreak.M_WindStreak") })
	{
		TestNotNull(FString::Printf(TEXT("%s loads"), Path), LoadObject<UMaterialInterface>(nullptr, Path));
	}
	// The unlit mesh clouds were retired for the engine's volumetric clouds; their assets are gone.
	for (const TCHAR* Package : { TEXT("/Game/Meshes/SM_Cloud0"), TEXT("/Game/Meshes/SM_Cloud1"), TEXT("/Game/Meshes/SM_Cloud2"), TEXT("/Game/Materials/M_Cloud") })
	{
		TestFalse(FString::Printf(TEXT("%s is gone"), Package), FPackageName::DoesPackageExist(Package));
	}
	return true;
}

// Guards the levels' look (scripts/editor/world_look.py): one volumetric cloud layer wearing the
// spot's tuned cloud material, a colour grade, one sun, and each spot's ocean.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfLevelWorldLook, "KiteSurf.Level.WorldLook", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfLevelWorldLook::RunTest(const FString& Parameters)
{
	struct FExpectedLevel { const TCHAR* Path; const TCHAR* OceanMaterial; const TCHAR* CloudMaterial; };
	const FExpectedLevel Levels[] =
	{
		{ TEXT("/Game/Maps/L_OpenWater.L_OpenWater"), TEXT("MI_Ocean_Open"), TEXT("MI_VolumetricCloud_Open") },
		{ TEXT("/Game/Maps/L_FlatWater.L_FlatWater"), TEXT("MI_Ocean_Flat"), TEXT("MI_VolumetricCloud_Flat") },
		{ TEXT("/Game/Maps/L_StormWater.L_StormWater"), TEXT("MI_Ocean_Storm"), TEXT("MI_VolumetricCloud_Storm") },
		{ TEXT("/Game/Maps/L_MainMenu.L_MainMenu"), nullptr, TEXT("MI_VolumetricCloud_Open") },
	};
	for (const FExpectedLevel& Expected : Levels)
	{
		const UWorld* World = LoadObject<UWorld>(nullptr, Expected.Path);
		TestNotNull(FString::Printf(TEXT("%s loads"), Expected.Path), World);
		if (!World || !World->PersistentLevel)
		{
			continue;
		}

		const TArray<AVolumetricCloud*> Clouds = LevelActorsOf<AVolumetricCloud>(World);
		TestEqual(FString::Printf(TEXT("%s has one volumetric cloud layer"), Expected.Path), Clouds.Num(), 1);
		if (Clouds.Num() > 0)
		{
			const UVolumetricCloudComponent* Cloud = Clouds[0]->FindComponentByClass<UVolumetricCloudComponent>();
			const UMaterialInterface* CloudMaterial = Cloud ? Cloud->GetMaterial() : nullptr;
			TestTrue(FString::Printf(TEXT("%s's clouds wear %s (%s)"), Expected.Path, Expected.CloudMaterial, CloudMaterial ? *CloudMaterial->GetName() : TEXT("none")),
				CloudMaterial && CloudMaterial->GetName() == Expected.CloudMaterial);
		}
		TestEqual(FString::Printf(TEXT("%s has a sky atmosphere"), Expected.Path), LevelActorsOf<ASkyAtmosphere>(World).Num(), 1);

		int32 MeshClouds = 0;
		for (const AStaticMeshActor* Actor : LevelActorsOf<AStaticMeshActor>(World))
		{
			const UStaticMesh* Mesh = Actor->GetStaticMeshComponent() ? Actor->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
			MeshClouds += Mesh && Mesh->GetName().StartsWith(TEXT("SM_Cloud")) ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s has no mesh clouds left"), Expected.Path), MeshClouds, 0);

		TestEqual(FString::Printf(TEXT("%s has one sun"), Expected.Path), LevelActorsOf<ADirectionalLight>(World).Num(), 1);
		bool bGraded = false;
		for (const APostProcessVolume* Volume : LevelActorsOf<APostProcessVolume>(World))
		{
			bGraded |= Volume->bUnbound && Volume->Settings.bOverride_ColorSaturation;
		}
		TestTrue(FString::Printf(TEXT("%s has an unbound colour grade"), Expected.Path), bGraded);

		if (Expected.OceanMaterial)
		{
			const TArray<AWaterBodyOcean*> Oceans = LevelActorsOf<AWaterBodyOcean>(World);
			const UWaterBodyComponent* Body = Oceans.Num() > 0 ? Oceans[0]->GetWaterBodyComponent() : nullptr;
			const UMaterialInterface* Material = Body ? Body->GetWaterMaterial() : nullptr;
			TestTrue(FString::Printf(TEXT("%s's ocean wears %s (%s)"), Expected.Path, Expected.OceanMaterial, Material ? *Material->GetName() : TEXT("none")),
				Material && Material->GetName() == Expected.OceanMaterial);
		}
	}
	return true;
}

// The gulls, the boat and the dolphins move but never touch the ride.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfSpotAmbientLife, "KiteSurf.Spot.AmbientLife", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfSpotAmbientLife::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	TestNotNull(TEXT("World created"), World);
	if (!World)
	{
		return false;
	}
	AKiteSurfSpot* Spot = World->SpawnActor<AKiteSurfSpot>();
	TestNotNull(TEXT("Spot spawned"), Spot);
	if (!Spot)
	{
		World->DestroyWorld(false);
		return false;
	}

	Spot->Setup(nullptr, FVector::ZeroVector, FVector::ForwardVector, false, false, false);
	int32 Dolphins = 0;
	for (const FSpotAmbient& Thing : Spot->GetAmbientLife())
	{
		Dolphins += Thing.Kind == ESpotAmbientKind::Dolphin ? 1 : 0;
	}
	TestEqual(TEXT("Open water has only the dolphins"), Spot->GetAmbientLife().Num(), Dolphins);
	TestTrue(TEXT("and there are some"), Dolphins >= 2);

	Spot->Setup(nullptr, FVector::ZeroVector, FVector::ForwardVector, true, true, true);
	int32 Islands = 0;
	for (const FSpotObstacle& Obstacle : Spot->GetObstacles())
	{
		Islands += Obstacle.Type == ESpotObstacleType::Island ? 1 : 0;
	}
	int32 Gulls = 0;
	int32 Boats = 0;
	for (const FSpotAmbient& Thing : Spot->GetAmbientLife())
	{
		Gulls += Thing.Kind == ESpotAmbientKind::Seagull ? 1 : 0;
		Boats += Thing.Kind == ESpotAmbientKind::Boat ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("Gulls wheel over every island (%d gulls, %d islands)"), Gulls, Islands), Islands > 0 && Gulls >= 2 * Islands);
	TestEqual(TEXT("One boat lies at anchor"), Boats, 1);

	const TArray<FSpotObstacle> ObstaclesBefore = Spot->GetObstacles();
	const TArray<FSpotShark> SharksBefore = Spot->GetSharks();
	const TArray<FSpotAmbient> Start = Spot->GetAmbientLife();
	float HighestDolphinCm = -1000.0f;
	float LowestDolphinCm = 1000.0f;
	float LowestGullCm = 100000.0f;
	bool bGullsMove = false;
	const float Step = 1.0f / 60.0f;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		Spot->StepAmbientLife(Step);
		for (int32 Index = 0; Index < Spot->GetAmbientLife().Num(); ++Index)
		{
			const FVector Location = Spot->GetAmbientTransform(Index).GetLocation();
			TestFalse(TEXT("No ambient transform is NaN"), Location.ContainsNaN());
			switch (Spot->GetAmbientLife()[Index].Kind)
			{
			case ESpotAmbientKind::Dolphin:
				HighestDolphinCm = FMath::Max(HighestDolphinCm, static_cast<float>(Location.Z));
				LowestDolphinCm = FMath::Min(LowestDolphinCm, static_cast<float>(Location.Z));
				break;
			case ESpotAmbientKind::Seagull:
				LowestGullCm = FMath::Min(LowestGullCm, static_cast<float>(Location.Z));
				bGullsMove |= !FMath::IsNearlyEqual(Spot->GetAmbientLife()[Index].AngleDeg, Start[Index].AngleDeg, 1.0f);
				break;
			case ESpotAmbientKind::Boat:
				TestTrue(TEXT("The boat is moored in open water, not on the sand"), Spot->GetSandHeightCm(Location) <= 0.0f);
				TestTrue(TEXT("The boat floats on the water (flat here)"), FMath::Abs(Location.Z) < 1.0f);
				break;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("The dolphins leap clear of the water (%.0f cm)"), HighestDolphinCm), HighestDolphinCm > 100.0f);
	TestTrue(FString::Printf(TEXT("and swim under it between leaps (%.0f cm)"), LowestDolphinCm), LowestDolphinCm < -50.0f);
	TestTrue(FString::Printf(TEXT("The gulls fly well above the water (%.0f cm)"), LowestGullCm), LowestGullCm > 1000.0f);
	TestTrue(TEXT("The gulls wheel round"), bGullsMove);

	// None of it is part of the ride: the sand and the sharks are where they were.
	TestEqual(TEXT("Ambient life leaves the sand alone"), Spot->GetObstacles().Num(), ObstaclesBefore.Num());
	for (int32 Index = 0; Index < SharksBefore.Num() && Index < Spot->GetSharks().Num(); ++Index)
	{
		TestTrue(TEXT("and the sharks"), Spot->GetSharks()[Index].Position.Equals(SharksBefore[Index].Position));
	}
	TestTrue(TEXT("and nothing happened to a rider"), Spot->GetLastEvent().IsEmpty());

	World->DestroyWorld(false);
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
