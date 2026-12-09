#include "Editor/KiteSurfImportPaths.h"

#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

#if WITH_EDITORONLY_DATA
#include "EditorFramework/AssetImportData.h"
#endif

namespace
{
	bool IsLowerAscii(TCHAR C) { return C >= TEXT('a') && C <= TEXT('z'); }
	bool IsAsciiLetter(TCHAR C) { return IsLowerAscii(C) || (C >= TEXT('A') && C <= TEXT('Z')); }

	/** A source path that should not be committed: a home directory, or one climbing out of the project. */
	bool LeavesProject(const FString& Path)
	{
		return UKiteSurfImportPaths::ContainsLocalPath(Path) || Path.StartsWith(TEXT("../../../../"))
			|| !FPaths::IsRelative(Path);
	}
}

bool UKiteSurfImportPaths::ContainsLocalPath(const FString& Text)
{
	for (const TCHAR* Prefix : {TEXT("/home/"), TEXT("/Users/")})
	{
		const int32 PrefixLen = FCString::Strlen(Prefix);
		for (int32 At = Text.Find(Prefix, ESearchCase::CaseSensitive); At != INDEX_NONE;
			 At = Text.Find(Prefix, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1))
		{
			const int32 Next = At + PrefixLen;
			if (Next >= Text.Len())
			{
				continue;
			}
			const bool bHome = Prefix[1] == TEXT('h');
			if (bHome ? IsLowerAscii(Text[Next]) : (IsAsciiLetter(Text[Next]) && !Text.Mid(Next).StartsWith(TEXT("Shared"), ESearchCase::CaseSensitive)))
			{
				return true;
			}
		}
	}
	return false;
}

FString UKiteSurfImportPaths::RepositoryRelativeSourcePath(const FString& Path)
{
	if (Path.IsEmpty())
	{
		return Path;
	}
	FString Normalised = Path;
	FPaths::NormalizeFilename(Normalised);
	for (const TCHAR* Root : {TEXT("/art/"), TEXT("/Saved/")})
	{
		const int32 At = Normalised.Find(Root, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		if (At != INDEX_NONE)
		{
			return Normalised.Mid(At + 1);
		}
	}
	return FPaths::GetCleanFilename(Normalised);
}

int32 UKiteSurfImportPaths::ScrubImportSourcePaths(UObject* Asset)
{
	int32 Changed = 0;
#if WITH_EDITORONLY_DATA
	if (!Asset)
	{
		return 0;
	}
	UAssetImportData* Data = nullptr;
	if (const FObjectProperty* Property = FindFProperty<FObjectProperty>(Asset->GetClass(), TEXT("AssetImportData")))
	{
		Data = Cast<UAssetImportData>(Property->GetObjectPropertyValue_InContainer(Asset));
	}
	if (Data)
	{
		// UInterchangeAssetImportData::NodeUniqueID, found by name so the runtime module needs no Interchange.
		if (const FStrProperty* NodeId = FindFProperty<FStrProperty>(Data->GetClass(), TEXT("NodeUniqueID")))
		{
			FString& Value = *NodeId->ContainerPtrToValuePtr<FString>(Data);
			if (!Value.IsEmpty())
			{
				Value.Reset();
				++Changed;
			}
		}
		const FString PackageFile = FPaths::GetPath(FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), TEXT(".uasset")));
		for (FAssetImportInfo::FSourceFile& File : Data->SourceData.SourceFiles)
		{
			if (LeavesProject(File.RelativeFilename))
			{
				// Stored relative to the package, as the importer does for files inside the project.
				FString InProject = FPaths::Combine(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()), RepositoryRelativeSourcePath(File.RelativeFilename));
				FPaths::MakePathRelativeTo(InProject, *(FPaths::ConvertRelativePathToFull(PackageFile) + TEXT("/")));
				File.RelativeFilename = InProject;
				++Changed;
			}
		}
	}
	if (UStaticMesh* Mesh = Cast<UStaticMesh>(Asset))
	{
		for (int32 Lod = 0; Lod < Mesh->GetNumSourceModels(); ++Lod)
		{
			FString& Filename = Mesh->GetSourceModel(Lod).SourceImportFilename;
			if (LeavesProject(Filename))
			{
				Filename = RepositoryRelativeSourcePath(Filename);
				++Changed;
			}
		}
	}
	if (Changed > 0)
	{
		Asset->MarkPackageDirty();
	}
#endif
	return Changed;
}
