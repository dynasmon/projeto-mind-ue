#pragma once

#include "AssetRegistry/AssetRegistryModule.h"
#include "CoreMinimal.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

/** Achar, criar e gravar os assets gerados. */
namespace MindAssets
{
	inline const TCHAR* const DataFolder = TEXT("/Game/Mind/Data");
	inline const TCHAR* const InputFolder = TEXT("/Game/Mind/Input");

	template <typename T>
	T* Find(const FString& PackageName)
	{
		return FPackageName::DoesPackageExist(PackageName) ? LoadObject<T>(nullptr, *(PackageName + TEXT(".") + FPackageName::GetShortName(PackageName))) : nullptr;
	}

	template <typename T>
	T* FindOrCreate(const FString& PackageName)
	{
		if (T* Existing = Find<T>(PackageName))
		{
			return Existing;
		}
		T* Asset = NewObject<T>(CreatePackage(*PackageName), *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Asset);
		return Asset;
	}

	inline bool Save(UObject* Asset)
	{
		UPackage* Package = Asset->GetPackage();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** Assets de uma pasta, para achar sobras que não estão mais no JSON. */
	inline TArray<FString> NamesIn(const FString& Folder)
	{
		TArray<FAssetData> Assets;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		Registry.ScanPathsSynchronous({ Folder });
		Registry.GetAssetsByPath(FName(*Folder), Assets);
		TArray<FString> Names;
		for (const FAssetData& Asset : Assets)
		{
			Names.Add(Asset.AssetName.ToString());
		}
		return Names;
	}
}
