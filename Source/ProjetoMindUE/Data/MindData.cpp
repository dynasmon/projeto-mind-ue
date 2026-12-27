#include "Data/MindData.h"

#include "Data/MindCatalog.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Misc/PackageName.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	TMap<FString, TStrongObjectPtr<UObject>> Loaded;

	template <typename T>
	const T& Load(const FString& Package)
	{
		if (const TStrongObjectPtr<UObject>* Found = Loaded.Find(Package))
		{
			return *CastChecked<T>(Found->Get());
		}
		T* Asset = LoadObject<T>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
		checkf(Asset, TEXT("Falta %s. Rode Scripts\\mind.ps1 importar."), *Package);
		Loaded.Add(Package, TStrongObjectPtr<UObject>(Asset));
		return *Asset;
	}
}

const UMindRules& MindData::Rules()
{
	return Load<UMindRules>(TEXT("/Game/Mind/Data/DA_Rules"));
}

const UMindWeaponData& MindData::Weapon(FName Id)
{
	return Load<UMindWeaponData>(TEXT("/Game/Mind/Data/Weapons/DA_") + Id.ToString());
}

const UMindEnemyData& MindData::Enemy(FName Id)
{
	return Load<UMindEnemyData>(TEXT("/Game/Mind/Data/Enemies/DA_") + Id.ToString());
}

const UMindCatalog& MindData::Catalog(FName Id)
{
	return Load<UMindCatalog>(TEXT("/Game/Mind/Data/Catalogs/DA_") + Id.ToString());
}

void MindData::Release()
{
	Loaded.Empty();
}
