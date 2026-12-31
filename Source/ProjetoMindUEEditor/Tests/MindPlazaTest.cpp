#include "Components/BoxReflectionCaptureComponent.h"
#include "Components/BrushComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MindUnits.h"
#include "Engine/BlockingVolume.h"
#include "Engine/BoxReflectionCapture.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerStart.h"
#include "Import/MindJson.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "Tests/MindCheck.h"
#include "Tests/MindPlaza.h"
#include "World/MindDummySpawn.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindPlazaFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Objetos do JSON que não viram ator. Os grupos são pastas do nível. */
	const TMap<FString, FString> WithoutActor = {
		{ TEXT("Cenario"), TEXT("Node3D") },
		{ TEXT("Aderecos"), TEXT("Node3D") },
		{ TEXT("Luzes"), TEXT("Node3D") },
		{ TEXT("Marcadores"), TEXT("Node3D") },
		{ TEXT("Colisao"), TEXT("StaticBody3D") },
		{ TEXT("Colisao8"), TEXT("StaticBody3D") },
		{ TEXT("Colisao24"), TEXT("StaticBody3D") },
		// a chuva e os respingos são um ator só, `Ambiente/Chuva`
		{ TEXT("Chuva"), TEXT("MultiMeshInstance3D") },
		{ TEXT("Respingos"), TEXT("MultiMeshInstance3D") },
	};

	/** Valores de praca_extra.json que não têm o que conferir no nível. */
	const TMap<FString, FString> WithoutPlace = {
		{ TEXT("lod_bias"), TEXT("o Nanite escolhe o detalhe sozinho") },
		{ TEXT("shadow_blur"), TEXT("a penumbra sai do tamanho da fonte de luz") },
		{ TEXT("shadow_caster_mask"), TEXT("vale do outro lado: as peças da camada 2 não fazem sombra") },
		{ TEXT("directional_shadow_max_distance"), TEXT("os mapas de sombra virtuais cobrem a vista toda") },
		{ TEXT("directional_shadow_mode"), TEXT("os mapas de sombra virtuais cobrem a vista toda") },
		{ TEXT("directional_shadow_split_1"), TEXT("os mapas de sombra virtuais cobrem a vista toda") },
		{ TEXT("sky_mode"), TEXT("o céu é um material e não lê as luzes") },
		{ TEXT("ambient_mode"), TEXT("a captura só entra se o Lumen estiver desligado") },
		{ TEXT("box_projection"), TEXT("a captura em caixa já projeta assim") },
		{ TEXT("cull_mask"), TEXT("a captura só entra se o Lumen estiver desligado") },
		{ TEXT("max_distance"), TEXT("a captura só entra se o Lumen estiver desligado") },
		{ TEXT("mesh_lod_threshold"), TEXT("o Nanite escolhe o detalhe sozinho") },
	};

	/** Valor que o nível não tem como mostrar. A chuva e os respingos nem existem ainda. */
	bool HasNoPlace(const FString& Object, const FString& Key)
	{
		return WithoutPlace.Contains(Key) || (WithoutActor.FindRef(Object) == TEXT("MultiMeshInstance3D"));
	}

	/** Compara o nível com praca.json e praca_extra.json, um objeto por vez. */
	class FPlazaCheck : public FMindCheck
	{
	public:
		explicit FPlazaCheck(const UWorld* World)
		{
			Actors = MindPlaza::Actors(World, Errors);
			const TSharedPtr<FJsonObject> Plaza = FMindJson::Load(TEXT("praca.json"));
			for (const TSharedPtr<FJsonValue>& Object : Plaza->GetArrayField(TEXT("objetos")))
			{
				Objects.Add(Object->AsObject()->GetStringField(TEXT("nome")), Object);
			}
			Extra = FMindJson::Load(TEXT("praca_extra.json"));
			const TSharedPtr<FJsonObject> Ours = FMindJson::Load(TEXT("praca_ajustes.json"));
			Moved = Ours->GetObjectField(TEXT("mudou_de_lugar_cm"));
			Reshaped = Ours->GetObjectField(TEXT("outra_forma"));
			Meshes = FMindJson::Load(TEXT("malhas.json"));
			const TSharedPtr<FJsonObject> Lighting = FMindJson::Load(TEXT("iluminacao.json"));
			Reference = Lighting->GetObjectField(TEXT("referencia_m"));
			Soft = Lighting->GetObjectField(TEXT("queda_suave"));
			FogBoost = Lighting->GetObjectField(TEXT("reforco_na_neblina"));
			Shades = Lighting->GetObjectField(TEXT("sombra_a_mais_e_tamanho_cm"));
			Shine = Lighting->GetObjectField(TEXT("brilho_no_molhado"));
		}

		FMindLeaves DataOf(const FString& Key) const { return FMindLeaves(Objects.FindRef(Key)); }
		FMindLeaves ExtraOf(const FString& Key) const { return FMindLeaves(Extra->TryGetField(Key)); }

		/** Medida do original que praca_ajustes.json troca. */
		bool IsReplaced(const FString& Object, const FString& Key) const
		{
			return Reshaped->HasField(Object) && Key.StartsWith(TEXT("colisao.")) && Key != TEXT("colisao.forma") && Key != TEXT("colisao.camadas");
		}

		void Check(FMindLeaves Data, FMindLeaves More)
		{
			Name = Data.Text(TEXT("nome"));
			const FString Type = Data.Text(TEXT("tipo"));
			const FVector Position = Data.Vector(TEXT("unreal.pos_cm"));
			const FQuat Rotation = Data.Quat(TEXT("unreal.quat_xyzw"));
			const FVector Scale = Data.Vector(TEXT("unreal.escala"));
			const FQuat Source = Data.Quat(TEXT("godot.quat_xyzw"));
			Near(TEXT("posição nos dois sistemas"), MindUnits::Position(Data.Vector(TEXT("godot.pos"))), Position, 0.01);
			Near(TEXT("rotação nos dois sistemas"), MindUnits::Rotation(Source), Rotation, 1e-5);
			Near(TEXT("escala nos dois sistemas"), MindUnits::Scale(Data.Vector(TEXT("godot.escala"))), Scale, 1e-5);

			const FVector Place = Moved->HasField(Name) ? FMindLeaves(MakeShared<FJsonValueObject>(Moved)).Vector(Name) : Position;
			AActor* Actor = Actors.FindRef(Name);
			if (const FString* Expected = WithoutActor.Find(Name))
			{
				Same(TEXT("tipo"), Type, *Expected);
				Near(TEXT("grupo na origem"), Position, FVector::ZeroVector, 0.0);
				Near(TEXT("grupo sem giro"), Rotation, FQuat::Identity, 0.0);
				Near(TEXT("grupo sem escala"), Scale, FVector::OneVector, 0.0);
				Body(Data, More);
			}
			else if (!Actor)
			{
				Fail(TEXT("não está no nível"));
				return;
			}
			else
			{
				// no JSON, a posição do início do jogador é a dos pés; na Unreal, é o centro da cápsula
				const APlayerStart* Start = Cast<APlayerStart>(Actor);
				const FVector ToFeet(0.0, 0.0, Start ? Start->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0);
				Near(TEXT("posição"), Actor->GetActorLocation() - ToFeet, Place, 0.01);
				Hierarchy(*Actor);
				for (int32 Index = 0; Data.Has(FString::Printf(TEXT("grupos.%d"), Index)); ++Index)
				{
					const FString Group = Data.Text(FString::Printf(TEXT("grupos.%d"), Index));
					True(TEXT("grupo ") + Group, Actor->ActorHasTag(*Group));
				}
				FVector ExpectedScale = Scale;
				if (Type == TEXT("MeshInstance3D"))
				{
					Near(TEXT("rotação"), Actor->GetActorQuat(), Rotation, 1e-4);
					Mesh(Cast<AStaticMeshActor>(Actor), Data, More, ExpectedScale);
				}
				else if (Type == TEXT("CollisionShape3D"))
				{
					Near(TEXT("rotação"), Actor->GetActorQuat(), Rotation, 1e-4);
					Collision(Cast<ABlockingVolume>(Actor), Data, FTransform(Rotation, Place, Scale));
				}
				else if (Type == TEXT("ReflectionProbe"))
				{
					Near(TEXT("rotação"), Actor->GetActorQuat(), Rotation, 1e-4);
					Probe(Cast<ABoxReflectionCapture>(Actor), More, ExpectedScale);
				}
				else
				{
					// luzes e marcadores: a frente é a da Unreal, +X
					Near(TEXT("direção"), Actor->GetActorForwardVector(), Data.Vector(TEXT("unreal.direcao")), 1e-4);
					Near(TEXT("giro em volta da direção"), Actor->GetActorQuat(), MindUnits::LookRotation(Source).Quaternion(), 1e-4);
					if (Type == TEXT("Marker3D"))
					{
						Marker(*Actor, Data);
					}
					else
					{
						Light(*Actor, Type, Data, More);
					}
				}
				Near(TEXT("escala"), Actor->GetActorScale3D(), ExpectedScale, 1e-4);
			}

			for (const FString& Key : More.Keys())
			{
				NumSkipped += HasNoPlace(Name, Key) ? More.Drop(Key) : 0;
			}
			for (const FString& Key : Data.Keys())
			{
				NumSkipped += IsReplaced(Name, Key) ? Data.Drop(Key) : 0;
			}
			Finish(Data);
			Finish(More);
		}

		TMap<FString, AActor*> Actors;
		TMap<FString, TSharedPtr<FJsonValue>> Objects;
		TSharedPtr<FJsonObject> Extra;
		/** De praca_ajustes.json: o que não está onde o original o põe. */
		TSharedPtr<FJsonObject> Moved;
		TSharedPtr<FJsonObject> Reshaped;
		/** De iluminacao.json: distância de referência, expoente da queda e reforço na neblina de cada tipo de luz. */
		TSharedPtr<FJsonObject> Reference;
		TSharedPtr<FJsonObject> Soft;
		TSharedPtr<FJsonObject> FogBoost;
		TSharedPtr<FJsonObject> Shades;
		TSharedPtr<FJsonObject> Shine;

	private:
		void Channels(const FLightingChannels& Actual, bool bFirst, bool bSecond)
		{
			True(TEXT("canais de luz"), bool(Actual.bChannel0) == bFirst && bool(Actual.bChannel1) == bSecond && !Actual.bChannel2);
		}

		void Hierarchy(const AActor& Actor)
		{
			FString Parent, Leaf;
			Name.Split(TEXT("/"), &Parent, &Leaf, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			const AActor* Expected = Parent.IsEmpty() ? nullptr : Actors.FindRef(Parent);
			True(TEXT("preso ao objeto de cima"), Actor.GetAttachParentActor() == Expected);
			if (!Expected)
			{
				Same(TEXT("pasta"), Actor.GetFolderPath().ToString(), Parent.IsEmpty() ? FString(TEXT("Praca")) : TEXT("Praca/") + Parent);
			}
		}

		/** Os corpos do original só dizem as camadas; cada forma dentro deles tem de seguir. */
		void Body(FMindLeaves& Data, FMindLeaves& More)
		{
			if (!Data.Has(TEXT("camadas")))
			{
				return;
			}
			const int32 Layers = Data.Integer(TEXT("camadas"));
			if (More.Has(TEXT("collision_layer")))
			{
				Near(TEXT("camadas nos dois arquivos"), More.Number(TEXT("collision_layer")), Layers, 0.0);
			}
			int32 Shapes = 0;
			for (const TPair<FString, AActor*>& Pair : Actors)
			{
				if (Pair.Key.StartsWith(Name + TEXT("/")))
				{
					++Shapes;
					Responses(Cast<ABlockingVolume>(Pair.Value), Layers, Pair.Key);
				}
			}
			True(TEXT("corpo com formas"), Shapes > 0);
		}

		/** Camadas do original: 1 = mundo, 8 = câmera, 16 = parede em que dá para se agarrar. */
		void Responses(const ABlockingVolume* Volume, int32 Layers, const FString& Shape)
		{
			if (!Volume)
			{
				Fail(TEXT("não é um volume de colisão"));
				return;
			}
			const UBrushComponent* Brush = Volume->GetBrushComponent();
			const auto Blocks = [Brush](ECollisionChannel Channel) { return Brush->GetCollisionResponseToChannel(Channel) == ECR_Block; };
			True(TEXT("colisão ligada"), Brush->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
			// na guia e na escadaria se anda numa rampa invisível; os corpos caídos e os pés ficam no que se vê
			const bool bRamp = Shape.StartsWith(TEXT("Colisao/RampaMeioFio")) || Shape == TEXT("Colisao/Escadaria");
			True(TEXT("segura os corpos (camada 1)"), Blocks(ECC_Pawn) == bool(Layers & 1) && Blocks(ECC_Visibility) == bool(Layers & 1));
			True(TEXT("segura os caídos e os pés"), Blocks(ECC_PhysicsBody) == (bool(Layers & 1) && !bRamp) && Blocks(ECC_WorldStatic) == (bool(Layers & 1) && !bRamp));
			True(TEXT("segura a câmera (camada 8)"), Blocks(ECC_Camera) == bool(Layers & 8));
			True(TEXT("parede agarrável (camada 16)"), Blocks(ECC_GameTraceChannel1) == bool(Layers & 16));
			True(TEXT("camadas conhecidas"), (Layers & ~(1 | 8 | 16)) == 0);
		}

		void Collision(const ABlockingVolume* Volume, FMindLeaves& Data, const FTransform& Transform)
		{
			Responses(Volume, Data.Integer(TEXT("colisao.camadas")), Name);
			const UBodySetup* Setup = Volume ? Volume->GetBrushComponent()->BrushBodySetup : nullptr;
			if (!Setup || Setup->AggGeom.ConvexElems.Num() != 1 || Setup->AggGeom.GetElementCount() != 1)
			{
				Fail(TEXT("não é um sólido convexo só"));
				return;
			}
			// os vértices que a física usa, já no mundo
			TArray<FVector> Points = Setup->AggGeom.ConvexElems[0].VertexData;
			for (FVector& Point : Points)
			{
				Point = Volume->GetBrushComponent()->GetComponentTransform().TransformPosition(Point);
			}
			TArray<FVector> Expected;
			const FString Shape = Data.Text(TEXT("colisao.forma"));
			const bool bOurs = Reshaped->HasField(Name);
			FMindLeaves Ours(bOurs ? Reshaped->TryGetField(Name) : nullptr);
			if (Shape == TEXT("BoxShape3D"))
			{
				const FVector Size = Data.Vector(TEXT("colisao.unreal_tamanho_cm"));
				Near(TEXT("tamanho nos dois sistemas"), MindUnits::Scale(Data.Vector(TEXT("colisao.tamanho_m"))) * MindUnits::CmPerMeter, Size, 0.01);
				for (int32 Corner = 0; Corner < 8; ++Corner)
				{
					Expected.Add(Size * 0.5 * FVector(Corner & 1 ? 1.0 : -1.0, Corner & 2 ? 1.0 : -1.0, Corner & 4 ? 1.0 : -1.0));
				}
			}
			else if (Shape == TEXT("ConvexPolygonShape3D"))
			{
				FMindLeaves& From = bOurs ? Ours : Data;
				const TCHAR* const List = bOurs ? TEXT("pontos") : TEXT("colisao.pontos");
				for (int32 Index = 0; From.Has(FString::Printf(TEXT("%s.%d.0"), List, Index)); ++Index)
				{
					Expected.Add(MindUnits::Position(From.Vector(FString::Printf(TEXT("%s.%d"), List, Index))));
				}
			}
			else if (Shape == TEXT("CylinderShape3D"))
			{
				const double Radius = Data.Number(TEXT("colisao.raio_m")) * MindUnits::CmPerMeter;
				const double Height = Data.Number(TEXT("colisao.altura_m")) * MindUnits::CmPerMeter;
				constexpr int32 Sides = 24;
				for (int32 Corner = 0; Corner < Sides * 2; ++Corner)
				{
					const double Angle = UE_DOUBLE_TWO_PI * (Corner / 2) / Sides;
					Expected.Add(FVector(Radius * FMath::Sin(Angle), Radius * FMath::Cos(Angle), (Corner & 1 ? 0.5 : -0.5) * Height));
				}
				// a física às vezes acrescenta um ou dois pontos no meio de uma face; na superfície, eles não mudam a forma
				Points.RemoveAll([&](const FVector& Point)
				{
					const FVector Local = Transform.InverseTransformPosition(Point);
					const bool bInside = Local.Size2D() <= Radius + 0.05 && FMath::Abs(Local.Z) <= Height / 2.0 + 0.05;
					const bool bOnCap = FMath::Abs(Local.Z) >= Height / 2.0 - 0.05;
					const bool bOnWall = Local.Size2D() >= Radius * FMath::Cos(UE_DOUBLE_PI / Sides) - 0.05;
					return bInside && (bOnCap || bOnWall) && !Expected.ContainsByPredicate([&Local](const FVector& Other) { return Other.Equals(Local, 0.05); });
				});
			}
			else
			{
				Fail(TEXT("forma desconhecida: ") + Shape);
			}
			if (Expected.Num() > 0)
			{
				const auto Among = [](const TArray<FVector>& List, const FVector& Point) { return List.ContainsByPredicate([&Point](const FVector& Other) { return Other.Equals(Point, 0.05); }); };
				for (const FVector& Point : Expected)
				{
					const FVector World = Transform.TransformPosition(Point);
					True(TEXT("falta o vértice ") + World.ToString(), Among(Points, World));
				}
				for (const FVector& Point : Points)
				{
					const FVector Local = Transform.InverseTransformPosition(Point);
					True(TEXT("vértice que não é da forma: ") + Local.ToString(), Among(Expected, Local));
				}
			}

			// e a forma existe mesmo na cena da física
			FVector Center = FVector::ZeroVector;
			for (const FVector& Point : Points)
			{
				Center += Point / Points.Num();
			}
			True(TEXT("corpo na cena da física"), const_cast<UBrushComponent*>(Volume->GetBrushComponent())->OverlapComponent(Center, FQuat::Identity, FCollisionShape::MakeSphere(0.5f)));
		}

		void Mesh(const AStaticMeshActor* Actor, FMindLeaves& Data, FMindLeaves& More, FVector& Scale)
		{
			const UStaticMeshComponent* Component = Actor ? Actor->GetStaticMeshComponent() : nullptr;
			const UStaticMesh* Asset = Component ? Component->GetStaticMesh() : nullptr;
			if (!Asset)
			{
				Fail(TEXT("sem malha"));
				return;
			}
			const FString Key = Data.Text(TEXT("malha"));
			const TMap<FString, FString> Primitives = { { TEXT("PlaneMesh"), TEXT("SM_ground_plane") }, { TEXT("QuadMesh"), TEXT("Plane") }, { TEXT("CylinderMesh"), TEXT("SM_light_cone") } };
			const FString* Primitive = Primitives.Find(Key);
			Same(TEXT("malha"), Asset->GetName(), Primitive ? *Primitive : TEXT("SM_") + Key);

			const FVector Local = Asset->GetBoundingBox().GetSize();
			if (Data.Has(TEXT("tamanho_m")))
			{
				// largura e fundo, em X e Y; a malha do motor é um quadrado de 1 m
				const FVector2D Size(Data.Number(TEXT("tamanho_m.0")), Data.Number(TEXT("tamanho_m.1")));
				Scale *= FVector(Size * MindUnits::CmPerMeter / FVector2D(Local), 1.0);
			}
			if (Data.Has(TEXT("cilindro_m")))
			{
				const double Top = Data.Number(TEXT("cilindro_m.0")) * MindUnits::CmPerMeter;
				const double Bottom = Data.Number(TEXT("cilindro_m.1")) * MindUnits::CmPerMeter;
				const double Height = Data.Number(TEXT("cilindro_m.2")) * MindUnits::CmPerMeter;
				Near(TEXT("tamanho do feixe"), Local, FVector(Bottom * 2.0, Bottom * 2.0, Height), 0.1);
				double Highest = 0.0;
				const TVertexAttributesConstRef<FVector3f> Vertices = FStaticMeshConstAttributes(*Asset->GetMeshDescription(0)).GetVertexPositions();
				for (const FVertexID Vertex : Asset->GetMeshDescription(0)->Vertices().GetElementIDs())
				{
					Highest = Vertices[Vertex].Z > 0.0f ? FMath::Max(Highest, double(Vertices[Vertex].Size2D())) : Highest;
				}
				Near(TEXT("raio da boca do feixe"), Highest, Top, 0.1);
			}

			const TSharedPtr<FJsonObject>* Summary = nullptr;
			Meshes->TryGetObjectField(Key, Summary);
			int32 Count = 0;
			for (; Data.Has(FString::Printf(TEXT("materiais.%d"), Count)); ++Count)
			{
				// o JSON segue a ordem das partes do GLB; a Unreal guarda o nome de cada parte
				const int32 Slot = Summary ? Component->GetMaterialIndex(*(*Summary)->GetArrayField(TEXT("materiais"))[Count]->AsString()) : Count;
				const UMaterialInterface* Material = Component->GetMaterial(Slot);
				// `res://materials/st_brick.tres` ou, nos materiais feitos por código, só `flame`
				FString Source = Data.Text(FString::Printf(TEXT("materiais.%d"), Count));
				if (Source.RemoveFromStart(TEXT("res://materials/")))
				{
					True(TEXT("material em arquivo .tres"), Source.RemoveFromEnd(TEXT(".tres"), ESearchCase::CaseSensitive));
				}
				Same(FString::Printf(TEXT("material %d"), Count), Material ? Material->GetName() : FString(TEXT("nenhum")), TEXT("MI_") + Source);
			}
			Near(TEXT("quantidade de materiais"), Component->GetNumMaterials(), Count, 0.0);

			const int32 Layer = More.Has(TEXT("layers")) ? More.Integer(TEXT("layers")) : 1;
			const bool bShadow = !More.Has(TEXT("cast_shadow"));
			True(TEXT("cast_shadow só é gravado quando está desligado"), bShadow || More.Integer(TEXT("cast_shadow")) == 0);
			True(TEXT("camada conhecida"), Layer == 1 || Layer == 2);
			Channels(Component->LightingChannels, true, Layer == 2);
			True(TEXT("faz sombra"), bool(Component->CastShadow) == (bShadow && Layer != 2));
			True(TEXT("malha sem colisão: quem segura são os volumes"), Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
			True(TEXT("feixe falso escondido"), Actor->IsHidden() == Actor->ActorHasTag(TEXT("feixe_falso")));

			const TArray<float>& Own = Component->GetDefaultCustomPrimitiveData().Data;
			const auto OwnValue = [&](const FString& What, int32 Index, double Expected) { Near(What, Own.IsValidIndex(Index) ? Own[Index] : -1.0f, Expected, 1e-5); };
			for (const TCHAR* Field : { TEXT("instance_shader_parameters/lamp_color"), TEXT("shader_parameter/color") })
			{
				if (More.Has(Field))
				{
					const FLinearColor Color = MindUnits::Color(More.Color(Field));
					for (int32 Channel = 0; Channel < 4; ++Channel)
					{
						OwnValue(FString::Printf(TEXT("cor própria, canal %d"), Channel), Channel, Color.Component(Channel));
					}
				}
			}
			if (More.Has(TEXT("instance_shader_parameters/lamp_power")))
			{
				OwnValue(TEXT("força da luminária"), 4, More.Number(TEXT("instance_shader_parameters/lamp_power")));
			}
			if (More.Has(TEXT("shader_parameter/seed")))
			{
				OwnValue(TEXT("semente da chama"), 0, More.Number(TEXT("shader_parameter/seed")));
			}
			if (More.Has(TEXT("extra_cull_margin")))
			{
				Near(TEXT("folga para não sumir na borda da tela"), (Component->BoundsScale - 1.0) * Local.X / 2.0, More.Number(TEXT("extra_cull_margin")) * MindUnits::CmPerMeter, 0.01);
			}
		}

		void Light(AActor& Actor, const FString& Type, FMindLeaves& Data, FMindLeaves& More)
		{
			const TMap<FString, UClass*> Classes = { { TEXT("OmniLight3D"), APointLight::StaticClass() }, { TEXT("SpotLight3D"), ASpotLight::StaticClass() }, { TEXT("DirectionalLight3D"), ADirectionalLight::StaticClass() } };
			const ULightComponent* Component = Actor.FindComponentByClass<ULightComponent>();
			if (!Component || Classes.FindRef(Type) != Actor.GetClass())
			{
				Fail(TEXT("não é a luz do tipo ") + Type);
				return;
			}
			const FColor Color = Component->LightColor;
			Near(TEXT("vermelho"), Color.R, Data.Number(TEXT("luz.cor.r")) * 255.0, 0.501);
			Near(TEXT("verde"), Color.G, Data.Number(TEXT("luz.cor.g")) * 255.0, 0.501);
			Near(TEXT("azul"), Color.B, Data.Number(TEXT("luz.cor.b")) * 255.0, 0.501);
			Near(TEXT("alfa"), Color.A, Data.Number(TEXT("luz.cor.a")) * 255.0, 0.501);
			Same(TEXT("cor em hexadecimal"), Color.ToHex().ToLower(), Data.Text(TEXT("luz.cor.hex")));
			const double Fog = Data.Number(TEXT("luz.nevoa"));
			const int32 Mask = More.Has(TEXT("light_cull_mask")) ? More.Integer(TEXT("light_cull_mask")) : 1;
			True(TEXT("máscara conhecida"), Mask == 1 || Mask == 2);
			Channels(Component->LightingChannels, Mask == 1, Mask == 2);
			True(TEXT("sem temperatura por cima da cor"), !Component->bUseTemperature);

			// os nomes repetidos da Godot (@SpotLight3D@2) são outros focos do mesmo tipo
			FString Kind = FPaths::GetCleanFilename(Name);
			Kind = Kind.StartsWith(TEXT("@Spot")) ? TEXT("FocoFachada") : Kind.StartsWith(TEXT("@Omni")) ? TEXT("BrilhoCampanario") : Kind;
			double Scale = 1.0;
			Shine->TryGetNumberField(Kind, Scale);
			Near(TEXT("brilho no molhado"), Component->SpecularScale, Scale, 1e-4);
			const double Energy = Data.Number(TEXT("luz.energia"));
			if (const UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(Component))
			{
				True(TEXT("faz sombra"), bool(Sun->CastShadows) == Data.Bool(TEXT("luz.sombra")));
				Near(TEXT("intensidade em lux"), Sun->Intensity, MindUnits::Lux(Energy), 1e-4);
				Near(TEXT("brilho na neblina"), Sun->VolumetricScatteringIntensity, Fog, 1e-5);
				True(TEXT("a neblina recebe uma só luz direcional: a que tem névoa"), (Sun->ForwardShadingPriority > 0) == (Fog > 0.0));
				Near(TEXT("tamanho no céu, em graus"), Sun->LightSourceAngle, More.Has(TEXT("light_angular_distance")) ? More.Number(TEXT("light_angular_distance")) : 0.0, 1e-5);
				return;
			}

			const UPointLightComponent* Lamp = CastChecked<UPointLightComponent>(Component);
			double Distance = 0.0;
			True(TEXT("distância de referência em iluminacao.json"), Reference->TryGetNumberField(Kind, Distance));
			const double Range = Data.Number(TEXT("luz.alcance_m"));
			const double Decay = Data.Number(TEXT("luz.atenuacao"));
			double Exponent = 0.0;
			const bool bSoft = Soft->TryGetNumberField(Kind, Exponent);
			True(TEXT("queda da luz com a distância"), Lamp->bUseInverseSquaredFalloff == !bSoft && (bSoft || Lamp->IntensityUnits == ELightUnits::Candelas));
			if (bSoft)
			{
				Near(TEXT("expoente da queda"), Lamp->LightFalloffExponent, Exponent, 1e-4);
			}
			Near(TEXT("intensidade"), Lamp->Intensity / (bSoft ? MindUnits::SoftIntensity(Energy, Decay, Distance, Range, Exponent) : MindUnits::Candelas(Energy, Decay, Distance)), 1.0, 1e-4);
			double Boost = 1.0;
			True(TEXT("reforço na neblina em iluminacao.json"), FogBoost->TryGetNumberField(Kind, Boost) == bSoft);
			Near(TEXT("brilho na neblina"), Lamp->VolumetricScatteringIntensity, Fog * (bSoft ? Boost : MindUnits::FogShare(Decay)), 1e-5);
			Near(TEXT("alcance"), Lamp->AttenuationRadius, Range * MindUnits::CmPerMeter, 0.01);
			double Size = More.Has(TEXT("light_size")) ? More.Number(TEXT("light_size")) * MindUnits::CmPerMeter : 0.0;
			const bool bMoreShade = Shades->TryGetNumberField(Kind, Size);
			True(TEXT("faz sombra"), bool(Lamp->CastShadows) == (Data.Bool(TEXT("luz.sombra")) != bMoreShade));
			Near(TEXT("tamanho da fonte"), Lamp->SourceRadius, Size, 1e-3);
			if (const USpotLightComponent* Spot = Cast<USpotLightComponent>(Component))
			{
				const double Angle = Data.Number(TEXT("luz.angulo"));
				Near(TEXT("abertura"), Spot->OuterConeAngle, Angle, 1e-4);
				Near(TEXT("miolo"), Spot->InnerConeAngle, MindUnits::SpotInnerAngle(Angle, More.Number(TEXT("spot_angle_attenuation"))), 1e-3);
				const FString Projector = Data.Text(TEXT("luz.projetor"));
				Same(TEXT("imagem projetada"), GetNameSafe(Spot->LightFunctionMaterial), Projector.IsEmpty() ? FString(TEXT("None")) : TEXT("M_RoseLight"));
				if (Spot->LightFunctionMaterial)
				{
					UTexture* Image = nullptr;
					Spot->LightFunctionMaterial->GetTextureParameterValue(FName(TEXT("Tex")), Image);
					Same(TEXT("textura projetada"), TEXT("res://assets/env/tex/") + GetNameSafe(Image).RightChop(2) + TEXT(".png"), Projector);
				}
			}
		}

		void Marker(const AActor& Actor, FMindLeaves& Data)
		{
			if (!Actor.ActorHasTag(TEXT("boneco_spawn")))
			{
				True(TEXT("início do jogador"), Actor.IsA<APlayerStart>());
				return;
			}
			const AMindDummySpawn* Spawn = Cast<AMindDummySpawn>(&Actor);
			Near(TEXT("vida do boneco"), Spawn ? Spawn->Hp : -1, Data.Number(TEXT("meta.hp")), 0.0);
			Same(TEXT("modelo do boneco"), Spawn ? Spawn->Model.ToString() : FString(), Data.Text(TEXT("meta.modelo")));
		}

		void Probe(const ABoxReflectionCapture* Actor, FMindLeaves& More, FVector& Scale)
		{
			if (!Actor)
			{
				Fail(TEXT("não é uma captura de reflexo"));
				return;
			}
			Scale *= MindUnits::Scale(More.Vector(TEXT("size"))) * MindUnits::CmPerMeter / 2.0;
			Near(TEXT("centro da captura"), Actor->GetCaptureComponent()->CaptureOffset, MindUnits::Position(More.Vector(TEXT("origin_offset"))), 0.01);
		}

		TSharedPtr<FJsonObject> Meshes;
	};
}

/** Os 244 objetos de praca.json e os 10 da arte definitiva (Dados/arte), e o que o extrator tirou a mais da cena original, contra o nível. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaObjectsTest, "ProjetoMind.Praca.Objetos", MindPlazaFlags)
bool FMindPlazaObjectsTest::RunTest(const FString&)
{
	FPlazaCheck Check(MindPlaza::Open(*this));
	TestEqual(TEXT("objetos no JSON"), Check.Objects.Num(), 254);
	int32 Expected = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Check.Objects)
	{
		Check.Check(Check.DataOf(Pair.Key), Check.ExtraOf(Pair.Key));
		Expected += Check.DataOf(Pair.Key).Num() + Check.ExtraOf(Pair.Key).Num();
	}
	TestEqual(TEXT("valores conferidos mais os sem lugar no nível"), Check.NumValues + Check.NumSkipped, Expected);
	for (const auto& Pair : Check.Extra->Values)
	{
		TestTrue(FString(*Pair.Key) + TEXT(" está em praca.json"), Check.Objects.Contains(FString(*Pair.Key)));
	}
	for (const TPair<FString, AActor*>& Pair : Check.Actors)
	{
		TestTrue(Pair.Key + TEXT(" veio de praca.json ou do ambiente"), Check.Objects.Contains(Pair.Key) || Pair.Key.StartsWith(TEXT("Ambiente/")));
	}
	Check.Report(*this);
	AddInfo(FString::Printf(TEXT("%d valores conferidos, %d sem lugar no nível"), Check.NumValues, Check.NumSkipped));
	return true;
}

/** Teste do teste: com um único valor do JSON trocado por vez, a comparação tem de reclamar todas as vezes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaSensitivityTest, "ProjetoMind.Praca.PercebeCadaValor", MindPlazaFlags)
bool FMindPlazaSensitivityTest::RunTest(const FString&)
{
	FPlazaCheck Check(MindPlaza::Open(*this));
	int32 Changed = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Check.Objects)
	{
		const FString& Object = Pair.Key;
		const FMindLeaves Data = Check.DataOf(Object), More = Check.ExtraOf(Object);
		Changed += Check.TryEachValue(*this, Object, Data, [&](const FMindLeaves& Wrong) { Check.Check(Wrong, More); }, [&](const FString& Key) { return Check.IsReplaced(Object, Key); });
		Changed += Check.TryEachValue(*this, Object, More, [&](const FMindLeaves& Wrong) { Check.Check(Data, Wrong); }, [&](const FString& Key) { return HasNoPlace(Object, Key); });
	}
	// e as nossas escolhas para as luzes, em iluminacao.json
	for (const TSharedPtr<FJsonObject>& Choices : { Check.Reference, Check.Soft, Check.FogBoost, Check.Shades, Check.Shine })
	{
		const TMap<FString, double> Intact = [&Choices]
		{
			TMap<FString, double> Values;
			for (const auto& Pair : Choices->Values)
			{
				Values.Add(FString(*Pair.Key), Pair.Value->AsNumber());
			}
			return Values;
		}();
		for (const TPair<FString, double>& Choice : Intact)
		{
			Choices->SetNumberField(Choice.Key, Choice.Value + 1.0);
			Check.Errors.Reset();
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Check.Objects)
			{
				if (Pair.Value->AsObject()->HasField(TEXT("luz")))
				{
					Check.Check(Check.DataOf(Pair.Key), Check.ExtraOf(Pair.Key));
				}
			}
			TestTrue(TEXT("percebeu a troca em iluminacao.json: ") + Choice.Key, !Check.Errors.IsEmpty());
			Choices->SetNumberField(Choice.Key, Choice.Value);
			++Changed;
		}
	}
	TestTrue(TEXT("trocou valores"), Changed > 6700);
	AddInfo(FString::Printf(TEXT("%d valores trocados, um por vez"), Changed));
	return true;
}

#endif
