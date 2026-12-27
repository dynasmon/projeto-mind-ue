#include "World/MindPlazaLibrary.h"

#include "ActorFactories/ActorFactory.h"
#include "AssetCompilingManager.h"
#include "BSPOps.h"
#include "Builders/CubeBuilder.h"
#include "Builders/CylinderBuilder.h"
#include "Components/BrushComponent.h"
#include "Data/MindUnits.h"
#include "Engine/Polys.h"
#include "GameFramework/Volume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"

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
