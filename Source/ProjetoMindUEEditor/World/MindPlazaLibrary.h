#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MindPlazaLibrary.generated.h"

class AVolume;
class UMaterialExpression;
class UTexture2D;

/** O que `Scripts/montar_praca.py` precisa e o Python do editor não alcança. Entradas nas unidades da Godot, saídas nas da Unreal. */
UCLASS()
class UMindPlazaLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Caixa pelo tamanho já em cm. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static void SetBox(AVolume* Volume, const FVector& Size);

	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static void SetCylinder(AVolume* Volume, double RadiusM, double HeightM);

	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static void SetConvex(AVolume* Volume, const TArray<FVector>& PointsM);

	/** Gera a malha de navegação dos volumes do nível e espera terminar. Devolve a quantidade de polígonos. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static int32 BuildNavigation(UWorld* World);

	/**
	 * Mapa de alturas, em cm, de tudo o que estes atores têm de mais alto em cada ponto: onde a chuva para. É um quadrado de `SideM` metros
	 * em volta da origem, com X para a direita e Y para baixo. Se nada mudou, a textura fica como está.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static UTexture2D* BakeHeights(const TArray<AActor*>& Actors, const FString& Package, double SideM, int32 Texels);

	/** Liga a primeira saída de um nó ao relevo (Displacement) do material dele, uma entrada que o Python do editor não enxerga. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static bool ConnectDisplacement(UMaterialExpression* From);

	/** De onde o editor mostra o nível ao abri-lo. Se alguém já gravou a sua vista, ela fica. */
	UFUNCTION(BlueprintCallable, Category = "Mind|Praça")
	static void SetFirstView(UWorld* World, const FVector& Location, const FVector& Target);

	UFUNCTION(BlueprintPure, Category = "Mind|Unidades")
	static FRotator LookRotation(const FQuat& Godot);

	UFUNCTION(BlueprintPure, Category = "Mind|Unidades")
	static double Lux(double Energy);

	UFUNCTION(BlueprintPure, Category = "Mind|Unidades")
	static double Candelas(double Energy, double Decay, double ReferenceM);

	UFUNCTION(BlueprintPure, Category = "Mind|Unidades")
	static double SoftIntensity(double Energy, double Decay, double ReferenceM, double RangeM, double Exponent);

	UFUNCTION(BlueprintPure, Category = "Mind|Unidades")
	static double FogShare(double Decay);

	UFUNCTION(BlueprintPure, Category = "Mind|Unidades")
	static double SpotInnerAngle(double OuterAngle, double Falloff);
};
