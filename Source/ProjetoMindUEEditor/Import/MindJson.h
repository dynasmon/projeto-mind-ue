#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Leva os JSON de `Dados/` para os campos dos Data Assets e confere os campos contra os JSON.
 *
 * - A chave `max_hp`, `MAX_HP` ou `video/max_hp` casa com o campo de mesmo nome (`MaxHp`, `VideoMaxHp`); `Json = "t_from"` dá outro nome.
 * - Um objeto vira struct ou mapa. Uma lista vira TArray ou, em ordem, os campos de um struct.
 * - A conversão sai da declaração do campo; ver a convenção em `Data/MindWeaponData.h`.
 * - Chave sem campo e campo sem chave são erros. As exceções ficam em `Skip` (chaves) ou em `Opcional` (campos).
 */
class FMindJson
{
public:
	/** Lê `Dados/<arquivo>` e soma a ele `Dados/arte/<arquivo>`, o que a arte definitiva troca. Nulo se não existir ou estiver malformado. */
	static TSharedPtr<FJsonObject> Load(const FString& File);

	/** A unidade que o campo declara em `Units` ou `Unidade`. Vazia se nenhuma. */
	static const FString& UnitName(const FProperty* Property);

	/** Quantos valores soltos há aqui dentro: números, textos, lógicos e nulos. */
	static int32 CountValues(const TSharedPtr<FJsonValue>& Json);
	static int32 CountValues(const FJsonObject& Json);

	/** Escreve o JSON nos campos de `Data`, já nas unidades da Unreal. */
	void Import(const UStruct* Struct, void* Data, const FJsonObject& Json, const FString& Path);

	/** Desfaz a conversão de cada campo de `Data` e compara com o JSON. */
	void Compare(const UStruct* Struct, const void* Data, const FJsonObject& Json, const FString& Path);

	/** Chaves sem campo de propósito: caminho e motivo. */
	TMap<FString, FString> Skip;

	TArray<FString> Errors;
	int32 NumValues = 0;
	int32 NumSkipped = 0;

private:
	void Object(const UStruct* Struct, void* Data, const FJsonObject& Json, const FString& Path, const FProperty* Unit);
	void Value(const FProperty* Property, const FProperty* Unit, void* Data, const TSharedPtr<FJsonValue>& Json, const FString& Path);
	void Struct(const FStructProperty* Property, const FProperty* Unit, void* Data, const TSharedPtr<FJsonValue>& Json, const FString& Path);
	void Color(FLinearColor& Data, const TSharedPtr<FJsonValue>& Json, const FString& Path);
	void Vector(FVector& Data, double Factor, const TArray<TSharedPtr<FJsonValue>>& Json, const FString& Path);
	void Map(const FMapProperty* Property, const FProperty* Unit, void* Data, const FJsonObject& Json, const FString& Path);
	void Scalar(const FProperty* Property, double Factor, void* Data, const TSharedPtr<FJsonValue>& Json, const FString& Path);
	void Number(double Actual, double Expected, const FString& Path);
	void Fail(const FString& Path, const FString& Reason);

	bool bWrite = false;
};
