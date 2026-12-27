#pragma once

#include "CoreMinimal.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "World/MindRain.h"

/** O nível da praça, para os testes. */
namespace MindPlaza
{
	inline const TCHAR* const Map = TEXT("/Game/Mind/Maps/L_Praca");

	/** Se o nível já está aberto, confere como ele está: abrir de novo jogaria fora o que alguém ainda não gravou. */
	inline UWorld* Open(FAutomationTestBase& Test)
	{
		const UWorld* Current = GEditor->GetEditorWorldContext().World();
		if (!Current || Current->GetPackage()->GetName() != Map)
		{
			// o motor avisa isto ao fechar qualquer nível que tenha navegação
			Test.AddExpectedMessagePlain(TEXT("Unable to find RecastNavMesh instance while trying to create UCrowdManager instance"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
			FAutomationEditorCommonUtils::LoadMap(Map);
		}
		return GEditor->GetEditorWorldContext().World();
	}

	/** Os atores que Scripts/montar_praca.py criou, pelo nome em praca.json ou por `Ambiente/<nome>`. */
	inline TMap<FString, AActor*> Actors(const UWorld* World, TArray<FString>& Errors)
	{
		TMap<FString, AActor*> Result;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(TEXT("Praca")))
			{
				const FString Key = It->Tags.IsValidIndex(1) ? It->Tags[1].ToString() : FString();
				if (Key.IsEmpty() || Result.Contains(Key))
				{
					Errors.Add(FString::Printf(TEXT("%s: ator sem nome ou repetido"), *It->GetActorLabel()));
				}
				Result.Add(Key, *It);
			}
		}
		return Result;
	}

	/** O mapa da chuva: até que altura, em cm, vai a malha mais alta de cada ponto. Onde não há malha nenhuma, um número muito baixo. */
	class FHeights
	{
	public:
		explicit FHeights(const AMindRain& Rain) : Size(Rain.Heights->Source.GetSizeX()), Cell(Rain.SideM * 100.0 / Size)
		{
			TArray64<uint8> Bytes;
			Rain.Heights->Source.GetMipData(Bytes, 0);
			Values.Append(reinterpret_cast<const FFloat16*>(Bytes.GetData()), Size * Size);
		}

		double At(const FVector& Place) const
		{
			const int32 X = FMath::FloorToInt32(Place.X / Cell + Size / 2.0), Y = FMath::FloorToInt32(Place.Y / Cell + Size / 2.0);
			return X >= 0 && Y >= 0 && X < Size && Y < Size ? double(Values[Y * Size + X].GetFloat()) : -1.0e9;
		}

		int32 Size;
		double Cell;
		TArray<FFloat16> Values;
	};
}
