#include "Fx/MindTail.h"

#include "Algo/BinarySearch.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/** Pontos mais próximos que isto viram um só. */
	constexpr double MinStep = 3.0;
}

void UMindTail::OnRegister()
{
	Material = MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(TEXT("tail"));
	Super::OnRegister();
	PrecachePSOs();
}

void UMindTail::Begin(const FLinearColor& InColor, double InHalfWidth, double InLife)
{
	Color = InColor;
	HalfWidth = InHalfWidth;
	Life = InLife;
	Points.Reset();
	SetRows({}, 0);
}

void UMindTail::Push(const FVector& At, double Now)
{
	const bool bClose = Points.Num() > 1 && FVector::DistSquared(Points.Last(1).At, At) < FMath::Square(MinStep);
	(bClose ? Points.Last() : Points.AddDefaulted_GetRef()) = { At, Now };
}

void UMindTail::Face(const FVector& Camera, double Now)
{
	Points.RemoveAt(0, Algo::LowerBoundBy(Points, Now - Life, &FPoint::Time), EAllowShrinking::No);
	const int32 Last = Points.Num() - 1;
	if (Last < 1)
	{
		SetRows({}, 0);
		return;
	}
	TArray<FDynamicMeshVertex> Strip;
	Strip.Reserve(Points.Num() * 2);
	for (int32 Index = 0; Index <= Last; ++Index)
	{
		const double Along = static_cast<double>(Index) / Last;
		const FVector& At = Points[Index].At;
		const FVector Way = Points[FMath::Min(Index + 1, Last)].At - Points[FMath::Max(Index - 1, 0)].At;
		const FVector Side = FVector::CrossProduct(Way, Camera - At).GetSafeNormal() * HalfWidth * FMath::Lerp(0.25, 1.0, Along);
		for (const float Across : { 0.0f, 1.0f })
		{
			FDynamicMeshVertex& Vertex = Strip.Emplace_GetRef(FVector3f(At + Side * (Across * 2.0f - 1.0f)));
			Vertex.TextureCoordinate[0] = FVector2f(Along, Across);
			Vertex.TextureCoordinate[1] = FVector2f(Color.R, Color.G);
			Vertex.TextureCoordinate[2] = FVector2f(Color.B, 0.0f);
		}
	}
	SetRows(MoveTemp(Strip), 2);
}
