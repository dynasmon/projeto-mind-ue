#include "Fx/MindRibbon.h"

#include "Engine/Engine.h"
#include "LocalVertexFactory.h"
#include "Materials/Material.h"
#include "Materials/MaterialRelevance.h"
#include "Materials/MaterialRenderProxy.h"
#include "PSOPrecacheMaterial.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "SceneInterface.h"

namespace
{
	class FMindRibbonProxy final : public FPrimitiveSceneProxy
	{
	public:
		FMindRibbonProxy(const UMindRibbon& Component, const UMaterialInterface& Material)
			: FPrimitiveSceneProxy(&Component)
			, Shading(Material.GetRenderProxy())
			, Relevance(Material.GetRelevance_Concurrent(GetScene().GetShaderPlatform()))
		{
			bWillEverBeLit = false;
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t Unique;
			return reinterpret_cast<size_t>(&Unique);
		}

		void Update(TArray<FDynamicMeshVertex>&& NewVertices, int32 NewColumns)
		{
			Vertices = MoveTemp(NewVertices);
			Columns = NewColumns;
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			const int32 Rows = Columns > 0 ? Vertices.Num() / Columns : 0;
			if (Rows < 2)
			{
				return;
			}
			for (int32 View = 0; View < Views.Num(); ++View)
			{
				if (!(VisibilityMap & (1 << View)))
				{
					continue;
				}
				FDynamicMeshBuilder Mesh(Views[View]->GetFeatureLevel(), 3);
				Mesh.AddVertices(Vertices);
				Mesh.ReserveTriangles((Rows - 1) * (Columns - 1) * 2);
				for (int32 Row = 0; Row < Rows - 1; ++Row)
				{
					for (int32 Column = 0; Column < Columns - 1; ++Column)
					{
						const int32 A = Row * Columns + Column;
						Mesh.AddTriangle(A, A + 1, A + Columns);
						Mesh.AddTriangle(A + Columns, A + 1, A + Columns + 1);
					}
				}
				Mesh.GetMesh(FMatrix::Identity, Shading, SDPG_World, true, false, View, Collector);
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Result;
			Result.bDrawRelevance = IsShown(View) && !Vertices.IsEmpty();
			Result.bDynamicRelevance = true;
			Result.bRenderInMainPass = ShouldRenderInMainPass();
			Relevance.SetPrimitiveViewRelevance(Result);
			return Result;
		}

		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + GetAllocatedSize(); }

	private:
		const FMaterialRenderProxy* Shading;
		FMaterialRelevance Relevance;
		TArray<FDynamicMeshVertex> Vertices;
		int32 Columns = 0;
	};
}

UMindRibbon::UMindRibbon()
{
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bUseAsOccluder = false;
	bReceivesDecals = false;
}

FPrimitiveSceneProxy* UMindRibbon::CreateSceneProxy()
{
	return Material ? new FMindRibbonProxy(*this, *Material) : nullptr;
}

FBoxSphereBounds UMindRibbon::CalcBounds(const FTransform& LocalToWorld) const
{
	return Box.IsValid ? FBoxSphereBounds(Box) : FBoxSphereBounds(ForceInit);
}

void UMindRibbon::CollectPSOPrecacheData(const FPSOPrecacheParams& Base, FMaterialInterfacePSOPrecacheParamsList& Out)
{
	if (Material)
	{
		FMaterialInterfacePSOPrecacheParams& Request = Out.AddDefaulted_GetRef();
		Request.PSOPrecacheParams = Base;
		Request.MaterialInterface = Material;
		// a mesma fábrica de vértices que o FDynamicMeshBuilder usa
		Request.VertexFactoryDataList.Add(&FLocalVertexFactory::StaticType);
	}
}

void UMindRibbon::GetUsedMaterials(TArray<UMaterialInterface*>& Out, bool bGetDebugMaterials) const
{
	if (Material)
	{
		Out.Add(Material);
	}
}

void UMindRibbon::SetRows(TArray<FDynamicMeshVertex>&& Rows, int32 Columns)
{
	if (Rows.IsEmpty() && Vertices.IsEmpty())
	{
		return;
	}
	Vertices = MoveTemp(Rows);
	ColumnCount = Columns;
	Box.Init();
	for (const FDynamicMeshVertex& Vertex : Vertices)
	{
		Box += FVector(Vertex.Position);
	}
	UpdateBounds();
	MarkRenderTransformDirty();
	MarkRenderDynamicDataDirty();
}

void UMindRibbon::SendRenderDynamicData_Concurrent()
{
	Super::SendRenderDynamicData_Concurrent();
	if (FMindRibbonProxy* Proxy = static_cast<FMindRibbonProxy*>(SceneProxy))
	{
		ENQUEUE_RENDER_COMMAND(MindRibbon)([Proxy, Data = Vertices, Columns = ColumnCount](FRHICommandListImmediate&) mutable
		{
			Proxy->Update(MoveTemp(Data), Columns);
		});
	}
}
