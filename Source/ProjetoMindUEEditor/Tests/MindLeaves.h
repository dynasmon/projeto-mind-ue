#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Os valores soltos de um pedaço de JSON, cada um com o seu caminho (`unreal.pos_cm.0`).
 * Quem confere um valor o retira daqui. O que sobra no fim é um valor que ninguém olhou, e vira erro.
 */
class FMindLeaves
{
public:
	explicit FMindLeaves(const TSharedPtr<FJsonValue>& Json) { Add(Json, FString()); }

	int32 Num() const { return Values.Num(); }
	int32 NumTaken() const { return Taken; }

	TArray<FString> Keys() const
	{
		TArray<FString> Result;
		Values.GetKeys(Result);
		return Result;
	}

	/** O próprio valor ou, para listas e objetos, qualquer valor dentro dele. */
	bool Has(const FString& Key) const
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Values)
		{
			if (Pair.Key == Key || Pair.Key.StartsWith(Key + TEXT(".")))
			{
				return true;
			}
		}
		return false;
	}

	double Number(const FString& Key)
	{
		const TSharedPtr<FJsonValue> Value = Take(Key, EJson::Number);
		return Value ? Value->AsNumber() : 0.0;
	}

	int32 Integer(const FString& Key)
	{
		const double Value = Number(Key);
		if (Value != FMath::RoundToDouble(Value))
		{
			Wrong.Add(Key + TEXT(" não é inteiro"));
		}
		return FMath::RoundToInt32(Value);
	}

	bool Bool(const FString& Key)
	{
		const TSharedPtr<FJsonValue> Value = Take(Key, EJson::Boolean);
		return Value && Value->AsBool();
	}

	/** Nulo conta como texto vazio. */
	FString Text(const FString& Key)
	{
		const TSharedPtr<FJsonValue>* Value = Values.Find(Key);
		const bool bNull = Value && (*Value)->IsNull();
		const TSharedPtr<FJsonValue> Found = Take(Key, bNull ? EJson::Null : EJson::String);
		return Found && !bNull ? Found->AsString() : FString();
	}

	FVector Vector(const FString& Key) { return FVector(Number(Key + TEXT(".0")), Number(Key + TEXT(".1")), Number(Key + TEXT(".2"))); }
	FQuat Quat(const FString& Key) { return FQuat(Number(Key + TEXT(".0")), Number(Key + TEXT(".1")), Number(Key + TEXT(".2")), Number(Key + TEXT(".3"))); }
	FLinearColor Color(const FString& Key) { return FLinearColor(Number(Key + TEXT(".0")), Number(Key + TEXT(".1")), Number(Key + TEXT(".2")), Number(Key + TEXT(".3"))); }

	/** Tira um valor sem conferir. Devolve quantos saíram. */
	int32 Drop(const FString& Key)
	{
		int32 Dropped = 0;
		for (const FString& Other : Keys())
		{
			if (Other == Key || Other.StartsWith(Key + TEXT(".")))
			{
				Values.Remove(Other);
				++Dropped;
			}
		}
		return Dropped;
	}

	void Corrupt(const FString& Key)
	{
		TSharedPtr<FJsonValue>& Value = Values.FindChecked(Key);
		switch (Value->Type)
		{
		case EJson::Number:
			Value = MakeShared<FJsonValueNumber>(Value->AsNumber() + 1.0);
			break;
		case EJson::Boolean:
			Value = MakeShared<FJsonValueBoolean>(!Value->AsBool());
			break;
		default:
			Value = MakeShared<FJsonValueString>((Value->IsNull() ? FString() : Value->AsString()) + TEXT("#"));
		}
	}

	TArray<FString> Problems() const
	{
		TArray<FString> Result = Wrong;
		for (const FString& Key : Keys())
		{
			Result.Add(Key + TEXT(": ninguém conferiu"));
		}
		return Result;
	}

private:
	void Add(const TSharedPtr<FJsonValue>& Json, const FString& Path)
	{
		if (!Json)
		{
			return;
		}
		const FString Prefix = Path.IsEmpty() ? Path : Path + TEXT(".");
		if (Json->Type == EJson::Object)
		{
			for (const auto& Pair : Json->AsObject()->Values)
			{
				Add(Pair.Value, Prefix + FString(*Pair.Key));
			}
		}
		else if (Json->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& Items = Json->AsArray();
			for (int32 Index = 0; Index < Items.Num(); ++Index)
			{
				Add(Items[Index], Prefix + FString::FromInt(Index));
			}
		}
		else
		{
			Values.Add(Path, Json);
		}
	}

	TSharedPtr<FJsonValue> Take(const FString& Key, EJson Type)
	{
		TSharedPtr<FJsonValue> Value;
		if (!Values.RemoveAndCopyValue(Key, Value) || Value->Type != Type)
		{
			Wrong.Add(Key + (Value ? TEXT(" é de outro tipo") : TEXT(" não existe")));
			return nullptr;
		}
		++Taken;
		return Value;
	}

	TMap<FString, TSharedPtr<FJsonValue>> Values;
	TArray<FString> Wrong;
	int32 Taken = 0;
};
