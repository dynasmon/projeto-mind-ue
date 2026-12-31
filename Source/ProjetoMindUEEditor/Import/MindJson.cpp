#include "Import/MindJson.h"

#include "Data/MindUnits.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/EnumProperty.h"
#include "UObject/PropertyOptional.h"
#include "UObject/StructOnScope.h"
#include "UObject/TextProperty.h"

namespace
{
	FString Normalize(FString Key)
	{
		Key.ReplaceInline(TEXT("_"), TEXT(""));
		Key.ReplaceInline(TEXT("/"), TEXT(""));
		return Key.ToLower();
	}

	FString KeyOf(const FProperty* Property)
	{
		if (const FString* Json = Property->FindMetaData(TEXT("Json")))
		{
			return Normalize(*Json);
		}
		FString Name = Property->GetName();
		if (Property->IsA<FBoolProperty>())
		{
			Name.RemoveFromStart(TEXT("b"), ESearchCase::CaseSensitive);
		}
		return Normalize(Name);
	}

	/** Quantas unidades do campo cabem em uma unidade do original. */
	double FactorOf(const FProperty* Unit)
	{
		double Factor = 1.0;
		if (FMindJson::UnitName(Unit).StartsWith(TEXT("cm")))
		{
			Factor = MindUnits::CmPerMeter;
		}
		if (Unit->HasMetaData(TEXT("Rad")))
		{
			Factor = 180.0 / UE_DOUBLE_PI;
		}
		return Unit->HasMetaData(TEXT("Giro")) ? -Factor : Factor;
	}

	/** O campo que declara a unidade: ele mesmo ou, nos de dentro de listas e intervalos, o de fora. */
	const FProperty* UnitOf(const FProperty* Property, const FProperty* Outer)
	{
		return !Outer || !FMindJson::UnitName(Property).IsEmpty() || Property->HasMetaData(TEXT("Adimensional")) ? Property : Outer;
	}

	const UEnum* EnumOf(const FProperty* Property)
	{
		if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
		{
			return Enum->GetEnum();
		}
		const FByteProperty* Byte = CastField<FByteProperty>(Property);
		return Byte ? Byte->GetIntPropertyEnum() : nullptr;
	}

	int64 EnumFromJson(const UEnum* Enum, const FString& Name)
	{
		for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
		{
			if (Enum->HasMetaData(TEXT("Json"), Index) && Enum->GetMetaData(TEXT("Json"), Index) == Name)
			{
				return Enum->GetValueByIndex(Index);
			}
		}
		return INDEX_NONE;
	}

	/** Chaves de mapa e nomes chegam sempre como texto. */
	FString TextOf(const TSharedPtr<FJsonValue>& Json)
	{
		return Json->Type == EJson::Boolean ? (Json->AsBool() ? TEXT("true") : TEXT("false")) : Json->AsString();
	}

	TSharedPtr<FJsonObject> ReadJson(const FString& File)
	{
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (FFileHelper::LoadFileToString(Text, *File, FFileHelper::EHashOptions::None, FILEREAD_Silent))
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
		}
		return Json;
	}

	/** Objeto com objeto, chave a chave, e `sem` diz as que saem; uma lista de peças recebe um objeto por nome; o resto é trocado. A mesma conta de `somar`, em Scripts/mind_comum.py. */
	TSharedPtr<FJsonValue> Overlay(const TSharedPtr<FJsonValue>& Base, const TSharedPtr<FJsonValue>& Ours)
	{
		const TSharedPtr<FJsonObject>* Changes = nullptr;
		if (!Base || !Ours->TryGetObject(Changes))
		{
			return Ours;
		}
		const TSharedPtr<FJsonObject>* Original = nullptr;
		if (Base->TryGetObject(Original))
		{
			const TArray<TSharedPtr<FJsonValue>>* Gone = nullptr;
			if ((*Changes)->TryGetArrayField(TEXT("sem"), Gone))
			{
				for (const TSharedPtr<FJsonValue>& Key : *Gone)
				{
					(*Original)->RemoveField(Key->AsString());
				}
			}
			for (const auto& Pair : (*Changes)->Values)
			{
				const FString Key(*Pair.Key);
				if (Key == TEXT("sem"))
				{
					continue;
				}
				(*Original)->SetField(Key, Overlay((*Original)->TryGetField(Key), Pair.Value));
			}
			return Base;
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Base->TryGetArray(List))
		{
			return Ours;
		}
		TArray<TSharedPtr<FJsonValue>> Pieces = *List;
		for (const auto& Pair : (*Changes)->Values)
		{
			const FString Name(*Pair.Key);
			TSharedPtr<FJsonValue>* Known = Pieces.FindByPredicate([&Name](const TSharedPtr<FJsonValue>& Piece) { return Piece->AsObject()->GetStringField(TEXT("nome")) == Name; });
			if (Known)
			{
				*Known = Overlay(*Known, Pair.Value);
				continue;
			}
			Pair.Value->AsObject()->SetStringField(TEXT("nome"), Name);
			Pieces.Add(Pair.Value);
		}
		return MakeShared<FJsonValueArray>(Pieces);
	}
}

const FString& FMindJson::UnitName(const FProperty* Property)
{
	return Property->GetMetaData(Property->HasMetaData(TEXT("Units")) ? TEXT("Units") : TEXT("Unidade"));
}

TSharedPtr<FJsonObject> FMindJson::Load(const FString& File)
{
	const TSharedPtr<FJsonObject> Json = ReadJson(FPaths::ProjectDir() / TEXT("Dados") / File);
	const TSharedPtr<FJsonObject> Ours = ReadJson(FPaths::ProjectDir() / TEXT("Dados/arte") / File);
	return Json && Ours ? Overlay(MakeShared<FJsonValueObject>(Json), MakeShared<FJsonValueObject>(Ours))->AsObject() : Json;
}

int32 FMindJson::CountValues(const TSharedPtr<FJsonValue>& Json)
{
	int32 Count = 0;
	switch (Json->Type)
	{
	case EJson::Object:
		return CountValues(*Json->AsObject());
	case EJson::Array:
		for (const TSharedPtr<FJsonValue>& Item : Json->AsArray())
		{
			Count += CountValues(Item);
		}
		return Count;
	default:
		return 1;
	}
}

int32 FMindJson::CountValues(const FJsonObject& Json)
{
	int32 Count = 0;
	for (const auto& Pair : Json.Values)
	{
		Count += CountValues(Pair.Value);
	}
	return Count;
}

void FMindJson::Import(const UStruct* InStruct, void* Data, const FJsonObject& Json, const FString& Path)
{
	bWrite = true;
	Object(InStruct, Data, Json, Path, nullptr);
}

void FMindJson::Compare(const UStruct* InStruct, const void* Data, const FJsonObject& Json, const FString& Path)
{
	// o mesmo percurso serve às duas direções; comparando, nada em Data é alterado
	bWrite = false;
	Object(InStruct, const_cast<void*>(Data), Json, Path, nullptr);
}

void FMindJson::Object(const UStruct* InStruct, void* Data, const FJsonObject& Json, const FString& Path, const FProperty* Unit)
{
	TMap<FString, const FProperty*> Fields;
	for (TFieldIterator<FProperty> It(InStruct, EFieldIteratorFlags::ExcludeSuper); It; ++It)
	{
		Fields.Add(KeyOf(*It), *It);
	}
	for (const auto& Pair : Json.Values)
	{
		const FString Key(*Pair.Key);
		const FString KeyPath = Path / Key;
		if (Skip.Contains(KeyPath))
		{
			NumSkipped += CountValues(Pair.Value);
			continue;
		}
		const FProperty* Field = nullptr;
		if (!Fields.RemoveAndCopyValue(Normalize(Key), Field))
		{
			Fail(KeyPath, TEXT("chave sem campo"));
			continue;
		}
		Value(Field, UnitOf(Field, Unit), Field->ContainerPtrToValuePtr<void>(Data), Pair.Value, KeyPath);
	}

	// o que sobrou não veio no JSON: só pode ser opcional, e com o valor padrão
	TOptional<FStructOnScope> Default;
	for (const auto& Pair : Fields)
	{
		if (!Pair.Value->HasMetaData(TEXT("Opcional")))
		{
			Fail(Path / Pair.Value->GetName(), TEXT("campo sem chave no JSON"));
		}
		else if (!bWrite)
		{
			if (!Default)
			{
				Default.Emplace(CastChecked<UScriptStruct>(InStruct));
			}
			if (!Pair.Value->Identical_InContainer(Data, Default->GetStructMemory()))
			{
				Fail(Path / Pair.Value->GetName(), TEXT("ausente no JSON, mas o campo não tem o valor padrão"));
			}
		}
	}
}

void FMindJson::Value(const FProperty* Property, const FProperty* Unit, void* Data, const TSharedPtr<FJsonValue>& Json, const FString& Path)
{
	if (const FOptionalProperty* Optional = CastField<FOptionalProperty>(Property))
	{
		if (Json->IsNull())
		{
			++NumValues;
			if (bWrite)
			{
				Optional->MarkUnset(Data);
			}
			else if (Optional->IsSet(Data))
			{
				Fail(Path, TEXT("deveria estar vazio"));
			}
			return;
		}
		if (bWrite)
		{
			Optional->MarkSetAndGetInitializedValuePointerToReplace(Data);
		}
		else if (!Optional->IsSet(Data))
		{
			Fail(Path, TEXT("está vazio"));
			return;
		}
		Value(Optional->GetValueProperty(), Unit, Optional->GetValuePointerForReplace(Data), Json, Path);
		return;
	}

	if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
	{
		if (Json->Type != EJson::Array)
		{
			Fail(Path, TEXT("o JSON não traz uma lista"));
			return;
		}
		const TArray<TSharedPtr<FJsonValue>>& Items = Json->AsArray();
		FScriptArrayHelper Helper(Array, Data);
		if (bWrite)
		{
			Helper.EmptyAndAddValues(Items.Num());
		}
		else if (Helper.Num() != Items.Num())
		{
			Fail(Path, FString::Printf(TEXT("%d itens; no JSON, %d"), Helper.Num(), Items.Num()));
			return;
		}
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			Value(Array->Inner, UnitOf(Array->Inner, Unit), Helper.GetRawPtr(Index), Items[Index], FString::Printf(TEXT("%s[%d]"), *Path, Index));
		}
		return;
	}

	if (const FMapProperty* MapProperty = CastField<FMapProperty>(Property))
	{
		if (Json->Type != EJson::Object)
		{
			Fail(Path, TEXT("o JSON não traz um objeto"));
			return;
		}
		Map(MapProperty, Unit, Data, *Json->AsObject(), Path);
		return;
	}

	if (const FStructProperty* StructProperty = CastField<FStructProperty>(Property))
	{
		Struct(StructProperty, Unit, Data, Json, Path);
		return;
	}

	Scalar(Property, FactorOf(Unit), Data, Json, Path);
}

void FMindJson::Struct(const FStructProperty* Property, const FProperty* Unit, void* Data, const TSharedPtr<FJsonValue>& Json, const FString& Path)
{
	if (Property->Struct == TBaseStructure<FLinearColor>::Get())
	{
		Color(*static_cast<FLinearColor*>(Data), Json, Path);
		return;
	}
	if (Json->Type == EJson::Object)
	{
		Object(Property->Struct, Data, *Json->AsObject(), Path, Unit);
		return;
	}
	if (Json->Type != EJson::Array)
	{
		Fail(Path, TEXT("o JSON não traz objeto nem lista"));
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>& Items = Json->AsArray();
	if (Property->Struct == TBaseStructure<FVector>::Get())
	{
		Vector(*static_cast<FVector*>(Data), FactorOf(Unit), Items, Path);
		return;
	}

	TArray<const FProperty*> Fields;
	for (TFieldIterator<FProperty> It(Property->Struct); It; ++It)
	{
		Fields.Add(*It);
	}
	if (Fields.Num() == 1 && Fields[0]->IsA<FArrayProperty>())
	{
		// struct que só embrulha uma lista, porque a Unreal não aceita lista como valor de mapa
		Value(Fields[0], UnitOf(Fields[0], Unit), Fields[0]->ContainerPtrToValuePtr<void>(Data), Json, Path);
		return;
	}
	if (Fields.Num() != Items.Num())
	{
		Fail(Path, FString::Printf(TEXT("%s tem %d campos e a lista, %d itens"), *Property->Struct->GetName(), Fields.Num(), Items.Num()));
		return;
	}
	for (int32 Index = 0; Index < Fields.Num(); ++Index)
	{
		Value(Fields[Index], UnitOf(Fields[Index], Unit), Fields[Index]->ContainerPtrToValuePtr<void>(Data), Items[Index], FString::Printf(TEXT("%s[%d]"), *Path, Index));
	}
}

void FMindJson::Color(FLinearColor& Data, const TSharedPtr<FJsonValue>& Json, const FString& Path)
{
	const auto ToSrgb = [](float C) { return C <= 0.0031308f ? C * 12.92f : 1.055f * FMath::Pow(C, 1.0f / 2.4f) - 0.055f; };
	const FLinearColor Srgb(ToSrgb(Data.R), ToSrgb(Data.G), ToSrgb(Data.B), Data.A);
	const auto CheckHex = [&](const FString& Hex)
	{
		const auto ToByte = [](float C) { return static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(C, 0.0f, 1.0f) * 255.0f)); };
		const FColor Bytes(ToByte(Srgb.R), ToByte(Srgb.G), ToByte(Srgb.B), ToByte(Srgb.A));
		if (!Bytes.ToHex().Left(Hex.Len()).Equals(Hex, ESearchCase::IgnoreCase))
		{
			Fail(Path, FString::Printf(TEXT("cor %s; no JSON, %s"), *Bytes.ToHex(), *Hex));
		}
	};

	if (Json->Type == EJson::String)
	{
		++NumValues;
		if (bWrite)
		{
			Data = MindUnits::Color(FColor::FromHex(Json->AsString()).ReinterpretAsLinear());
		}
		else
		{
			CheckHex(Json->AsString());
		}
		return;
	}
	if (Json->Type != EJson::Object || !Json->AsObject()->HasField(TEXT("hex")))
	{
		Fail(Path, TEXT("o JSON não traz uma cor"));
		return;
	}
	const FJsonObject& Fields = *Json->AsObject();
	if (bWrite)
	{
		NumValues += 5;
		Data = MindUnits::Color(FLinearColor(Fields.GetNumberField(TEXT("r")), Fields.GetNumberField(TEXT("g")), Fields.GetNumberField(TEXT("b")), Fields.GetNumberField(TEXT("a"))));
		return;
	}
	Number(Srgb.R, Fields.GetNumberField(TEXT("r")), Path / TEXT("r"));
	Number(Srgb.G, Fields.GetNumberField(TEXT("g")), Path / TEXT("g"));
	Number(Srgb.B, Fields.GetNumberField(TEXT("b")), Path / TEXT("b"));
	Number(Srgb.A, Fields.GetNumberField(TEXT("a")), Path / TEXT("a"));
	++NumValues;
	CheckHex(Fields.GetStringField(TEXT("hex")));
}

void FMindJson::Vector(FVector& Data, double Factor, const TArray<TSharedPtr<FJsonValue>>& Json, const FString& Path)
{
	if (Json.Num() != 3)
	{
		Fail(Path, TEXT("o JSON não traz três números"));
		return;
	}
	const FVector Godot(Json[0]->AsNumber(), Json[1]->AsNumber(), Json[2]->AsNumber());
	if (bWrite)
	{
		NumValues += 3;
		Data = MindUnits::Direction(Godot) * Factor;
		return;
	}
	// trocar Y por Z duas vezes volta ao começo
	const FVector Actual = MindUnits::Direction(Data / Factor);
	Number(Actual.X, Godot.X, Path / TEXT("x"));
	Number(Actual.Y, Godot.Y, Path / TEXT("y"));
	Number(Actual.Z, Godot.Z, Path / TEXT("z"));
}

void FMindJson::Map(const FMapProperty* Property, const FProperty* Unit, void* Data, const FJsonObject& Json, const FString& Path)
{
	FScriptMapHelper Helper(Property, Data);
	const FProperty* KeyProperty = Property->KeyProp;
	const FProperty* ValueProperty = Property->ValueProp;
	if (bWrite)
	{
		Helper.EmptyValues(Json.Values.Num());
		for (const auto& Pair : Json.Values)
		{
			const FString Key(*Pair.Key);
			const int32 Index = Helper.AddDefaultValue_Invalid_NeedsRehash();
			Scalar(KeyProperty, 1.0, Helper.GetKeyPtr(Index), MakeShared<FJsonValueString>(Key), Path);
			--NumValues; // a chave não é um valor
			Value(ValueProperty, UnitOf(ValueProperty, Unit), Helper.GetValuePtr(Index), Pair.Value, Path / Key);
		}
		Helper.Rehash();
		return;
	}

	if (Helper.Num() != Json.Values.Num())
	{
		Fail(Path, FString::Printf(TEXT("%d entradas; no JSON, %d"), Helper.Num(), Json.Values.Num()));
	}
	for (const auto& Pair : Json.Values)
	{
		const FString Key(*Pair.Key);
		void* Found = nullptr;
		for (FScriptMapHelper::FIterator It(Helper); It && !Found; ++It)
		{
			FMindJson Same;
			Same.Scalar(KeyProperty, 1.0, Helper.GetKeyPtr(It), MakeShared<FJsonValueString>(Key), Path);
			Found = Same.Errors.IsEmpty() ? Helper.GetValuePtr(It) : nullptr;
		}
		if (Found)
		{
			Value(ValueProperty, UnitOf(ValueProperty, Unit), Found, Pair.Value, Path / Key);
		}
		else
		{
			Fail(Path / Key, TEXT("falta no mapa"));
		}
	}
}

void FMindJson::Scalar(const FProperty* Property, double Factor, void* Data, const TSharedPtr<FJsonValue>& Json, const FString& Path)
{
	if (const UEnum* Enum = EnumOf(Property))
	{
		++NumValues;
		const int64 Expected = EnumFromJson(Enum, TextOf(Json));
		const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property);
		const FNumericProperty* Integer = EnumProperty ? EnumProperty->GetUnderlyingProperty() : CastFieldChecked<FNumericProperty>(Property);
		if (Expected == INDEX_NONE)
		{
			Fail(Path, FString::Printf(TEXT("%s não tem o valor '%s'"), *Enum->GetName(), *TextOf(Json)));
		}
		else if (bWrite)
		{
			Integer->SetIntPropertyValue(Data, Expected);
		}
		else if (Integer->GetSignedIntPropertyValue(Data) != Expected)
		{
			Fail(Path, FString::Printf(TEXT("%s; no JSON, '%s'"), *Enum->GetNameStringByValue(Integer->GetSignedIntPropertyValue(Data)), *TextOf(Json)));
		}
		return;
	}

	if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
	{
		++NumValues;
		if (Json->Type != EJson::Boolean)
		{
			Fail(Path, TEXT("o JSON não traz verdadeiro ou falso"));
		}
		else if (bWrite)
		{
			Bool->SetPropertyValue(Data, Json->AsBool());
		}
		else if (Bool->GetPropertyValue(Data) != Json->AsBool())
		{
			Fail(Path, TEXT("verdadeiro e falso trocados"));
		}
		return;
	}

	if (const FNumericProperty* Numeric = CastField<FNumericProperty>(Property))
	{
		if (Json->Type != EJson::Number)
		{
			Fail(Path, TEXT("o JSON não traz um número"));
			return;
		}
		const double Expected = Json->AsNumber();
		if (Numeric->IsInteger())
		{
			++NumValues;
			if (Expected != FMath::RoundToDouble(Expected))
			{
				Fail(Path, FString::Printf(TEXT("%g não é inteiro"), Expected));
			}
			else if (bWrite)
			{
				Numeric->SetIntPropertyValue(Data, static_cast<int64>(Expected));
			}
			else if (Numeric->GetSignedIntPropertyValue(Data) != static_cast<int64>(Expected))
			{
				Fail(Path, FString::Printf(TEXT("%lld; no JSON, %lld"), Numeric->GetSignedIntPropertyValue(Data), static_cast<int64>(Expected)));
			}
		}
		else if (bWrite)
		{
			++NumValues;
			Numeric->SetFloatingPointPropertyValue(Data, Expected * Factor);
		}
		else
		{
			Number(Numeric->GetFloatingPointPropertyValue(Data) / Factor, Expected, Path);
		}
		return;
	}

	++NumValues;
	if (Json->Type != EJson::String && !(Json->Type == EJson::Boolean && Property->IsA<FNameProperty>()))
	{
		Fail(Path, TEXT("o JSON não traz um texto"));
		return;
	}
	const FString Expected = TextOf(Json);
	FString Actual;
	if (const FNameProperty* Name = CastField<FNameProperty>(Property))
	{
		if (bWrite)
		{
			Name->SetPropertyValue(Data, FName(*Expected));
		}
		const FName Current = Name->GetPropertyValue(Data);
		Actual = Current.IsNone() ? FString() : Current.ToString();
	}
	else if (const FTextProperty* Text = CastField<FTextProperty>(Property))
	{
		if (bWrite)
		{
			// a chave deixa o texto pronto para uma tradução futura
			Text->SetPropertyValue(Data, Expected.IsEmpty() ? FText::GetEmpty() : FText::AsLocalizable_Advanced(TEXT("Mind"), Path, Expected));
		}
		Actual = Text->GetPropertyValue(Data).ToString();
	}
	else if (const FStrProperty* String = CastField<FStrProperty>(Property))
	{
		if (bWrite)
		{
			String->SetPropertyValue(Data, Expected);
		}
		Actual = String->GetPropertyValue(Data);
	}
	else
	{
		Fail(Path, FString::Printf(TEXT("tipo de campo sem suporte: %s"), *Property->GetClass()->GetName()));
		return;
	}
	if (!Actual.Equals(Expected, ESearchCase::CaseSensitive))
	{
		Fail(Path, FString::Printf(TEXT("'%s'; no JSON, '%s'"), *Actual, *Expected));
	}
}

void FMindJson::Number(double Actual, double Expected, const FString& Path)
{
	++NumValues;
	// os JSON foram gravados com 5 casas decimais
	if (FMath::Abs(Actual - Expected) > 1e-5 * FMath::Max(1.0, FMath::Abs(Expected)))
	{
		Fail(Path, FString::Printf(TEXT("%.6g; no JSON, %.6g"), Actual, Expected));
	}
}

void FMindJson::Fail(const FString& Path, const FString& Reason)
{
	Errors.Add(Path + TEXT(": ") + Reason);
}
