#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"
#include "Import/MindJson.h"
#include "MindImport.generated.h"

/** Um Data Asset e o pedaço de JSON que o descreve. */
struct FMindDataSource
{
	TSubclassOf<UObject> Class;
	FString Package;
	TSharedPtr<FJsonObject> Json;
	FString Path;
};

namespace MindImport
{
	/** Todos os Data Assets que os JSON pedem: 6 armas, 6 inimigos e as regras. */
	TArray<FMindDataSource> Sources();

	/** Constantes que não viram campo e por quê: enumerações do C++ e detalhes da Godot sem uso na Unreal. */
	TMap<FString, FString> SkippedConstants();
}

/** Gera os Data Assets e os controles a partir de `Dados/*.json`: UnrealEditor-Cmd <projeto> -run=MindImport */
UCLASS()
class UMindImportCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
