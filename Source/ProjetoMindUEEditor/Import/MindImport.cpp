#include "Import/MindImport.h"

#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Import/MindAssets.h"
#include "Import/MindControls.h"

DEFINE_LOG_CATEGORY_STATIC(LogMindImport, Log, All);

TArray<FMindDataSource> MindImport::Sources()
{
	TArray<FMindDataSource> Sources;
	const auto AddEach = [&](const TCHAR* File, UClass* Class, const TCHAR* Folder)
	{
		if (const TSharedPtr<FJsonObject> Json = FMindJson::Load(File))
		{
			for (const auto& Pair : Json->Values)
			{
				const FString Id(*Pair.Key);
				Sources.Add({ Class, MindAssets::DataFolder / FString(Folder) / (TEXT("DA_") + Id), Pair.Value->AsObject(), Id });
			}
		}
	};
	AddEach(TEXT("armas.json"), UMindWeaponData::StaticClass(), TEXT("Weapons"));
	AddEach(TEXT("inimigos.json"), UMindEnemyData::StaticClass(), TEXT("Enemies"));
	if (const TSharedPtr<FJsonObject> Json = FMindJson::Load(TEXT("constantes.json")))
	{
		Sources.Add({ UMindRules::StaticClass(), MindAssets::DataFolder / FString(TEXT("DA_Rules")), Json, TEXT("constantes") });
	}
	return Sources;
}

TMap<FString, FString> MindImport::SkippedConstants()
{
	const FString Enum = TEXT("enumeração em Data/MindTypes.h");
	const FString Layer = TEXT("camada da Godot; na Unreal, canal de colisão");
	const FString File = TEXT("caminho de arquivo da Godot");
	return {
		{ TEXT("constantes/scripts/core/game.gd/State"), Enum },
		{ TEXT("constantes/scripts/core/game.gd/Mode"), Enum },
		{ TEXT("constantes/scripts/player/player.gd/State"), Enum },
		{ TEXT("constantes/scripts/player/camera_rig.gd/Mode"), Enum },
		{ TEXT("constantes/scripts/player/hero_visual.gd/Item"), Enum },
		{ TEXT("constantes/scripts/enemies/enemy.gd/State"), Enum },
		{ TEXT("constantes/scripts/horde/horde.gd/Phase"), Enum },
		{ TEXT("constantes/scripts/ui/setting_row.gd/Kind"), Enum },
		{ TEXT("constantes/scripts/player/player.gd/ENEMY_LAYER"), Layer },
		{ TEXT("constantes/scripts/player/player.gd/LATCH_LAYER"), Layer },
		{ TEXT("constantes/scripts/player/camera_rig.gd/CAMERA_LAYER"), Layer },
		{ TEXT("constantes/scripts/player/hero_visual.gd/DYNAMIC_LAYER"), Layer },
		{ TEXT("constantes/scripts/enemies/enemy.gd/LAYER"), Layer },
		{ TEXT("constantes/scripts/fx/fx.gd/LAYER"), Layer },
		{ TEXT("constantes/scripts/fx/spell_fx.gd/LAYER"), Layer },
		{ TEXT("constantes/scripts/core/settings.gd/PATH"), File },
		{ TEXT("constantes/scripts/core/sfx.gd/DIR"), File },
		{ TEXT("constantes/scripts/fx/spell_fx.gd/SHAPES"), File },
		{ TEXT("constantes/scripts/fx/mage_art.gd"), TEXT("só guarda o eixo vertical da Godot") },
	};
}

int32 UMindImportCommandlet::Main(const FString& Params)
{
	TArray<FString> Errors;
	const TArray<FMindDataSource> Sources = MindImport::Sources();
	int32 NumSaved = 0;
	int32 NumValues = 0;
	for (const FMindDataSource& Source : Sources)
	{
		UObject* Asset = MindAssets::Find<UObject>(Source.Package);
		if (Asset)
		{
			// só regrava o que mudou, para o Git não acusar arquivos iguais
			FMindJson Current;
			Current.Skip = MindImport::SkippedConstants();
			Current.Compare(Source.Class, Asset, *Source.Json, Source.Path);
			NumValues += Current.NumValues;
			if (Current.Errors.IsEmpty())
			{
				continue;
			}
		}
		else
		{
			Asset = NewObject<UObject>(CreatePackage(*Source.Package), Source.Class, *FPackageName::GetShortName(Source.Package), RF_Public | RF_Standalone);
			FAssetRegistryModule::AssetCreated(Asset);
		}
		FMindJson Json;
		Json.Skip = MindImport::SkippedConstants();
		Json.Import(Source.Class, Asset, *Source.Json, Source.Path);
		NumValues += Json.NumValues;
		Errors.Append(Json.Errors);
		if (Json.Errors.IsEmpty() && MindAssets::Save(Asset))
		{
			++NumSaved;
			UE_LOGF(LogMindImport, Display, "gravado %ls", *Source.Package);
		}
		else
		{
			Errors.Add(Source.Package + TEXT(": não gravado"));
		}
	}

	FMindControls Controls;
	Controls.Import();
	Errors.Append(Controls.Errors);
	for (const FString& Error : Errors)
	{
		UE_LOGF(LogMindImport, Error, "%ls", *Error);
	}
	UE_LOGF(LogMindImport, Display, "%d Data Assets (%d regravados), %d valores, %d erros", Sources.Num(), NumSaved, NumValues, Errors.Num());
	return Sources.Num() == 13 && Errors.IsEmpty() ? 0 : 1;
}
