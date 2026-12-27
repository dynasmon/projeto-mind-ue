#include "World/MindPlazaLibrary.h"

#include "ActorFactories/ActorFactory.h"
#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BSPOps.h"
#include "Builders/CubeBuilder.h"
#include "Builders/CylinderBuilder.h"
#include "Components/BrushComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MindUnits.h"
#include "Engine/Polys.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Volume.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Math/Float16.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"
#include "ProjetoMindUE.h"
#include "StaticMeshAttributes.h"

namespace
{
	/**
	 * Faces de um sólido convexo a partir dos vértices: cada três pontos com todos os outros do mesmo lado definem uma,
	 * e os que estão no mesmo plano entram juntos, em volta do centro.
	 */
	TArray<TArray<FVector>> ConvexFaces(const TArray<FVector>& Points)
	{
		constexpr double Tolerance = 0.01;
		TArray<TArray<FVector>> Faces;
		TSet<TArray<int32>> Found;
		for (int32 A = 0; A < Points.Num(); ++A)
		{
			for (int32 B = 0; B < Points.Num(); ++B)
			{
				for (int32 C = 0; C < Points.Num(); ++C)
				{
					const FVector Normal = ((Points[B] - Points[A]) ^ (Points[C] - Points[A])).GetSafeNormal();
					TArray<int32> Face;
					bool bOutside = !Normal.IsZero();
					for (int32 Index = 0; Index < Points.Num() && bOutside; ++Index)
					{
						const double Distance = (Points[Index] - Points[A]) | Normal;
						bOutside = Distance <= Tolerance;
						if (Distance >= -Tolerance)
						{
							Face.Add(Index);
						}
					}
					if (!bOutside || Found.Contains(Face))
					{
						continue;
					}
					Found.Add(Face);

					TArray<FVector>& Corners = Faces.Emplace_GetRef();
					FVector Center = FVector::ZeroVector;
					for (const int32 Index : Face)
					{
						Corners.Add(Points[Index]);
						Center += Points[Index] / Face.Num();
					}
					const FVector AxisX = (Corners[0] - Center).GetSafeNormal();
					const FVector AxisY = Normal ^ AxisX;
					Corners.Sort([&](const FVector& Left, const FVector& Right)
					{
						return FMath::Atan2((Left - Center) | AxisY, (Left - Center) | AxisX) < FMath::Atan2((Right - Center) | AxisY, (Right - Center) | AxisX);
					});
				}
			}
		}
		return Faces;
	}

	/** Onde não há nada em cima nem embaixo. Cabe em meio ponto flutuante. */
	constexpr float NoRoof = -10000.0f;

	/** Sobe até o triângulo os pontos do mapa que ficam embaixo dele. */
	void Raise(TArray<float>& Heights, int32 Texels, const FVector (&Corners)[3])
	{
		const FVector2D A(Corners[0]), B(Corners[1]), C(Corners[2]);
		const double Area = FVector2D::CrossProduct(B - A, C - A);
		if (FMath::Abs(Area) < UE_DOUBLE_SMALL_NUMBER)
		{
			return;  // em pé: visto de cima, é só uma linha
		}
		const FVector2D Low = FVector2D::Min(A, FVector2D::Min(B, C)), High = FVector2D::Max(A, FVector2D::Max(B, C));
		for (int32 Y = FMath::Max(0, FMath::CeilToInt32(Low.Y)); Y <= FMath::Min(Texels - 1, FMath::FloorToInt32(High.Y)); ++Y)
		{
			for (int32 X = FMath::Max(0, FMath::CeilToInt32(Low.X)); X <= FMath::Min(Texels - 1, FMath::FloorToInt32(High.X)); ++X)
			{
				const FVector2D At(X, Y);
				const double U = FVector2D::CrossProduct(B - At, C - At) / Area;
				const double V = FVector2D::CrossProduct(C - At, A - At) / Area;
				if (U >= 0.0 && V >= 0.0 && U + V <= 1.0)
				{
					float& Height = Heights[Y * Texels + X];
					Height = FMath::Max(Height, float(U * Corners[0].Z + V * Corners[1].Z + (1.0 - U - V) * Corners[2].Z));
				}
			}
		}
	}
}

void UMindPlazaLibrary::SetBox(AVolume* Volume, const FVector& Size)
{
	UCubeBuilder* Builder = NewObject<UCubeBuilder>();
	Builder->X = Size.X;
	Builder->Y = Size.Y;
	Builder->Z = Size.Z;
	UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
}

void UMindPlazaLibrary::SetCylinder(AVolume* Volume, double RadiusM, double HeightM)
{
	UCylinderBuilder* Builder = NewObject<UCylinderBuilder>();
	Builder->OuterRadius = RadiusM * MindUnits::CmPerMeter;
	Builder->Z = HeightM * MindUnits::CmPerMeter;
	Builder->Sides = 24;
	Builder->AlignToSide = false; // os cantos ficam no raio pedido, e não os lados
	UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
}

void UMindPlazaLibrary::SetConvex(AVolume* Volume, const TArray<FVector>& PointsM)
{
	TArray<FVector> Points;
	for (const FVector& Point : PointsM)
	{
		Points.Add(MindUnits::Position(Point));
	}

	// o motor não tem construtor de forma livre: começa como caixa e troca as faces
	SetBox(Volume, FVector(100.0));
	TArray<FPoly>& Polys = Volume->Brush->Polys->Element;
	Polys.Empty();
	for (const TArray<FVector>& Face : ConvexFaces(Points))
	{
		FPoly Poly;
		Poly.Init();
		for (const FVector& Corner : Face)
		{
			Poly.Vertices.Add(FVector3f(Corner));
		}
		Poly.Base = Poly.Vertices[0];
		Poly.iLink = Polys.Num();
		if (Poly.Finalize(Volume, 1) == 0)
		{
			Polys.Add(Poly);
		}
	}
	Volume->BrushBuilder = nullptr;
	Volume->Brush->BuildBound();
	FBSPOps::csgPrepMovingBrush(Volume);
	Volume->GetBrushComponent()->BuildSimpleBrushCollision();
	Volume->PostEditChange();
}

UTexture2D* UMindPlazaLibrary::BakeHeights(const TArray<AActor*>& Actors, const FString& Package, double SideM, int32 Texels)
{
	TArray<float> Heights;
	Heights.Init(NoRoof, Texels * Texels);
	const double Cell = SideM * MindUnits::CmPerMeter / Texels;
	for (const AActor* Actor : Actors)
	{
		const UStaticMeshComponent* Component = Actor->FindComponentByClass<UStaticMeshComponent>();
		const FMeshDescription* Mesh = Component && Component->GetStaticMesh() ? Component->GetStaticMesh()->GetMeshDescription(0) : nullptr;
		if (!Mesh)
		{
			UE_LOGF(LogMind, Error, "%ls não tem malha para o mapa de alturas", *Actor->GetActorLabel());
			continue;
		}
		const FTransform Place = Component->GetComponentTransform();
		const TVertexAttributesConstRef<FVector3f> Positions = FStaticMeshConstAttributes(*Mesh).GetVertexPositions();
		for (const FTriangleID Triangle : Mesh->Triangles().GetElementIDs())
		{
			FVector Corners[3];
			for (int32 Index = 0; Index < 3; ++Index)
			{
				// em texels, com o centro do primeiro em zero; a altura segue em cm
				const FVector At = Place.TransformPosition(FVector(Positions[Mesh->GetTriangleVertices(Triangle)[Index]]));
				Corners[Index] = FVector(At.X / Cell + Texels / 2.0 - 0.5, At.Y / Cell + Texels / 2.0 - 0.5, At.Z);
			}
			Raise(Heights, Texels, Corners);
		}
	}

	TArray<FFloat16> Data(Heights);
	const FString Name = FPackageName::GetShortName(Package);
	UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	TArray64<uint8> Old;
	if (Texture && Texture->Source.GetMipData(Old, 0) && Old.Num() == Data.Num() * Data.GetTypeSize() && FMemory::Memcmp(Old.GetData(), Data.GetData(), Old.Num()) == 0)
	{
		return Texture;
	}
	if (!Texture)
	{
		Texture = NewObject<UTexture2D>(CreatePackage(*Package), *Name, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Texture);
	}
	Texture->PreEditChange(nullptr);
	Texture->Source.Init(Texels, Texels, 1, 1, TSF_R16F, reinterpret_cast<const uint8*>(Data.GetData()));
	Texture->CompressionSettings = TC_HalfFloat;
	Texture->MipGenSettings = TMGS_NoMipmaps;
	Texture->SRGB = false;
	Texture->Filter = TF_Nearest;
	Texture->AddressX = Texture->AddressY = TA_Clamp;
	Texture->NeverStream = true;
	Texture->PostEditChange();
	Texture->MarkPackageDirty();
	return Texture;
}

int32 UMindPlazaLibrary::BuildNavigation(UWorld* World)
{
	if (!World)
	{
		return 0;
	}
	if (!World->GetNavigationSystem())
	{
		FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::EditorMode);
	}
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Navigation)
	{
		return 0;
	}
	// ao abrir um nível, a navegação espera os recursos que ainda estão compilando; aqui a espera é feita na hora
	FAssetCompilingManager::Get().FinishAllCompilation();
	Navigation->RemoveNavigationBuildLock(ENavigationBuildLock::AsyncLoadLock, UNavigationSystemV1::ELockRemovalRebuildAction::NoRebuild);
	Navigation->Build();
	const ARecastNavMesh* Mesh = Cast<ARecastNavMesh>(Navigation->GetDefaultNavDataInstance());
	int32 NumPolys = 0;
	TArray<FNavTileRef> Tiles;
	if (Mesh)
	{
		Mesh->GetAllNavMeshTiles(Tiles);
	}
	for (const FNavTileRef& Tile : Tiles)
	{
		TArray<FNavPoly> Polys;
		Mesh->GetPolysInTile(Tile, Polys);
		NumPolys += Polys.Num();
	}
	return NumPolys;
}

bool UMindPlazaLibrary::ConnectDisplacement(UMaterialExpression* From)
{
	UMaterial* Material = From ? From->GetTypedOuter<UMaterial>() : nullptr;
	FExpressionInput* Input = Material ? Material->GetExpressionInputForProperty(MP_Displacement) : nullptr;
	if (Input)
	{
		Input->Connect(0, From);
	}
	return Input != nullptr;
}

void UMindPlazaLibrary::SetFirstView(UWorld* World, const FVector& Location, const FVector& Target)
{
	World->EditorViews.SetNum(LVT_MAX);
	FLevelViewportInfo& View = World->EditorViews[LVT_Perspective];
	if (View.CamPosition.IsZero())
	{
		View = FLevelViewportInfo(Location, (Target - Location).Rotation(), DEFAULT_ORTHOZOOM);
	}
}

FRotator UMindPlazaLibrary::LookRotation(const FQuat& Godot)
{
	return MindUnits::LookRotation(Godot);
}

double UMindPlazaLibrary::Lux(double Energy)
{
	return MindUnits::Lux(Energy);
}

double UMindPlazaLibrary::Candelas(double Energy, double Decay, double ReferenceM)
{
	return MindUnits::Candelas(Energy, Decay, ReferenceM);
}

double UMindPlazaLibrary::SoftIntensity(double Energy, double Decay, double ReferenceM, double RangeM, double Exponent)
{
	return MindUnits::SoftIntensity(Energy, Decay, ReferenceM, RangeM, Exponent);
}

double UMindPlazaLibrary::FogShare(double Decay)
{
	return MindUnits::FogShare(Decay);
}

double UMindPlazaLibrary::SpotInnerAngle(double OuterAngle, double Falloff)
{
	return MindUnits::SpotInnerAngle(OuterAngle, Falloff);
}
