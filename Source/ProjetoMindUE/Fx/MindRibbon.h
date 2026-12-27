#pragma once

#include "Components/PrimitiveComponent.h"
#include "DynamicMeshBuilder.h"
#include "MindRibbon.generated.h"

/** Fita cuja forma muda a cada quadro. Os vértices ficam no espaço do mundo. */
UCLASS(Abstract)
class PROJETOMINDUE_API UMindRibbon : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UMindRibbon();

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	/** Para a placa de vídeo preparar a fita antes de ela aparecer. */
	virtual void CollectPSOPrecacheData(const FPSOPrecacheParams& Base, FMaterialInterfacePSOPrecacheParamsList& Out) override;
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& Out, bool bGetDebugMaterials) const override;
	virtual UMaterialInterface* GetMaterial(int32 Index) const override { return Material; }
	virtual void SendRenderDynamicData_Concurrent() override;

	bool IsEmpty() const { return Vertices.IsEmpty(); }

protected:
	/** Troca a fita inteira: `Columns` vértices por linha, da primeira à última linha. */
	void SetRows(TArray<FDynamicMeshVertex>&& Rows, int32 Columns);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> Material;

private:
	TArray<FDynamicMeshVertex> Vertices;
	int32 ColumnCount = 0;
	FBox Box = FBox(ForceInit);
};
