#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Editor/KiteSurfImportPaths.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// The repository is public, and importers record where their source files were. These check the
// helper the importers use (scripts/editor/import_paths.py) and, like scripts/check-no-local-paths.sh
// in CI, that no committed asset under Content/ records a home directory. The sample paths below are
// split into two literals so the guard does not find them in this file.

namespace LocalPathTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAssetsLocalPathHelpers, "KiteSurf.Assets.LocalPathHelpers", LocalPathTest::Flags)

bool FKiteSurfAssetsLocalPathHelpers::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("/home/<name> is a local path"), UKiteSurfImportPaths::ContainsLocalPath(TEXT("Factory_/ho") TEXT("me/someone/work/x.png")));
	TestTrue(TEXT("/Users/<name> is a local path"), UKiteSurfImportPaths::ContainsLocalPath(TEXT("../../../../../Us") TEXT("ers/Someone/kitesurf/art/a.fbx")));
	TestFalse(TEXT("/Users/Shared is generic"), UKiteSurfImportPaths::ContainsLocalPath(TEXT("/Users/Shared/Epic Games/UE_5.9")));
	TestFalse(TEXT("/tmp is not a home directory"), UKiteSurfImportPaths::ContainsLocalPath(TEXT("/tmp/kitesurf-menu-art/menu_background.png")));
	TestFalse(TEXT("A relative path is fine"), UKiteSurfImportPaths::ContainsLocalPath(TEXT("../../art/board/SM_KiteBoard.fbx")));

	TestEqual(TEXT("From art/ on"), UKiteSurfImportPaths::RepositoryRelativeSourcePath(TEXT("../../../../../ho") TEXT("me/someone/work/ks/art/board/SM_KiteBoard_LOD1.fbx")), FString(TEXT("art/board/SM_KiteBoard_LOD1.fbx")));
	TestEqual(TEXT("From Saved/ on"), UKiteSurfImportPaths::RepositoryRelativeSourcePath(TEXT("/Us") TEXT("ers/someone/ks/Saved/CareerArt/T_Portrait_Pip.png")), FString(TEXT("Saved/CareerArt/T_Portrait_Pip.png")));
	TestEqual(TEXT("Otherwise the file name"), UKiteSurfImportPaths::RepositoryRelativeSourcePath(TEXT("/tmp/kitesurf-menu-art-x/menu_background.png")), FString(TEXT("menu_background.png")));
	TestEqual(TEXT("Empty stays empty"), UKiteSurfImportPaths::RepositoryRelativeSourcePath(TEXT("")), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAssetsNoLocalPathsInContent, "KiteSurf.Assets.NoLocalPathsInContent", LocalPathTest::Flags)

bool FKiteSurfAssetsNoLocalPathsInContent::RunTest(const FString& Parameters)
{
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *FPaths::ProjectContentDir(), TEXT("*.uasset"), true, false);
	IFileManager::Get().FindFilesRecursive(Files, *FPaths::ProjectContentDir(), TEXT("*.umap"), true, false, false);
	TestTrue(TEXT("Found the assets"), Files.Num() > 50);

	int32 WithLocalPaths = 0;
	for (const FString& File : Files)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			continue;
		}
		// Paths are stored as ANSI or UTF-16 text; widen each byte so the ANSI ones can be searched.
		FString Text;
		Text.Reserve(Bytes.Num());
		for (const uint8 Byte : Bytes)
		{
			Text.AppendChar(Byte >= 32 && Byte < 127 ? TCHAR(Byte) : TEXT('\n'));
		}
		if (UKiteSurfImportPaths::ContainsLocalPath(Text))
		{
			++WithLocalPaths;
			// Only the asset's name: the test log may be published.
			AddError(FString::Printf(TEXT("%s records a home directory; scrub it (scripts/editor/scrub_import_paths.py)"), *FPaths::GetBaseFilename(File)));
		}
	}
	TestEqual(TEXT("Assets recording a home directory"), WithLocalPaths, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
