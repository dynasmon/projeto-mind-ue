#include "Animation/AnimSequence.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindUnits.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2DArray.h"
#include "Import/MindAssets.h"
#include "Import/MindJson.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Tests/MindCheck.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindCharacterFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Um arquivo do original: onde os assets dele foram parar e o catálogo por onde o jogo os acha. */
	struct FModel
	{
		const TCHAR* Key;
		const TCHAR* Folder;
		const TCHAR* Prefix;
		const TCHAR* Catalog;
		/** O objeto que, no arquivo, segura o osso raiz. */
		const TCHAR* Rig = TEXT("Rig");
	};
	/** Osso solto que o exportador do Blender deixa nos arquivos de clipes. Nada está preso a ele. */
	const FString Leftover = TEXT("neutral_bone");

	const FModel Models[] = {
		{ TEXT("hero"), TEXT("Hero/Meshes"), TEXT("SK_"), TEXT("Hero"), TEXT("HeroRig") },
		{ TEXT("hero_anims"), TEXT("Hero/Animations"), TEXT("A_"), TEXT("Hero"), TEXT("HeroRig") },
		{ TEXT("hero_magic_anims"), TEXT("Hero/Animations"), TEXT("A_"), TEXT("Hero"), TEXT("HeroRig") },
		{ TEXT("mage_hands"), TEXT("Hero/Meshes"), TEXT("SK_"), TEXT("Hero"), TEXT("HeroRig") },
		{ TEXT("mage_staff"), TEXT("Weapons"), TEXT("SM_"), TEXT("Weapons") },
		{ TEXT("hand"), TEXT("Hand/Meshes"), TEXT("SK_"), TEXT("Hand"), TEXT("Mao") },
		{ TEXT("goblin_ladino"), TEXT("Goblin/Meshes"), TEXT("SK_"), TEXT("Goblin") },
		{ TEXT("goblin_lanceiro"), TEXT("Goblin/Meshes"), TEXT("SK_"), TEXT("Goblin") },
		{ TEXT("goblin_xama"), TEXT("Goblin/Meshes"), TEXT("SK_"), TEXT("Goblin") },
		{ TEXT("goblin_anims"), TEXT("Goblin/Animations"), TEXT("A_"), TEXT("Goblin") },
		{ TEXT("ork_berserker"), TEXT("Ork/Meshes"), TEXT("SK_"), TEXT("Ork") },
		{ TEXT("ork_bruto"), TEXT("Ork/Meshes"), TEXT("SK_"), TEXT("Ork") },
		{ TEXT("ork_chefe"), TEXT("Ork/Meshes"), TEXT("SK_"), TEXT("Ork") },
		{ TEXT("orc_anims"), TEXT("Ork/Animations"), TEXT("A_"), TEXT("Ork") },
		{ TEXT("weapons"), TEXT("Weapons"), TEXT("SM_"), TEXT("Weapons") },
		{ TEXT("dummies"), TEXT("Dummies"), TEXT("SM_"), TEXT("Dummies") },
		{ TEXT("portal"), TEXT("Portal"), TEXT("SM_"), TEXT("Portal") },
		{ TEXT("shapes"), TEXT("Shapes"), TEXT("SM_"), TEXT("Shapes") },
	};

	/** As formas das magias recebem o material de cada magia só na hora. */
	const TSet<FString> Bare = { TEXT("fx_mesh"), TEXT("abismo") };
	/** Focos do mago: cada um tem a cor de runa dele (hero_visual.gd). */
	const TMap<FString, FLinearColor> Foci = { { TEXT("cajado"), FLinearColor(0.42f, 0.62f, 1.0f) }, { TEXT("luva"), FLinearColor(0.52f, 0.20f, 1.0f) }, { TEXT("anel"), FLinearColor(1.0f, 0.05f, 0.10f) } };

	/** Compara as malhas, os ossos e os clipes importados com personagens.json, medido nos arquivos originais. */
	class FCharacterCheck : public FMindCheck
	{
	public:
		FMindLeaves ModelData(const FModel& Model) const { return FMindLeaves(Json->TryGetField(Model.Key)); }

		void Check(const FModel& Model, FMindLeaves Data)
		{
			const FJsonObject& Source = *Json->GetObjectField(Model.Key);
			const FString Folder = FString(TEXT("/Game/Mind/Characters/")) + Model.Folder;
			const UMindCatalog* Catalog = MindAssets::Find<UMindCatalog>(FString(TEXT("/Game/Mind/Data/Catalogs/DA_")) + Model.Catalog);
			const bool bClips = !Source.GetObjectField(TEXT("clipes"))->Values.IsEmpty();
			const auto Listed = [&](const FString& Key, const UObject* Asset)
			{
				True(TEXT("no catálogo"), Catalog && Catalog->Items.FindRef(*Key) == Asset);
			};

			for (const auto& Part : Source.GetObjectField(TEXT("partes"))->Values)
			{
				const FString Key(*Part.Key);
				if (bClips)
				{
					// o arquivo dos clipes só traz uma malha de enfeite
					Data.Drop(TEXT("partes.") + Key);
					continue;
				}
				Name = Model.Prefix + Key;
				const FFacts* Actual = Facts(Folder / Name);
				if (!Actual)
				{
					Fail(TEXT("não existe"));
					continue;
				}
				const FString Path = TEXT("partes.") + Key;
				Listed(Key, Actual->Asset);
				Near(TEXT("triângulos"), Actual->Triangles, Data.Integer(Path + TEXT(".triangulos")), 0.0);
				Near(TEXT("canto de menor coordenada"), Actual->Box.Min, MindUnits::Position(Data.Vector(Path + TEXT(".min_m"))), 0.01);
				Near(TEXT("canto de maior coordenada"), Actual->Box.Max, MindUnits::Position(Data.Vector(Path + TEXT(".max_m"))), 0.01);
				int32 Count = 0;
				for (; Data.Has(FString::Printf(TEXT("%s.materiais.%d"), *Path, Count)); ++Count)
				{
					const FString Material = Data.Text(FString::Printf(TEXT("%s.materiais.%d"), *Path, Count));
					// cada classe de inimigo e cada foco do mago têm as cores deles
					const FString Asset = Enemies->HasField(Model.Key) || Foci.Contains(Key) ? FString::Printf(TEXT("MI_%s_%s"), *Key, *Material) : TEXT("MI_") + Material;
					True(TEXT("material ") + Material, Bare.Contains(Material) || Actual->Materials.Contains(Asset));
				}
				Near(TEXT("quantidade de materiais"), Actual->Materials.Num(), Count, 0.0);
				if (const FLinearColor* Rune = Foci.Find(Key))
				{
					const UMaterialInterface* Dyed = MindAssets::Find<UMaterialInterface>(FString::Printf(TEXT("/Game/Mind/Characters/Materials/MI_%s_weapon"), *Key));
					FLinearColor Color;
					True(TEXT("cor das runas"), Dyed && Dyed->GetVectorParameterValue(FName(TEXT("RuneColor")), Color) && Color.Equals(MindUnits::Color(*Rune), 1e-3f));
				}
			}

			const USkeleton* Skeleton = MindAssets::Find<USkeleton>(FString::Printf(TEXT("/Game/Mind/Characters/%s/SKEL_%s"), Model.Catalog, Model.Catalog));
			for (const auto& Bone : Source.GetObjectField(TEXT("ossos"))->Values)
			{
				const FString Key(*Bone.Key);
				const FString Path = TEXT("ossos.") + Key;
				Name = FString(Model.Key) + TEXT(", osso ") + Key;
				const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
				const int32 Index = Bones.FindBoneIndex(*Key);
				if (Key == Leftover)
				{
					Data.Drop(Path);
					continue;
				}
				if (Index == INDEX_NONE)
				{
					Fail(TEXT("não existe"));
					continue;
				}
				const int32 Parent = Bones.GetParentIndex(Index);
				const FString Expected = Data.Text(Path + TEXT(".pai"));
				// no arquivo, a raiz ainda fica dentro de um objeto que não é osso
				Same(TEXT("pai"), Parent == INDEX_NONE ? Model.Rig : Bones.GetBoneName(Parent).ToString(), Expected);
				const FTransform& Rest = Bones.GetRefBonePose()[Index];
				Near(TEXT("posição"), Rest.GetLocation(), MindUnits::Position(Data.Vector(Path + TEXT(".posicao_m"))), 0.01);
				Near(TEXT("giro"), Rest.GetRotation(), MindUnits::Rotation(Data.Quat(Path + TEXT(".giro"))), 1e-4);
			}

			for (const auto& Clip : Source.GetObjectField(TEXT("clipes"))->Values)
			{
				const FString Key(*Clip.Key);
				Name = Model.Prefix + Key;
				const UAnimSequence* Asset = MindAssets::Find<UAnimSequence>(Folder / Name);
				if (!Asset)
				{
					Fail(TEXT("não existe"));
					continue;
				}
				Listed(Key, Asset);
				True(TEXT("esqueleto"), Asset->GetSkeleton() == Skeleton);
				// a 48 quadros por segundo, só as viradas de 90 graus não caem num quadro inteiro
				Near(TEXT("duração"), Asset->GetPlayLength(), Data.Number(TEXT("clipes.") + Key), 0.0045);
			}
			Finish(Data);
		}

		/** Asset que nenhum arquivo do original pede. */
		void Leftovers()
		{
			// a guarda de duas mãos nasce no script de importação, como nascia em godot/tools/post_import.gd
			TSet<FString> Known = { TEXT("A_idle_two_hand") };
			TSet<FString> Folders;
			for (const FModel& Model : Models)
			{
				Folders.Add(Model.Folder);
				const FJsonObject& Source = *Json->GetObjectField(Model.Key);
				for (const TCHAR* Field : { TEXT("clipes"), TEXT("partes") })
				{
					for (const auto& Item : Source.GetObjectField(Field)->Values)
					{
						const FString Asset = Model.Prefix + FString(*Item.Key);
						Known.Add(Asset);
						if (Enemies->HasField(Model.Key))
						{
							// o corpo de quem cai: Enemies/MindRagdoll
							Known.Add(TEXT("PHYS_") + FString(*Item.Key));
						}
					}
				}
			}
			for (const FString& Folder : Folders)
			{
				Name = Folder;
				for (const FString& Asset : MindAssets::NamesIn(TEXT("/Game/Mind/Characters/") + Folder))
				{
					True(TEXT("sobra ") + Asset, Known.Contains(Asset));
				}
			}
		}

		TSharedPtr<FJsonObject> Json = FMindJson::Load(TEXT("personagens.json"));
		TSharedPtr<FJsonObject> Enemies = FMindJson::Load(TEXT("inimigos.json"));

	private:
		struct FFacts
		{
			const UObject* Asset = nullptr;
			int32 Triangles = 0;
			FBox Box = FBox(ForceInit);
			TArray<FString> Materials;
		};

		const FFacts* Facts(const FString& Path)
		{
			if (const FFacts* Known = Measured.Find(Path))
			{
				return Known;
			}
			const FMeshDescription* Source = nullptr;
			FFacts Result;
			const UObject* Asset = MindAssets::Find<UObject>(Path);
			if (const USkeletalMesh* Skinned = Cast<USkeletalMesh>(Asset))
			{
				Result.Asset = Skinned;
				Source = Skinned->GetMeshDescription(0);
				for (const FSkeletalMaterial& Material : Skinned->GetMaterials())
				{
					Result.Materials.Add(GetNameSafe(Material.MaterialInterface));
				}
			}
			else if (const UStaticMesh* Static = Cast<UStaticMesh>(Asset))
			{
				Result.Asset = Static;
				Source = Static->GetMeshDescription(0);
				for (const FStaticMaterial& Material : Static->GetStaticMaterials())
				{
					Result.Materials.Add(GetNameSafe(Material.MaterialInterface));
				}
			}
			if (!Source)
			{
				return nullptr;
			}
			Result.Triangles = Source->Triangles().Num();
			Result.Box = Source->ComputeBoundingBox();
			return &Measured.Add(Path, Result);
		}

		TMap<FString, FFacts> Measured;
	};
}

/** Herói, inimigos, armas, bonecos e portão: partes, ossos na pose de descanso e clipes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindCharacterModelsTest, "ProjetoMind.Personagens.Modelos", MindCharacterFlags)
bool FMindCharacterModelsTest::RunTest(const FString&)
{
	FCharacterCheck Check;
	for (const FModel& Model : Models)
	{
		Check.Check(Model, Check.ModelData(Model));
	}
	Check.Leftovers();
	Check.Report(*this);
	AddInfo(FString::Printf(TEXT("%d valores conferidos"), Check.NumValues));
	return true;
}

/** Teste do teste: com um único valor trocado por vez, a comparação tem de reclamar todas as vezes. */
/** O que segura o custo das peças em alta: níveis de detalhe, reflexo com a malha simples e os acabamentos num conjunto só. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindCharacterLevelsTest, "ProjetoMind.Personagens.Niveis", MindCharacterFlags)
bool FMindCharacterLevelsTest::RunTest(const FString&)
{
	struct FLevels
	{
		const TCHAR* Folder;
		int32 Num;
		int32 Reflected;
	};
	for (const FLevels& Levels : { FLevels{ TEXT("Hero"), 3, 2 }, FLevels{ TEXT("Goblin"), 4, 2 }, FLevels{ TEXT("Ork"), 4, 2 } })
	{
		TArray<FAssetData> Found;
		IAssetRegistry::GetChecked().GetAssetsByPath(FName(FString(TEXT("/Game/Mind/Characters/")) / Levels.Folder / TEXT("Meshes")), Found);
		int32 NumMeshes = 0;
		for (const FAssetData& Asset : Found)
		{
			const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Asset.GetAsset());
			if (!Mesh)
			{
				continue;
			}
			++NumMeshes;
			TestEqual(Mesh->GetName() + TEXT(": níveis"), Mesh->GetLODNum(), Levels.Num);
			TestEqual(Mesh->GetName() + TEXT(": nível dos reflexos"), Mesh->GetRayTracingMinLOD(), Levels.Reflected);
			TestFalse(Mesh->GetName() + TEXT(": Nanite"), Mesh->IsNaniteEnabled());
			const FSkeletalMeshRenderData* Data = Mesh->GetResourceForRendering();
			for (int32 Level = 1; Data && Level < Data->LODRenderData.Num(); ++Level)
			{
				TestTrue(FString::Printf(TEXT("%s: o nível %d é mais leve que o anterior"), *Mesh->GetName(), Level), Data->LODRenderData[Level].GetTotalFaces() < Data->LODRenderData[Level - 1].GetTotalFaces());
			}
		}
		TestTrue(FString(Levels.Folder) + TEXT(" tem malhas"), NumMeshes > 0);
	}

	// as partes do herói não têm corpo físico: a caixa da primeira vale para todas e precisa cobrir uma passada larga e um salto
	if (const USkeletalMesh* Body = MindData::Catalog(TEXT("Hero")).Find<USkeletalMesh>(TEXT("body__h0")))
	{
		const FBox Box = Body->GetBounds().GetBox();
		TestTrue(TEXT("a caixa do herói cobre o corpo em movimento: ") + Box.ToString(), Box.IsInsideOrOn(FVector(-75.0, -75.0, -5.0)) && Box.IsInsideOrOn(FVector(75.0, 75.0, 195.0)));
	}

	const UTexture2DArray* Finish = LoadObject<UTexture2DArray>(nullptr, TEXT("/Game/Mind/Characters/Textures/TA_Finish.TA_Finish"));
	if (TestNotNull(TEXT("conjunto de acabamentos"), Finish))
	{
		TestEqual(TEXT("acabamentos"), Finish->Source.GetNumSlices(), 8);
		TestEqual(TEXT("lado de cada acabamento"), static_cast<int32>(Finish->Source.GetSizeX()), 1024);
		TestFalse(TEXT("acabamento é medida, não cor"), Finish->SRGB);
		TestEqual(TEXT("compressão dos acabamentos"), static_cast<int32>(Finish->CompressionSettings), static_cast<int32>(TC_BC7));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindCharacterSensitivityTest, "ProjetoMind.Personagens.PercebeCadaValor", MindCharacterFlags)
bool FMindCharacterSensitivityTest::RunTest(const FString&)
{
	FCharacterCheck Check;
	int32 Changed = 0;
	for (const FModel& Model : Models)
	{
		const bool bClips = !Check.Json->GetObjectField(Model.Key)->GetObjectField(TEXT("clipes"))->Values.IsEmpty();
		const auto Skip = [&](const FString& Key) { return bClips && (Key.StartsWith(TEXT("partes.")) || Key.StartsWith(TEXT("ossos.") + Leftover)); };
		Changed += Check.TryEachValue(*this, Model.Key, Check.ModelData(Model), [&](const FMindLeaves& Wrong) { Check.Check(Model, Wrong); }, Skip);
	}
	TestTrue(TEXT("trocou valores"), Changed > 1000);
	AddInfo(FString::Printf(TEXT("%d valores trocados, um por vez"), Changed));
	return true;
}

#endif
