#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS

// The game ships on iPhone, whose renderer has no Nanite. A Nanite mesh draws there as its coarse fallback
// (a few hundred triangles of a few thousand), so it looks blocky. Every mesh the scripts in scripts/editor
// generate under /Game is therefore a plain mesh, cheap enough to draw in full on a phone.

namespace MobileMeshTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	// The limits are ceilings per asset at LOD 0, provisional until measured on an iPhone
	// (docs/graphics-budget.md). The frame is budgeted as a whole (draw calls, triangles in view, ms per
	// category); these only stop one asset from eating it.

	/** Triangles in any one mesh's LOD 0 that has no entry below: a hero prop. */
	constexpr int32 MaxTrianglesPerMesh = 30000;

	/** The kites, which have no entry of their own below: every /Game/Meshes/SM_Kite* but the board. */
	constexpr int32 MaxKiteTriangles = 25000;

	/** Limits for the meshes that are on screen all the time or many times over. */
	struct FBudget
	{
		const TCHAR* Path;
		int32 MaxTriangles;
	};
	const FBudget Budgets[] = {
		{ TEXT("/Game/Meshes/SM_KiteBoard"), 25000 },
		{ TEXT("/Game/Meshes/SM_ControlBar"), 6000 },
		{ TEXT("/Game/Meshes/SM_ChickenLoop"), 6000 },
		{ TEXT("/Game/Meshes/SM_RiderSanta"), 40000 },
		{ TEXT("/Game/Meshes/SM_RiderWetsuit"), 40000 },
		{ TEXT("/Game/Meshes/SM_RiderRobot"), 40000 },
		{ TEXT("/Game/Meshes/SM_Island"), 10000 },
		{ TEXT("/Game/Meshes/SM_Sandbar"), 3000 },
		{ TEXT("/Game/Meshes/SM_Shark"), 2000 },
		{ TEXT("/Game/Meshes/SM_PreviewBackdrop"), 16 },
	};

	/**
	 * Props that are seen from far away and must carry LODs: the mesh, how many LODs at least, and the
	 * most triangles its last LOD may keep, as a share of LOD 0.
	 */
	struct FLodRule
	{
		const TCHAR* Path;
		int32 MinLods;
		float MaxLastLodShare;
	};
	const FLodRule LodRules[] = {
		{ TEXT("/Game/Meshes/SM_Island"), 3, 0.25f },
		{ TEXT("/Game/Meshes/SM_Sandbar"), 3, 0.25f },
		{ TEXT("/Game/Meshes/SM_Boat"), 3, 0.25f },
		{ TEXT("/Game/Meshes/SM_KiteBoard"), 3, 0.25f },
	};

	/** Meshes the game loads by path; the scan must find them, so an empty scan cannot pass. */
	const TCHAR* const Required[] = {
		TEXT("/Game/Meshes/SM_KiteBoard"), TEXT("/Game/Meshes/SM_Kite"), TEXT("/Game/Meshes/SM_ControlBar"),
		TEXT("/Game/Meshes/SM_ChickenLoop"), TEXT("/Game/Meshes/SM_Island"), TEXT("/Game/Meshes/SM_Sandbar"),
		TEXT("/Game/Meshes/SM_Shark"), TEXT("/Game/Meshes/SM_PreviewBackdrop"), TEXT("/Game/Meshes/SM_RiderWetsuit"),
	};

	TArray<FAssetData> FindAssets(UClass* Class)
	{
		IAssetRegistry& Registry = IAssetRegistry::GetChecked();
		Registry.ScanPathsSynchronous({ TEXT("/Game") });
		FARFilter Filter;
		Filter.PackagePaths.Add(TEXT("/Game"));
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(Class->GetClassPathName());
		TArray<FAssetData> Assets;
		Registry.GetAssets(Filter, Assets);
		return Assets;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAssetsNoNaniteOnMobileMeshes, "KiteSurf.Assets.NoNaniteOnMobileMeshes", MobileMeshTest::Flags)

bool FKiteSurfAssetsNoNaniteOnMobileMeshes::RunTest(const FString& Parameters)
{
	using namespace MobileMeshTest;
	TSet<FString> Found;
	for (const FAssetData& Asset : FindAssets(UStaticMesh::StaticClass()))
	{
		const FString Path = Asset.PackageName.ToString();
		const UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		TestNotNull(FString::Printf(TEXT("%s loads"), *Path), Mesh);
		if (!Mesh)
		{
			continue;
		}
		Found.Add(Path);
#if WITH_EDITORONLY_DATA // IsNaniteEnabled() only exists with editor data; game builds (iOS) have no Nanite settings
		TestFalse(FString::Printf(TEXT("%s is not Nanite, so a phone draws the full mesh and not a coarse fallback"), *Path), Mesh->IsNaniteEnabled());
#endif

		int32 Budget = Path.StartsWith(TEXT("/Game/Meshes/SM_Kite")) ? MaxKiteTriangles : MaxTrianglesPerMesh;
		for (const FBudget& Entry : Budgets)
		{
			if (Path == Entry.Path)
			{
				Budget = Entry.MaxTriangles;
			}
		}
		const int32 Triangles = Mesh->GetNumTriangles(0);
		TestTrue(FString::Printf(TEXT("%s is within its phone budget (%d triangles, at most %d)"), *Path, Triangles, Budget), Triangles > 0 && Triangles <= Budget);
	}
	for (const TCHAR* Path : Required)
	{
		TestTrue(FString::Printf(TEXT("The scan of /Game found %s"), Path), Found.Contains(Path));
	}

	// Far props carry LODs, so a phone does not draw an island's full mesh at a few pixels.
	for (const FLodRule& Rule : LodRules)
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Rule.Path);
		if (!TestNotNull(FString::Printf(TEXT("%s loads"), Rule.Path), Mesh))
		{
			continue;
		}
		const int32 Lods = Mesh->GetNumLODs();
		TestTrue(FString::Printf(TEXT("%s has LODs (%d, at least %d)"), Rule.Path, Lods, Rule.MinLods), Lods >= Rule.MinLods);
		const int32 First = Mesh->GetNumTriangles(0);
		int32 Previous = First;
		for (int32 Lod = 1; Lod < Lods; ++Lod)
		{
			const int32 Triangles = Mesh->GetNumTriangles(Lod);
			TestTrue(FString::Printf(TEXT("%s LOD %d is lighter than LOD %d (%d triangles after %d)"), Rule.Path, Lod, Lod - 1, Triangles, Previous), Triangles > 0 && Triangles < Previous);
			Previous = Triangles;
		}
		if (Lods >= 2)
		{
			TestTrue(FString::Printf(TEXT("%s's last LOD keeps at most %.0f %% of LOD 0 (%d of %d triangles)"), Rule.Path, Rule.MaxLastLodShare * 100.0f, Previous, First),
				static_cast<float>(Previous) <= Rule.MaxLastLodShare * static_cast<float>(First));
		}
	}

	// The board built in Blender wears its baked textures (scripts/editor/import_board.py), not a flat colour.
	if (const UStaticMesh* Board = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_KiteBoard")))
	{
		const UMaterialInterface* Material = Board->GetMaterial(0);
		TestEqual(TEXT("SM_KiteBoard has one material slot, so it is one draw call a pass"), Board->GetStaticMaterials().Num(), 1);
		TestTrue(TEXT("SM_KiteBoard wears M_KiteBoard"), Material && Material->GetPathName() == TEXT("/Game/Materials/M_KiteBoard.M_KiteBoard"));
		TSet<FString> Textures;
		if (Material)
		{
			for (const TObjectPtr<UObject>& Texture : Material->GetReferencedTextures())
			{
				if (Texture)
				{
					Textures.Add(Texture->GetName());
				}
			}
		}
		TestTrue(TEXT("M_KiteBoard samples the baked base colour"), Textures.Contains(TEXT("T_KiteBoard_BaseColor")));
		TestTrue(TEXT("M_KiteBoard samples the baked ambient occlusion"), Textures.Contains(TEXT("T_KiteBoard_AO")));
	}

	// The skinned riders draw on the water every frame; Nanite skinning is no more available on a phone.
	int32 SkeletalMeshes = 0;
	for (const FAssetData& Asset : FindAssets(USkeletalMesh::StaticClass()))
	{
		const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Asset.GetAsset());
		TestNotNull(FString::Printf(TEXT("%s loads"), *Asset.PackageName.ToString()), Mesh);
		if (Mesh)
		{
			++SkeletalMeshes;
#if WITH_EDITORONLY_DATA // IsNaniteEnabled() only exists with editor data; game builds (iOS) have no Nanite settings
			TestFalse(FString::Printf(TEXT("%s is not Nanite"), *Asset.PackageName.ToString()), Mesh->IsNaniteEnabled());
#endif
		}
	}
	TestTrue(FString::Printf(TEXT("The scan of /Game found the skinned riders (%d skeletal meshes)"), SkeletalMeshes), SkeletalMeshes >= 3);
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
