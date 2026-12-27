#pragma once

#include "Engine/DataAsset.h"
#include "MindCatalog.generated.h"

/**
 * Índice de assets importados, pelo nome que tinham no original: partes do corpo, clipes, armas, sons, efeitos.
 * Gerado por Scripts/importar_*.py. É também o que põe esses assets no jogo empacotado.
 */
UCLASS()
class PROJETOMINDUE_API UMindCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("MindCatalog"), GetFName()); }

	/** Nulo, com aviso no registro, se não houver ou for de outro tipo. */
	template <typename T>
	T* Find(FName Name) const
	{
		T* Found = Cast<T>(Items.FindRef(Name));
		ensureMsgf(Found, TEXT("%s não tem %s"), *GetName(), *Name.ToString());
		return Found;
	}

	bool Has(FName Name) const { return Items.Contains(Name); }

	UPROPERTY(EditAnywhere, Category = "Catálogo")
	TMap<FName, TObjectPtr<UObject>> Items;
};
