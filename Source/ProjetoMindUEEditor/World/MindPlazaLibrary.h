#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MindPlazaLibrary.generated.h"

class AVolume;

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
