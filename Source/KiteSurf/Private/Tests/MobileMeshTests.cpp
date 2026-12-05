#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"

#if WITH_DEV_AUTOMATION_TESTS

// The game ships on iPhone, whose renderer has no Nanite. A Nanite mesh draws there as its coarse fallback
// (a few hundred triangles of a few thousand), so it looks blocky. Every mesh the scripts in scripts/editor
// generate under /Game is therefore a plain mesh, cheap enough to draw in full on a phone.

namespace MobileMeshTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Triangles in any one mesh's LOD 0: the densest are the kites and the preview riders, at about 10,000. */
	constexpr int32 MaxTrianglesPerMesh = 12000;

	/** Tighter budgets for the meshes that are on screen all the time or many times over. */
	struct FBudget
	{
		const TCHAR* Path;
		int32 MaxTriangles;
	};
	const FBudget Budgets[] = {
		{ TEXT("/Game/Meshes/SM_KiteBoard"), 4000 },
		{ TEXT("/Game/Meshes/SM_ControlBar"), 2500 },
		{ TEXT("/Game/Meshes/SM_ChickenLoop"), 2500 },
		{ TEXT("/Game/Meshes/SM_Island"), 10000 },
		{ TEXT("/Game/Meshes/SM_Sandbar"), 3000 },
		{ TEXT("/Game/Meshes/SM_Shark"), 2000 },
		{ TEXT("/Game/Meshes/SM_PreviewBackdrop"), 16 },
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

		int32 Budget = MaxTrianglesPerMesh;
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
