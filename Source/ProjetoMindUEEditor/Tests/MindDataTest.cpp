#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/AssetManager.h"
#include "Import/MindAssets.h"
#include "Import/MindControls.h"
#include "Import/MindImport.h"
#include "Math/UnitConversion.h"
#include "Misc/AutomationTest.h"
#include "UObject/PropertyOptional.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindDataFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Troca todos os valores por outros, sem mudar a forma do JSON. */
	TSharedPtr<FJsonValue> Corrupt(const TSharedPtr<FJsonValue>& Json)
	{
		switch (Json->Type)
		{
		case EJson::Number:
			return MakeShared<FJsonValueNumber>(Json->AsNumber() + 1.0);
		case EJson::Boolean:
			return MakeShared<FJsonValueBoolean>(!Json->AsBool());
		case EJson::String:
			return MakeShared<FJsonValueString>(Json->AsString() + TEXT("#"));
		case EJson::Null:
			return MakeShared<FJsonValueObject>(MakeShared<FJsonObject>());
		case EJson::Array:
		{
			TArray<TSharedPtr<FJsonValue>> Items;
			for (const TSharedPtr<FJsonValue>& Item : Json->AsArray())
			{
				Items.Add(Corrupt(Item));
			}
			return MakeShared<FJsonValueArray>(Items);
		}
		default:
		{
			const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
			for (const auto& Pair : Json->AsObject()->Values)
			{
				Object->Values.Add(Pair.Key, Corrupt(Pair.Value));
			}
			return MakeShared<FJsonValueObject>(Object);
		}
		}
	}

	bool HasUnit(const FProperty* Property)
	{
		return Property->HasMetaData(TEXT("Adimensional")) || FUnitConversion::UnitFromString(*FMindJson::UnitName(Property)).IsSet();
	}

	/** Percorre os campos e devolve os que guardam número quebrado sem dizer em que unidade. */
	void FindUndeclared(const UStruct* Struct, const FString& Path, bool bDeclaredOutside, TSet<const UStruct*>& Visited, TArray<FString>& Undeclared)
	{
		if (Visited.Contains(Struct) && !bDeclaredOutside)
		{
			return;
		}
		Visited.Add(Struct);
		for (TFieldIterator<FProperty> It(Struct, EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			const bool bDeclared = bDeclaredOutside || HasUnit(*It);
			const FProperty* Value = *It;
			while (true)
			{
				if (const FArrayProperty* Array = CastField<FArrayProperty>(Value)) { Value = Array->Inner; }
				else if (const FMapProperty* Map = CastField<FMapProperty>(Value)) { Value = Map->ValueProp; }
				else if (const FOptionalProperty* Optional = CastField<FOptionalProperty>(Value)) { Value = Optional->GetValueProperty(); }
				else { break; }
			}
			const FStructProperty* Inner = CastField<FStructProperty>(Value);
			if (Inner && Inner->Struct != TBaseStructure<FLinearColor>::Get())
			{
				FindUndeclared(Inner->Struct, Path / It->GetName(), bDeclared, Visited, Undeclared);
			}
			else if (!bDeclared && (Value->IsA<FFloatProperty>() || Value->IsA<FDoubleProperty>()))
			{
				Undeclared.Add(Path / It->GetName());
			}
		}
	}
}

/** Cada valor dos JSON tem de estar no Data Asset, e cada campo do Data Asset tem de vir de um JSON. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataValuesTest, "ProjetoMind.Dados.Importacao.Valores", MindDataFlags)
bool FMindDataValuesTest::RunTest(const FString&)
{
	const TArray<FMindDataSource> Sources = MindImport::Sources();
	TestEqual(TEXT("Data Assets pedidos pelos JSON"), Sources.Num(), 13);

	int32 NumValues = 0;
	int32 NumSkipped = 0;
	int32 NumInJson = 0;
	TSet<FString> Expected;
	for (const FMindDataSource& Source : Sources)
	{
		Expected.Add(FPackageName::GetShortName(Source.Package));
		NumInJson += FMindJson::CountValues(*Source.Json);
		const UObject* Asset = MindAssets::Find<UObject>(Source.Package);
		if (!Asset || Asset->GetClass() != Source.Class)
		{
			AddError(Source.Package + TEXT(" não existe. Rode Scripts\\mind.ps1 importar"));
			continue;
		}
		FMindJson Json;
		Json.Skip = MindImport::SkippedConstants();
		Json.Compare(Source.Class, Asset, *Source.Json, Source.Path);
		for (const FString& Error : Json.Errors)
		{
			AddError(Error);
		}
		NumValues += Json.NumValues;
		NumSkipped += Json.NumSkipped;
	}
	TestEqual(TEXT("valores conferidos mais os deixados de fora de propósito"), NumValues + NumSkipped, NumInJson);
	AddInfo(FString::Printf(TEXT("%d valores conferidos, %d de fora de propósito"), NumValues, NumSkipped));

	for (const TCHAR* Folder : { TEXT("/Game/Mind/Data"), TEXT("/Game/Mind/Data/Weapons"), TEXT("/Game/Mind/Data/Enemies") })
	{
		for (const FString& Name : MindAssets::NamesIn(Folder))
		{
			TestTrue(Name + TEXT(" ainda está nos JSON"), Expected.Contains(Name));
		}
	}
	return true;
}

/** Teste do teste: com todos os valores do JSON trocados, tem de haver um erro por valor. Se algum passasse, a comparação não o estaria olhando. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataSensitivityTest, "ProjetoMind.Dados.Importacao.PercebeCadaValor", MindDataFlags)
bool FMindDataSensitivityTest::RunTest(const FString&)
{
	for (const FMindDataSource& Source : MindImport::Sources())
	{
		const UObject* Asset = MindAssets::Find<UObject>(Source.Package);
		if (!Asset)
		{
			AddError(Source.Package + TEXT(" não existe"));
			continue;
		}
		const TSharedPtr<FJsonValue> Wrong = Corrupt(MakeShared<FJsonValueObject>(Source.Json));
		FMindJson Json;
		Json.Skip = MindImport::SkippedConstants();
		Json.Compare(Source.Class, Asset, *Wrong->AsObject(), Source.Path);
		TestEqual(*(Source.Path + TEXT(": erros percebidos")), Json.Errors.Num() + Json.NumSkipped, FMindJson::CountValues(*Source.Json));
	}
	return true;
}

/** O jogo pede os dados pelo tipo e pelo nome, e só entra no jogo empacotado o que está em Config/DefaultGame.ini. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataCatalogTest, "ProjetoMind.Dados.Catalogo", MindDataFlags)
bool FMindDataCatalogTest::RunTest(const FString&)
{
	const UAssetManager& Manager = UAssetManager::Get();
	TMap<FName, int32> NumByType;
	for (const FMindDataSource& Source : MindImport::Sources())
	{
		const UPrimaryDataAsset* Asset = MindAssets::Find<UPrimaryDataAsset>(Source.Package);
		if (!Asset)
		{
			AddError(Source.Package + TEXT(" não existe"));
			continue;
		}
		const FPrimaryAssetId Id = Asset->GetPrimaryAssetId();
		++NumByType.FindOrAdd(Id.PrimaryAssetType);
		TestEqual(*(Id.ToString() + TEXT(" no catálogo")), Manager.GetPrimaryAssetPath(Id).GetLongPackageName(), Source.Package);
		TestTrue(Id.ToString() + TEXT(" entra no jogo empacotado"), Manager.GetPrimaryAssetRules(Id).CookRule == EPrimaryAssetCookRule::AlwaysCook);
	}
	for (const TPair<FName, int32>& Type : NumByType)
	{
		TArray<FPrimaryAssetId> Known;
		Manager.GetPrimaryAssetIdList(Type.Key, Known);
		TestEqual(*(Type.Key.ToString() + TEXT(" no catálogo")), Known.Num(), Type.Value);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataControlsTest, "ProjetoMind.Dados.Importacao.Controles", MindDataFlags)
bool FMindDataControlsTest::RunTest(const FString&)
{
	FMindControls Controls;
	Controls.Compare();
	for (const FString& Error : Controls.Errors)
	{
		AddError(Error);
	}
	const TSharedPtr<FJsonObject> Json = FMindJson::Load(TEXT("controles.json"));
	TestEqual(TEXT("teclas e zonas mortas conferidas"), Controls.NumValues + Controls.NumSkipped, Json ? FMindJson::CountValues(*Json) : -1);
	AddInfo(FString::Printf(TEXT("%d valores conferidos, %d zonas mortas sem eixo analógico"), Controls.NumValues, Controls.NumSkipped));
	return true;
}

/** As enumerações do C++ repetem nomes e números da Godot. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataEnumsTest, "ProjetoMind.Dados.Enumeracoes", MindDataFlags)
bool FMindDataEnumsTest::RunTest(const FString&)
{
	const TSharedPtr<FJsonObject> Json = FMindJson::Load(TEXT("constantes.json"));
	if (!TestTrue(TEXT("constantes.json abriu"), Json.IsValid()))
	{
		return false;
	}
	const auto Check = [&](const TCHAR* Script, const TCHAR* Name, const UEnum* Enum)
	{
		const TSharedPtr<FJsonObject> Values = Json->GetObjectField(Script)->GetObjectField(Name);
		TMap<FString, int64> Expected;
		for (const auto& Pair : Values->Values)
		{
			Expected.Add(FString(*Pair.Key).ToLower(), static_cast<int64>(Pair.Value->AsNumber()));
		}
		int32 Found = 0;
		for (int32 Index = 0; Index < Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0); ++Index)
		{
			if (Enum->HasMetaData(TEXT("Hidden"), Index))
			{
				continue;
			}
			const FString Item = Enum->GetNameStringByIndex(Index);
			const int64* Value = Expected.Find(Item.ToLower());
			TestTrue(Enum->GetName() + TEXT("::") + Item, Value && *Value == Enum->GetValueByIndex(Index));
			++Found;
		}
		TestEqual(Enum->GetName() + TEXT(": quantidade"), Found, Expected.Num());
	};
	Check(TEXT("scripts/core/game.gd"), TEXT("State"), StaticEnum<EMindGameState>());
	Check(TEXT("scripts/core/game.gd"), TEXT("Mode"), StaticEnum<EMindGameMode>());
	Check(TEXT("scripts/player/player.gd"), TEXT("State"), StaticEnum<EMindPlayerState>());
	Check(TEXT("scripts/player/camera_rig.gd"), TEXT("Mode"), StaticEnum<EMindCameraMode>());
	Check(TEXT("scripts/player/hero_visual.gd"), TEXT("Item"), StaticEnum<EMindGarment>());
	Check(TEXT("scripts/enemies/enemy.gd"), TEXT("State"), StaticEnum<EMindEnemyState>());
	Check(TEXT("scripts/horde/horde.gd"), TEXT("Phase"), StaticEnum<EMindHordePhase>());
	Check(TEXT("scripts/ui/setting_row.gd"), TEXT("Kind"), StaticEnum<EMindSettingKind>());
	return true;
}

/** Um comprimento sem `Units` entraria em metros sem ninguém perceber. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataUnitsTest, "ProjetoMind.Dados.Unidades.Declaradas", MindDataFlags)
bool FMindDataUnitsTest::RunTest(const FString&)
{
	TSet<const UStruct*> Visited;
	TArray<FString> Undeclared;
	for (const UClass* Class : { UMindWeaponData::StaticClass(), UMindEnemyData::StaticClass(), UMindRules::StaticClass() })
	{
		FindUndeclared(Class, Class->GetName(), false, Visited, Undeclared);
	}
	for (const FString& Field : Undeclared)
	{
		AddError(Field + TEXT(": falta Units, Unidade ou Adimensional"));
	}
	TestTrue(TEXT("percorreu os structs"), Visited.Num() > 40);
	return true;
}

/** Contas feitas à mão a partir do jogo original. Pegam uma unidade ou um eixo declarado errado, que a comparação com o JSON não vê. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDataKnownTest, "ProjetoMind.Dados.Unidades.Conhecidas", MindDataFlags)
bool FMindDataKnownTest::RunTest(const FString&)
{
	const UMindWeaponData* Sword = MindAssets::Find<UMindWeaponData>(TEXT("/Game/Mind/Data/Weapons/DA_sword_2m"));
	const UMindWeaponData* Heavy = MindAssets::Find<UMindWeaponData>(TEXT("/Game/Mind/Data/Weapons/DA_sword_heavy"));
	const UMindEnemyData* Boss = MindAssets::Find<UMindEnemyData>(TEXT("/Game/Mind/Data/Enemies/DA_ork_chefe"));
	const UMindRules* Rules = MindAssets::Find<UMindRules>(TEXT("/Game/Mind/Data/DA_Rules"));
	if (!TestNotNull(TEXT("espada de 2 m"), Sword) || !TestNotNull(TEXT("espada pesada"), Heavy) || !TestNotNull(TEXT("chefe"), Boss) || !TestNotNull(TEXT("regras"), Rules))
	{
		return false;
	}

	TestEqual(TEXT("a lâmina de 1,90 m tem 190 cm"), Sword->Length, 190.0f);
	TestEqual(TEXT("alcance de 3,5 m"), Sword->AttackRange, 350.0f);
	TestEqual(TEXT("o lançador joga o alvo a 8,8 m/s"), Sword->Launcher->Lift, 880.0f);
	TestEqual(TEXT("o giro horário da Godot (-1) é positivo na Unreal"), Sword->Spin->BodySpin, 1.0f);
	TestEqual(TEXT("inclinação do arco do lançador"), Sword->Launcher->CrescentTilt, 72.0f);
	TestTrue(TEXT("azul 6ea8ff em cor linear"), Sword->Color.Equals(FLinearColor(0.155926f, 0.391572f, 1.0f), 1e-4f));
	TestEqual(TEXT("mão da guarda pesada: 24 cm à frente e 10 acima do peito"), Heavy->GuardHand, FVector(-24.0, 24.0, 10.0), 1e-3f);
	TestEqual(TEXT("lâmina da guarda pesada"), Heavy->GuardBlade, FVector(-0.1, -0.86, 0.5), 1e-6f);
	TestEqual(TEXT("-0,2 rad de giro do tronco"), Heavy->GuardTwist, 11.45916f, 1e-3f);

	TestEqual(TEXT("chefe de 3 m"), Boss->Tall, 300.0f);
	TestEqual(TEXT("chefe a 3,6 m/s"), Boss->Speed, 360.0f);
	TestEqual(TEXT("3,4 rad/s"), Boss->TurnRate, 194.8057f, 1e-2f);
	TestEqual(TEXT("ponta da arma do chefe"), Boss->TipR, FVector(-1.2, 9.0, 155.6), 1e-3f);
	TestEqual(TEXT("área do salto do chefe"), Boss->Attacks[3].Area, 320.0f);
	TestEqual(TEXT("empurrão do salto do chefe"), Boss->Attacks[3].Push, 900.0f);
	TestEqual(TEXT("aviso do salto do chefe, em segundos"), Boss->Attacks[3].Windup, 1.28f);

	TestEqual(TEXT("altura do personagem"), Rules->Player.HeightStand, 180.0f);
	TestEqual(TEXT("primeiro portal, a noroeste"), Rules->Horde.Gates[0].Position, FVector(-1040.0, -1440.0, 0.0), 1e-3f);
	TestEqual(TEXT("saída do primeiro portal, para sudeste"), Rules->Horde.Gates[0].Facing, FVector(0.62, 0.78, 0.0), 1e-6f);
	TestEqual(TEXT("gravidade dos lançados"), Rules->Enemy.LiftGravity, 1950.0f);
	TestEqual(TEXT("0,0024 rad por ponto do mouse"), Rules->Camera.MouseSens, 0.1375099f, 1e-5f);
	TestTrue(TEXT("3,1 e 2,1 rad/s no analógico"), Rules->Camera.StickSpeed.Equals(FVector2D(177.6169, 120.3211), 1e-3));
	TestEqual(TEXT("primeiro anel do eclipse"), Rules->Eclipse.Rings[0].Radius, 440.0f);
	TestEqual(TEXT("instante do primeiro anel"), Rules->Eclipse.Rings[0].Time, 0.85f);
	const FMindEmitter& Blood = Rules->SpellFx.Emitters.FindChecked(TEXT("blood"));
	TestEqual(TEXT("o sangue sai para a frente, -Z na Godot e -Y aqui"), Blood.Direction, FVector(0.0, -1.0, 0.0), 1e-6f);
	TestEqual(TEXT("e cai a 13 m/s2"), Blood.Gravity, FVector(0.0, 0.0, -1300.0), 1e-3f);
	return true;
}

#endif
