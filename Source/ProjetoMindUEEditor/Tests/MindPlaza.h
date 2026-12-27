#pragma once

#include "CoreMinimal.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"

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
}
