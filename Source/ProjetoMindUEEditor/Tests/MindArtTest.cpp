#include "Data/MindUnits.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Import/MindAssets.h"
#include "Import/MindJson.h"
#include "Materials/Material.h"
#include "Core/MindPrimitiveData.h"
#include "Internationalization/Regex.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "StaticMeshAttributes.h"
#include "Tests/MindCheck.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindArtFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const FString MeshFolder = TEXT("/Game/Mind/Environment/Meshes");
	const FString TextureFolder = TEXT("/Game/Mind/Environment/Textures");
	const FString MaterialFolder = TEXT("/Game/Mind/Environment/Materials");
	const FString CharacterFolder = TEXT("/Game/Mind/Characters");

	/** Os materiais-mestre de cada shader do original. O primeiro é o que vale para quem não está em `Special`. */
	const TMap<FString, TArray<FString>> Masters = {
		// na praça, o material comum da Godot virou dois: o liso e o que recorta pelo alfa
		{ TEXT("StandardMaterial3D"), { TEXT("M_Plain"), TEXT("M_Cutout"), TEXT("M_Eye"), TEXT("M_HairCard"), TEXT("M_Metal") } },
		{ TEXT("res://shaders/dummy.gdshader"), { TEXT("M_Dummy"), TEXT("M_DummyPalette") } },
		{ TEXT("res://shaders/hero_cloth.gdshader"), { TEXT("M_Leather"), TEXT("M_Cloth") } },
		{ TEXT("res://shaders/hero_hair.gdshader"), { TEXT("M_Hair") } },
		{ TEXT("res://shaders/hero_skin.gdshader"), { TEXT("M_Skin") } },
		{ TEXT("res://shaders/monster.gdshader"), { TEXT("M_Monster"), TEXT("M_MonsterGear") } },
		{ TEXT("res://shaders/monster_eye.gdshader"), { TEXT("M_MonsterEye") } },
		{ TEXT("res://shaders/weapon.gdshader"), { TEXT("M_Weapon") } },
		{ TEXT("res://shaders/coals.gdshader"), { TEXT("M_Coals") } },
		{ TEXT("res://shaders/env_pbr.gdshader"), { TEXT("M_Surface") } },
		{ TEXT("res://shaders/flame.gdshader"), { TEXT("M_Flame") } },
		{ TEXT("res://shaders/ground.gdshader"), { TEXT("M_Ground") } },
		{ TEXT("res://shaders/lamp_glass.gdshader"), { TEXT("M_LampGlass") } },
		{ TEXT("res://shaders/light_cone.gdshader"), { TEXT("M_LightCone") } },
		{ TEXT("res://shaders/sky.gdshader"), { TEXT("M_Sky") } },
		{ TEXT("res://shaders/skyline.gdshader"), { TEXT("M_Skyline") } },
		{ TEXT("res://shaders/stained_glass.gdshader"), { TEXT("M_StainedGlass") } },
		{ TEXT("res://shaders/window.gdshader"), { TEXT("M_Window") } },
	};

	/** Materiais de personagem que não usam o primeiro mestre do shader deles. */
	const TMap<FString, FString> Special = {
		{ TEXT("eye"), TEXT("M_Eye") }, { TEXT("brow"), TEXT("M_HairCard") }, { TEXT("lash"), TEXT("M_HairCard") }, { TEXT("metal_dark"), TEXT("M_Metal") },
		{ TEXT("casual"), TEXT("M_Cloth") }, { TEXT("suit"), TEXT("M_Cloth") }, { TEXT("coat"), TEXT("M_Cloth") },
		{ TEXT("mon_gear"), TEXT("M_MonsterGear") }, { TEXT("dm_pal"), TEXT("M_DummyPalette") }, { TEXT("portal_stone"), TEXT("M_PortalStone") },
	};

	/** Vistas de perto pela câmera do jogo, as roupas do herói levam por cima a trama do pano e o grão do couro. */
	const TSet<FString> Woven = { TEXT("casual"), TEXT("boots") };

	/** Uniforms que não viram parâmetro: um escolhe o mestre, outro só serve ao antisserrilhado da Godot e o brilho alongado do cabelo já vem do modelo de luz. */
	const TSet<FString> Unused = { TEXT("use_palette"), TEXT("tex_size"), TEXT("aniso") };

	/** O que a arte definitiva trocou, por shader: o metal das armas tem o próprio acabamento em vez da textura miúda repetida. */
	const TMap<FString, TSet<FString>> Replaced = {
		{ TEXT("res://shaders/weapon.gdshader"), { TEXT("detail_normal"), TEXT("detail_orm") } },
	};
	bool IsReplaced(const FString& Shader, const FString& Field)
	{
		const TSet<FString>* Fields = Replaced.Find(Shader);
		return Fields && Fields->Contains(Field);
	}

	/** Posição de cada valor que o jogo passa por ator, nos materiais e em `MindPrimitiveData`. */
	const TMap<FString, int32> PerActor = {
		{ TEXT("Flash"), MindPrimitiveData::Flash }, { TEXT("FlashColor"), MindPrimitiveData::FlashColor }, { TEXT("Dissolve"), MindPrimitiveData::Dissolve },
		{ TEXT("Aura"), MindPrimitiveData::Aura }, { TEXT("Eyes"), MindPrimitiveData::Eyes }, { TEXT("Charge"), MindPrimitiveData::Charge },
	};

	template <typename T>
	const T* FindMaterial(const FString& Name)
	{
		const T* Found = MindAssets::Find<T>(MaterialFolder / Name);
		return Found ? Found : MindAssets::Find<T>(CharacterFolder / TEXT("Materials") / Name);
	}

	/** A pasta de cada imagem, a mesma conta de Scripts/mind_comum.py. */
	FString TextureAsset(const FString& File)
	{
		const FString Base = FPaths::GetBaseFilename(File);
		const bool bCharacter = File.Contains(TEXT("/hero/")) || File.Contains(TEXT("/monsters/")) || File.Contains(TEXT("/weapons/"));
		return FString::Printf(TEXT("%s/T_%s.T_%s"), *(bCharacter ? CharacterFolder / TEXT("Textures") : TextureFolder), *Base, *Base);
	}

	/** `normal_strength` vira `NormalStrength`, a mesma conta de Scripts/mind_comum.py. */
	FString Pascal(const FString& Key)
	{
		TArray<FString> Parts;
		Key.ParseIntoArray(Parts, TEXT("_"));
		FString Result;
		for (const FString& Part : Parts)
		{
			Result += Part.Left(1).ToUpper() + Part.RightChop(1);
		}
		return Result;
	}

	double Encode(double Linear)
	{
		return Linear <= 0.0031308 ? Linear * 12.92 : 1.055 * FMath::Pow(Linear, 1.0 / 2.4) - 0.055;
	}

	/** Compara malhas da praça, texturas e materiais com malhas.json, shaders.json, materiais.json e globais.json. */
	class FArtCheck : public FMindCheck
	{
	public:
		FArtCheck()
		{
			const TSharedPtr<FJsonObject> Plaza = FMindJson::Load(TEXT("praca.json"));
			for (const TSharedPtr<FJsonValue>& Object : Plaza->GetArrayField(TEXT("objetos")))
			{
				const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
				if (Object->AsObject()->TryGetArrayField(TEXT("materiais"), Names))
				{
					for (const TSharedPtr<FJsonValue>& Material : *Names)
					{
						Used.Add(FPaths::GetBaseFilename(Material->AsString()));
					}
				}
			}
			const TSharedPtr<FJsonObject> Characters = FMindJson::Load(TEXT("personagens.json"));
			for (const auto& Model : Characters->Values)
			{
				for (const auto& Part : Model.Value->AsObject()->GetObjectField(TEXT("partes"))->Values)
				{
					for (const TSharedPtr<FJsonValue>& Material : Part.Value->AsObject()->GetArrayField(TEXT("materiais")))
					{
						// as formas das magias recebem o material só na hora
						if (Material->AsString() != TEXT("fx_mesh") && Material->AsString() != TEXT("abismo"))
						{
							Worn.Add(Material->AsString());
						}
					}
				}
			}
		}

		FMindLeaves MeshData(const FString& Key) const { return FMindLeaves(Meshes->TryGetField(Key)); }
		FMindLeaves ShaderData(const FString& Key) const { return FMindLeaves(Shaders->TryGetField(Key)); }
		FMindLeaves MaterialData(const FString& Key) const { return FMindLeaves(Materials->TryGetField(Key)); }
		FMindLeaves GlobalData() const { return FMindLeaves(MakeShared<FJsonValueObject>(Globals)); }

		void Mesh(const FString& Key, FMindLeaves Data)
		{
			Name = TEXT("SM_") + Key;
			const FFacts* Actual = Facts(Key);
			if (!Actual)
			{
				Fail(TEXT("não existe"));
				return;
			}
			Near(TEXT("triângulos"), Actual->Triangles, Data.Integer(TEXT("triangulos")), 0.0);
			Near(TEXT("canto de menor coordenada"), Actual->Box.Min, MindUnits::Position(Data.Vector(TEXT("min_m"))), 0.01);
			Near(TEXT("canto de maior coordenada"), Actual->Box.Max, MindUnits::Position(Data.Vector(TEXT("max_m"))), 0.01);
			Near(TEXT("canais de UV"), Actual->UvChannels, Data.Integer(TEXT("uvs")), 0.0);
			int32 Count = 0;
			for (; Data.Has(FString::Printf(TEXT("materiais.%d"), Count)); ++Count)
			{
				const FString Slot = Data.Text(FString::Printf(TEXT("materiais.%d"), Count));
				True(TEXT("parte ") + Slot, Actual->Slots.Contains(Slot));
			}
			Near(TEXT("quantidade de partes"), Actual->Slots.Num(), Count, 0.0);
			// malha sem cor nos vértices: os dois motores leem branco
			const bool bColored = Data.Has(TEXT("cor_media.0"));
			Near(TEXT("cor média dos vértices"), Actual->Color, bColored ? Data.Vector(TEXT("cor_media")) : FVector::OneVector, 0.002);
			if (!bColored)
			{
				Same(TEXT("sem cor nos vértices"), Data.Text(TEXT("cor_media")), FString());
			}
			True(TEXT("Nanite"), Actual->bNanite);
			Finish(Data);
		}

		/** Os valores padrão de um shader contra o material-mestre dele. */
		void Shader(const FString& Key, FMindLeaves Data)
		{
			Name = Key;
			const TArray<FString>* Assets = Masters.Find(Key);
			if (!Assets)
			{
				Fail(TEXT("sem material-mestre"));
				return;
			}
			for (const auto& Uniform : Shaders->GetObjectField(Key)->Values)
			{
				const FString Field(*Uniform.Key);
				if (Unused.Contains(Field) || IsReplaced(Key, Field))
				{
					Data.Drop(Field);
					continue;
				}
				const FString Type = Data.Text(Field + TEXT(".tipo"));
				const bool bColor = Data.Bool(Field + TEXT(".cor"));
				True(Field + TEXT(": só imagem pode ser cor ou não; vec4 é sempre cor e os outros, nunca"), Type == TEXT("sampler2D") || bColor == (Type == TEXT("vec4")));
				const FValue Value = Read(Data, Field + TEXT(".padrao"), Type, bColor);
				bool bFound = false;
				for (const FString& Asset : *Assets)
				{
					const UMaterial* Master = FindMaterial<UMaterial>(Asset);
					if (!Master)
					{
						Fail(TEXT("não existe ") + Asset);
					}
					else if (Type == TEXT("sampler2D"))
					{
						// a imagem do mestre é só um exemplo: no original não há padrão
						const UMaterialExpressionTextureSampleParameter2D* Node = Sampler(*Master, Pascal(Field));
						bFound |= Node != nullptr;
						// sem ela o mestre não compila, e tudo o que parte dele vira o material cinza do motor
						True(Field + TEXT(": a imagem de exemplo existe"), !Node || Node->Texture);
						Same(Field + TEXT(": imagem padrão"), Value.Image, FString());
						True(Field + TEXT(": leitura como cor"), !Node || (Node->SamplerType == SAMPLERTYPE_Color) == bColor);
					}
					else
					{
						bFound |= Compare(*Master, Field, Value);
						if (const int32* Index = PerActor.Find(Pascal(Field)))
						{
							Slot(*Master, Pascal(Field), *Index);
						}
					}
				}
				True(Field + TEXT(": nenhum material-mestre tem"), bFound);
			}
			Finish(Data);
		}

		void Material(const FString& Key, FMindLeaves Data)
		{
			Name = TEXT("MI_") + Key;
			const UMaterialInstanceConstant* Asset = FindMaterial<UMaterialInstanceConstant>(Name);
			if (!Asset)
			{
				Fail(TEXT("não existe"));
				return;
			}
			const FString Type = Data.Text(TEXT("tipo"));
			const FString Shader = Type == TEXT("ShaderMaterial") ? Data.Text(TEXT("shader")) : Type;
			const TSharedPtr<FJsonObject>* Uniforms = nullptr;
			const TArray<FString>* Assets = Masters.Find(Shader);
			if (!Assets || !Shaders->TryGetObjectField(Shader, Uniforms))
			{
				Fail(TEXT("shader desconhecido: ") + Shader);
				return;
			}
			const FString* Own = Worn.Contains(Key) ? Special.Find(Key) : nullptr;
			FString Expects = Own ? *Own : (*Assets)[0];
			if (Type == TEXT("StandardMaterial3D") && Common(*Asset, Data, Key == TEXT("eye")) && !Own)
			{
				Expects = TEXT("M_Cutout");
			}
			Same(TEXT("material-mestre"), GetNameSafe(Asset->Parent), Expects);
			if (Data.Has(TEXT("parametros.pal_color")))
			{
				Palette(*Asset->GetMaterial(), Data);
			}
			if (Data.Has(TEXT("parametros.use_palette")))
			{
				True(TEXT("paleta"), Data.Bool(TEXT("parametros.use_palette")));
			}
			Data.Drop(TEXT("parametros.tex_size"));

			TSet<FName> Expected;
			for (const auto& Uniform : (*Uniforms)->Values)
			{
				const FString Field(*Uniform.Key);
				const FString Path = TEXT("parametros.") + Field;
				if (!Unused.Contains(Field) && Data.Has(Path))
				{
					const FJsonObject& Info = *Uniform.Value->AsObject();
					Expected.Add(*Pascal(Field));
					True(Field + TEXT(": o material não tem"), Compare(*Asset, Field, Read(Data, Path, Info.GetStringField(TEXT("tipo")), Info.GetBoolField(TEXT("cor")))));
				}
			}
			// o resto vem do mestre, que tem os valores padrão: nada pode estar trocado aqui sem estar no JSON
			const auto Extra = [&](const auto& Parameters)
			{
				for (const auto& Parameter : Parameters)
				{
					// a trama do pano e o grão do couro só existem aqui
					const FString Changed = Parameter.ParameterInfo.Name.ToString();
					True(Changed + TEXT(": trocado sem estar no JSON"), Expected.Contains(Parameter.ParameterInfo.Name) || ((Own || Woven.Contains(Key)) && Changed.StartsWith(TEXT("Finish"))));
				}
			};
			Extra(Asset->ScalarParameterValues);
			Extra(Asset->VectorParameterValues);
			Extra(Asset->TextureParameterValues);
			Finish(Data);
		}

		void Global(FMindLeaves Data)
		{
			Name = TEXT("MPC_World");
			const UMaterialParameterCollection* Asset = MindAssets::Find<UMaterialParameterCollection>(MaterialFolder / Name);
			if (!Asset)
			{
				Fail(TEXT("não existe"));
				return;
			}
			for (const FString& Key : Data.Keys())
			{
				const FName Parameter(*Pascal(Key.RightChop(2)));
				const FCollectionScalarParameter* Found = Asset->ScalarParameters.FindByPredicate([&](const FCollectionScalarParameter& Other) { return Other.ParameterName == Parameter; });
				Near(Key, Found ? Found->DefaultValue : -1.0, Data.Number(Key), 1e-5);
			}
			// os vetores são nossos: chuva inclinada, ondas na água e gotas no herói (World/MindWeather)
			Near(TEXT("quantidade de valores"), Asset->ScalarParameters.Num(), Globals->Values.Num(), 0.0);
			Finish(Data);
		}

		/** As cores de uma classe de inimigo: pele tingida e pintada, olhos acesos. `Data` é a entrada dela em inimigos.json. */
		void EnemyClass(const FString& Key, FMindLeaves Data)
		{
			const FString Model = Data.Text(TEXT("model"));
			const FValue Tint = Read(Data, TEXT("tint"), TEXT("vec4"), false);
			const FValue PaintColor = Read(Data, TEXT("paint_color"), TEXT("vec4"), true);
			const FValue Eyes = Read(Data, TEXT("eye_color"), TEXT("vec4"), true);
			const double Paint = Data.Number(TEXT("paint"));
			for (const TCHAR* Slot : { Model.StartsWith(TEXT("ork")) ? TEXT("mon_orc") : TEXT("mon_goblin"), TEXT("mon_eye"), TEXT("mon_gear") })
			{
				Name = FString::Printf(TEXT("MI_%s_%s"), *Model, Slot);
				const UMaterialInstanceConstant* Asset = FindMaterial<UMaterialInstanceConstant>(Name);
				if (!Asset)
				{
					Fail(TEXT("não existe"));
					continue;
				}
				Classes.Add(Name);
				Same(TEXT("material de que ele parte"), GetNameSafe(Asset->Parent), FString(TEXT("MI_")) + Slot);
				float Painted = 0.0f;
				if (!Asset->GetScalarParameterValue(FName(TEXT("Paint")), Painted) || FString(Slot) == TEXT("mon_gear"))
				{
					FLinearColor Glow;
					True(TEXT("tem a cor dos olhos"), Asset->GetVectorParameterValue(FName(TEXT("GlowColor")), Glow));
					Near(TEXT("cor dos olhos"), Glow, Eyes.Vector, 1e-5);
					continue;
				}
				// a cor da classe é multiplicada pela do material antes de virar linear, como no original
				FMindLeaves Base = MaterialData(Slot);
				FValue Skin = Read(Base, TEXT("parametros.tint"), TEXT("vec4"), false);
				Near(TEXT("pintura"), Painted, Paint, 1e-5);
				FLinearColor Actual;
				Asset->GetVectorParameterValue(FName(TEXT("Tint")), Actual);
				Near(TEXT("cor da pele"), Actual, MindUnits::Color(Skin.Vector * Tint.Vector), 1e-4);
				Asset->GetVectorParameterValue(FName(TEXT("PaintColor")), Actual);
				Near(TEXT("cor da pintura"), Actual, PaintColor.Vector, 1e-5);
			}
		}

		/** Asset gerado que nenhum JSON pede mais. */
		void Leftovers(const FString& Folder, const FString& Prefix, const TSet<FString>& Expected)
		{
			Name = Folder;
			for (const FString& Asset : MindAssets::NamesIn(Folder))
			{
				True(TEXT("sobra ") + Asset, !Asset.StartsWith(Prefix) || Expected.Contains(Asset));
			}
		}

		TSharedPtr<FJsonObject> Meshes = FMindJson::Load(TEXT("malhas.json"));
		TSharedPtr<FJsonObject> Shaders = FMindJson::Load(TEXT("shaders.json"));
		TSharedPtr<FJsonObject> Materials = FMindJson::Load(TEXT("materiais.json"));
		TSharedPtr<FJsonObject> Globals = FMindJson::Load(TEXT("globais.json"));
		TSharedPtr<FJsonObject> Enemies = FMindJson::Load(TEXT("inimigos.json"));
		/** Materiais de praca.json, pelo nome curto. */
		TSet<FString> Used;
		/** Materiais dos personagens, das armas e dos bonecos. */
		TSet<FString> Worn;
		TSet<FString> Images;
		/** Materiais das classes de inimigo já conferidos. */
		TSet<FString> Classes;

	private:
		/** O que interessa de uma malha. Ler os vértices é lento, e o teste do teste confere cada malha dezenas de vezes. */
		struct FFacts
		{
			int32 Triangles = 0;
			int32 UvChannels = 0;
			FBox Box = FBox(ForceInit);
			FVector Color = FVector::ZeroVector;
			TArray<FString> Slots;
			bool bNanite = false;
		};

		/** Um valor do JSON, já no tipo do uniform. */
		struct FValue
		{
			FString Type;
			bool bColor = false;
			double Number = 0.0;
			FLinearColor Vector = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			FString Image;
		};

		const FFacts* Facts(const FString& Key)
		{
			if (const FFacts* Known = Measured.Find(Key))
			{
				return Known;
			}
			UStaticMesh* Asset = MindAssets::Find<UStaticMesh>(MeshFolder / TEXT("SM_") + Key);
			const FMeshDescription* Source = Asset ? Asset->GetMeshDescription(0) : nullptr;
			if (!Source)
			{
				return nullptr;
			}
			FFacts& Result = Measured.Add(Key);
			const FStaticMeshConstAttributes Attributes(*Source);
			Result.Triangles = Source->Triangles().Num();
			Result.UvChannels = Attributes.GetVertexInstanceUVs().GetNumChannels();
			Result.Box = Source->ComputeBoundingBox();
			const TVertexInstanceAttributesConstRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
			for (const FVertexInstanceID Corner : Source->VertexInstances().GetElementIDs())
			{
				// a cor que o material lê: a malha guarda a linear e o motor a passa para sRGB ao montar os vértices
				const FVector4f& Color = Colors[Corner];
				Result.Color += FVector(Encode(Color.X), Encode(Color.Y), Encode(Color.Z));
			}
			Result.Color /= FMath::Max(1, Source->VertexInstances().Num());
			for (const FStaticMaterial& Part : Asset->GetStaticMaterials())
			{
				Result.Slots.Add(Part.MaterialSlotName.ToString());
			}
			Result.bNanite = Asset->GetNaniteSettings().bEnabled && Asset->HasValidNaniteData();
			return &Result;
		}

		/** As cores vêm como {r, g, b, a, hex} em materiais.json e como lista em shaders.json. */
		FValue Read(FMindLeaves& Data, const FString& Key, const FString& Type, bool bColor)
		{
			FValue Value;
			Value.Type = Type;
			Value.bColor = bColor;
			if (Type == TEXT("sampler2D"))
			{
				Value.Image = Data.Text(Key);
			}
			else if (Type == TEXT("float"))
			{
				Value.Number = Data.Number(Key);
			}
			else if (Type == TEXT("bool"))
			{
				Value.Number = Data.Bool(Key) ? 1.0 : 0.0;
			}
			else if (Type == TEXT("vec2") || Type == TEXT("vec3") || Type == TEXT("vec4"))
			{
				const bool bNamed = Data.Has(Key + TEXT(".hex"));
				for (int32 Channel = 0; Channel < FCString::Atoi(*Type.RightChop(3)); ++Channel)
				{
					Value.Vector.Component(Channel) = Data.Number(Key + TEXT(".") + (bNamed ? FString::Chr(TEXT("rgba")[Channel]) : FString::FromInt(Channel)));
				}
				if (bNamed)
				{
					const auto Byte = [&Value](int32 Channel) { return uint8(FMath::Clamp(FMath::RoundToInt32(Value.Vector.Component(Channel) * 255.0f), 0, 255)); };
					Same(Key + TEXT(" em hexadecimal"), FColor(Byte(0), Byte(1), Byte(2), Byte(3)).ToHex().ToLower(), Data.Text(Key + TEXT(".hex")));
				}
				if (bColor)
				{
					Value.Vector = MindUnits::Color(Value.Vector);
				}
			}
			else
			{
				Fail(Key + TEXT(": tipo desconhecido ") + Type);
			}
			return Value;
		}

		/** Falso se o material não tem o parâmetro. */
		bool Compare(const UMaterialInterface& Asset, const FString& Uniform, const FValue& Value)
		{
			const FName Parameter(*Pascal(Uniform));
			if (Value.Type == TEXT("sampler2D"))
			{
				UTexture* Image = nullptr;
				if (!Asset.GetTextureParameterValue(Parameter, Image) || !Image)
				{
					return false;
				}
				Same(Uniform, Image->GetPathName(), TextureAsset(Value.Image));
				True(Uniform + TEXT(": arquivo de imagem do projeto original"), Value.Image.StartsWith(TEXT("res://assets/")) && (Value.Image.EndsWith(TEXT(".png")) || Value.Image.EndsWith(TEXT(".jpg"))));
				Texture(*Image, Uniform, Value.bColor);
				return true;
			}
			if (Value.Type.StartsWith(TEXT("vec")))
			{
				FLinearColor Actual;
				if (!Asset.GetVectorParameterValue(Parameter, Actual))
				{
					return false;
				}
				Near(Uniform, Actual, Value.Vector, 1e-5);
				return true;
			}
			float Actual = 0.0f;
			if (!Asset.GetScalarParameterValue(Parameter, Actual))
			{
				return false;
			}
			Near(Uniform, Actual, Value.Number, 1e-5);
			return true;
		}

		/** Só as imagens de cor são sRGB. As normais do original são OpenGL: a Unreal espera o verde ao contrário. */
		void Texture(const UTexture& Image, const FString& Uniform, bool bColor)
		{
			Images.Add(Image.GetName());
			const bool bNormal = Uniform.Contains(TEXT("normal"));
			const bool bMask = Uniform == TEXT("arm_tex") || Uniform.EndsWith(TEXT("orm_tex")) || Uniform == TEXT("detail_orm");
			const TextureCompressionSettings Compression = bNormal ? TC_Normalmap : bMask ? TC_Masks : Uniform == TEXT("ripple_tex") ? TC_VectorDisplacementmap : TC_BC7;
			True(Image.GetName() + TEXT(": espaço de cor"), bool(Image.SRGB) == bColor);
			True(Image.GetName() + TEXT(": verde invertido"), bool(Image.bFlipGreenChannel) == bNormal);
			True(Image.GetName() + TEXT(": compressão"), Image.CompressionSettings == Compression);
			True(Image.GetName() + TEXT(": imagem de origem"), Image.Source.IsValid());
		}

		/** Valor que cada ator passa ao material: a posição tem de ser a mesma nos dois lados. */
		void Slot(const UMaterial& Master, const FString& Parameter, int32 Index)
		{
			for (const TObjectPtr<UMaterialExpression>& Expression : Master.GetExpressions())
			{
				if (const UMaterialExpressionScalarParameter* Scalar = Cast<UMaterialExpressionScalarParameter>(Expression); Scalar && Scalar->ParameterName == *Parameter)
				{
					True(Parameter + TEXT(": posição nos dados do ator"), Scalar->bUseCustomPrimitiveData && Scalar->PrimitiveDataIndex == Index);
				}
				if (const UMaterialExpressionVectorParameter* Vector = Cast<UMaterialExpressionVectorParameter>(Expression); Vector && Vector->ParameterName == *Parameter)
				{
					True(Parameter + TEXT(": posição nos dados do ator"), Vector->bUseCustomPrimitiveData && Vector->PrimitiveDataIndex == Index);
				}
			}
		}

		/** As 16 cores e superfícies de uma paleta ficam escritas no código do material-mestre. */
		void Palette(const UMaterial& Master, FMindLeaves& Data)
		{
			TArray<double> Written;
			for (const TObjectPtr<UMaterialExpression>& Expression : Master.GetExpressions())
			{
				if (const UMaterialExpressionCustom* Node = Cast<UMaterialExpressionCustom>(Expression); Node && Node->Description == TEXT("Paleta"))
				{
					FRegexMatcher Row(FRegexPattern(TEXT("float4\\(([^)]*)\\)")), Node->Code);
					while (Row.FindNext())
					{
						TArray<FString> Numbers;
						Row.GetCaptureGroup(1).ParseIntoArray(Numbers, TEXT(","));
						Algo::Transform(Numbers, Written, [](const FString& Number) { return FCString::Atod(*Number); });
					}
				}
			}
			if (Written.Num() != 2 * 16 * 4)
			{
				Fail(FString::Printf(TEXT("paleta com %d números"), Written.Num()));
				Data.Drop(TEXT("parametros.pal_color"));
				Data.Drop(TEXT("parametros.pal_mr"));
				return;
			}
			for (int32 Index = 0; Index < 16; ++Index)
			{
				const auto Row = [&](int32 First) { return FLinearColor(Written[First], Written[First + 1], Written[First + 2], Written[First + 3]); };
				const FString Color = FString::Printf(TEXT("parametros.pal_color.%d"), Index);
				const FString Surface = FString::Printf(TEXT("parametros.pal_mr.%d"), Index);
				Near(Color, Row(Index * 4), Read(Data, Color, TEXT("vec4"), true).Vector, 1e-5);
				Near(Surface, Row(64 + Index * 4), Read(Data, Surface, TEXT("vec4"), false).Vector, 1e-5);
			}
		}

		/** O que o material comum da Godot diz fora dos parâmetros. Devolve se ele recorta pelo alfa. `bSolid`: pede recorte, mas a imagem não tem furo. */
		bool Common(const UMaterialInstanceConstant& Asset, FMindLeaves& Data, bool bSolid)
		{
			const auto Option = [&](const TCHAR* Key)
			{
				// nos dois casos, 2 é o único valor diferente do padrão que a praça usa
				const FString Path = FString(TEXT("parametros.")) + Key;
				const bool bSet = Data.Has(Path);
				True(Path + TEXT(" conhecido"), !bSet || Data.Integer(Path) == 2);
				return bSet;
			};
			const bool bCutout = Option(TEXT("transparency")) && !bSolid;
			const bool bBothSides = Option(TEXT("cull_mode"));
			const bool bNormal = Data.Has(TEXT("parametros.normal_enabled")) && Data.Bool(TEXT("parametros.normal_enabled"));
			UTexture* Normal = nullptr;
			True(TEXT("recorte pelo alfa"), Asset.GetBlendMode() == (bCutout ? BLEND_Masked : BLEND_Opaque));
			const FString Threshold = TEXT("parametros.alpha_scissor_threshold");
			const double Clip = Data.Has(Threshold) ? Data.Number(Threshold) : 0.5;
			Near(TEXT("alfa em que recorta"), Asset.GetOpacityMaskClipValue(), bCutout ? Clip : Asset.GetOpacityMaskClipValue(), 1e-5);
			True(TEXT("dos dois lados"), Asset.IsTwoSided() == bBothSides);
			True(TEXT("usa a normal"), Asset.GetTextureParameterValue(FName(TEXT("NormalTexture")), Normal) == bNormal);
			return bCutout;
		}

		static const UMaterialExpressionTextureSampleParameter2D* Sampler(const UMaterial& Master, const FString& Parameter)
		{
			for (const TObjectPtr<UMaterialExpression>& Expression : Master.GetExpressions())
			{
				const UMaterialExpressionTextureSampleParameter2D* Node = Cast<UMaterialExpressionTextureSampleParameter2D>(Expression);
				if (Node && Node->ParameterName == *Parameter)
				{
					return Node;
				}
			}
			return nullptr;
		}

		TMap<FString, FFacts> Measured;
	};

	/** Nomes das entradas de um JSON, para percorrer sem segurar referências a ele. */
	TArray<FString> KeysOf(const FJsonObject& Json)
	{
		TArray<FString> Keys;
		for (const auto& Pair : Json.Values)
		{
			Keys.Add(FString(*Pair.Key));
		}
		return Keys;
	}
}

/** As 38 malhas de malhas.json, medidas nos arquivos que as trouxeram, contra as importadas. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaMeshesTest, "ProjetoMind.Praca.Malhas", MindArtFlags)
bool FMindPlazaMeshesTest::RunTest(const FString&)
{
	FArtCheck Check;
	// o feixe falso dos postes e o plano do chão nascem no script de importação; o teste dos objetos confere o tamanho deles
	TSet<FString> Expected = { TEXT("SM_light_cone"), TEXT("SM_ground_plane") };
	for (const FString& Key : KeysOf(*Check.Meshes))
	{
		Check.Mesh(Key, Check.MeshData(Key));
		Expected.Add(TEXT("SM_") + Key);
	}
	Check.Leftovers(MeshFolder, TEXT("SM_"), Expected);
	Check.Report(*this);
	TestEqual(TEXT("malhas"), Expected.Num(), 40);
	AddInfo(FString::Printf(TEXT("%d valores conferidos"), Check.NumValues));
	return true;
}

/** Shaders, materiais e texturas que a praça usa. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaMaterialsTest, "ProjetoMind.Praca.Materiais", MindArtFlags)
bool FMindPlazaMaterialsTest::RunTest(const FString&)
{
	FArtCheck Check;
	for (const FString& Key : KeysOf(*Check.Shaders))
	{
		Check.Shader(Key, Check.ShaderData(Key));
	}
	// o céu está no ambiente, e não em materiais.json; ele usa só valores padrão
	TSet<FString> Expected = { TEXT("MI_sky") };
	TestEqual(TEXT("céu com o material-mestre dele"), GetNameSafe(LoadObject<UMaterialInstanceConstant>(nullptr, *(MaterialFolder / TEXT("MI_sky.MI_sky")))->Parent), FString(TEXT("M_Sky")));
	for (const FString& Key : KeysOf(*Check.Materials))
	{
		if (Check.Used.Contains(Key))
		{
			Check.Material(Key, Check.MaterialData(Key));
			Expected.Add(TEXT("MI_") + Key);
		}
	}
	TestEqual(TEXT("materiais da praça, todos em materiais.json"), Expected.Num(), Check.Used.Num() + 1);
	Check.Global(Check.GlobalData());
	Check.Leftovers(MaterialFolder, TEXT("MI_"), Expected);
	// os bonecos usam seis imagens da pasta da praça
	for (const FString& Key : Check.Worn)
	{
		Check.Material(Key, Check.MaterialData(Key));
	}
	// o mapa de alturas da chuva não vem de arquivo nenhum: MindRainMapTest confere
	Check.Images.Add(TEXT("T_plaza_heights"));
	Check.Leftovers(TextureFolder, TEXT("T_"), Check.Images);
	Check.Report(*this);
	AddInfo(FString::Printf(TEXT("%d valores conferidos em %d materiais e %d texturas"), Check.NumValues, Check.Used.Num() + Check.Worn.Num(), Check.Images.Num()));
	return true;
}

/** Os materiais dos personagens, das armas, dos bonecos e do portão, e os de cada classe de inimigo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindCharacterMaterialsTest, "ProjetoMind.Personagens.Materiais", MindArtFlags)
bool FMindCharacterMaterialsTest::RunTest(const FString&)
{
	FArtCheck Check;
	TSet<FString> Expected;
	for (const FString& Key : Check.Worn)
	{
		Check.Material(Key, Check.MaterialData(Key));
		Expected.Add(TEXT("MI_") + Key);
	}
	TestEqual(TEXT("materiais"), Expected.Num(), 25);
	// a cor das runas de cada foco do mago: ProjetoMind.Personagens.Modelos confere
	Expected.Append({ TEXT("MI_cajado_weapon"), TEXT("MI_anel_weapon"), TEXT("MI_luva_weapon") });
	for (const FString& Key : KeysOf(*Check.Enemies))
	{
		Check.EnemyClass(Key, FMindLeaves(Check.Enemies->TryGetField(Key)));
	}
	TestEqual(TEXT("materiais das classes"), Check.Classes.Num(), 18);
	Check.Leftovers(CharacterFolder / TEXT("Materials"), TEXT("MI_"), Expected.Union(Check.Classes));
	Check.Leftovers(CharacterFolder / TEXT("Textures"), TEXT("T_"), Check.Images);
	Check.Report(*this);
	AddInfo(FString::Printf(TEXT("%d valores conferidos em %d texturas"), Check.NumValues, Check.Images.Num()));
	return true;
}

/** Teste do teste: com um único valor do JSON trocado por vez, a comparação tem de reclamar todas as vezes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaArtSensitivityTest, "ProjetoMind.Praca.PercebeCadaValorDaArte", MindArtFlags)
bool FMindPlazaArtSensitivityTest::RunTest(const FString&)
{
	FArtCheck Check;
	const auto Never = [](const FString&) { return false; };
	const auto Discarded = [](const FString& Key)
	{
		FString Field = Key;
		Field.RemoveFromStart(TEXT("parametros."));
		Field.Split(TEXT("."), &Field, nullptr);
		return Unused.Contains(Field) && !Key.StartsWith(TEXT("parametros.use_palette"));
	};
	int32 Changed = 0;
	for (const FString& Key : KeysOf(*Check.Meshes))
	{
		Changed += Check.TryEachValue(*this, Key, Check.MeshData(Key), [&](const FMindLeaves& Wrong) { Check.Mesh(Key, Wrong); }, Never);
	}
	for (const FString& Key : KeysOf(*Check.Shaders))
	{
		Changed += Check.TryEachValue(*this, Key, Check.ShaderData(Key), [&](const FMindLeaves& Wrong) { Check.Shader(Key, Wrong); }, [&](const FString& Leaf)
		{
			FString Field;
			return Discarded(Leaf) || (Leaf.Split(TEXT("."), &Field, nullptr) && IsReplaced(Key, Field));
		});
	}
	for (const FString& Key : Check.Used.Union(Check.Worn))
	{
		Changed += Check.TryEachValue(*this, Key, Check.MaterialData(Key), [&](const FMindLeaves& Wrong) { Check.Material(Key, Wrong); }, Discarded);
	}
	Changed += Check.TryEachValue(*this, TEXT("globais"), Check.GlobalData(), [&](const FMindLeaves& Wrong) { Check.Global(Wrong); }, Never);
	TestTrue(TEXT("trocou valores"), Changed > 1000);
	AddInfo(FString::Printf(TEXT("%d valores trocados, um por vez"), Changed));
	return true;
}

#endif
