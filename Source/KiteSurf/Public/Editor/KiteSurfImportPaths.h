#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "KiteSurfImportPaths.generated.h"

/**
 * Editor helpers for the asset importers (scripts/editor/import_paths.py): keep absolute local paths
 * out of the committed assets, which the public repository would otherwise publish. Python cannot
 * reach the two places that hold them: Interchange's NodeUniqueID ("Factory_" plus the absolute
 * source path, a read-only property) and a static mesh's LOD source filenames.
 */
UCLASS()
class KITESURF_API UKiteSurfImportPaths : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Rewrites what Asset records about its source files: Interchange's NodeUniqueID is cleared, and
	 * each source filename and static mesh LOD source filename that leaves the project is replaced
	 * by its repository-relative part (from "art/" or "Saved/" on) or, failing that, its file name.
	 * Marks the package dirty; returns how many entries changed. Editor only (0 in a game build).
	 */
	UFUNCTION(BlueprintCallable, Category = "KiteSurf|Import")
	static int32 ScrubImportSourcePaths(UObject* Asset);

	/** The repository-relative form of a source path (see above); "" stays "". */
	UFUNCTION(BlueprintCallable, Category = "KiteSurf|Import")
	static FString RepositoryRelativeSourcePath(const FString& Path);

	/** True if Text records a home directory: /home/<name> or /Users/<name>, not /Users/Shared. */
	UFUNCTION(BlueprintCallable, Category = "KiteSurf|Import")
	static bool ContainsLocalPath(const FString& Text);
};
