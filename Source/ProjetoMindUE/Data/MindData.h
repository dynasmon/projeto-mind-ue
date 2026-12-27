#pragma once

#include "CoreMinimal.h"

class UMindCatalog;
class UMindEnemyData;
class UMindRules;
class UMindWeaponData;

/** Onde o código do jogo pega os dados. Cada asset é carregado uma vez e fica na memória até o jogo fechar. */
namespace MindData
{
	PROJETOMINDUE_API const UMindRules& Rules();
	PROJETOMINDUE_API const UMindWeaponData& Weapon(FName Id);
	PROJETOMINDUE_API const UMindEnemyData& Enemy(FName Id);

	/** `Hero`, `Goblin`, `Weapons`, `Dummies`, `Fx` ou `Sounds`. */
	PROJETOMINDUE_API const UMindCatalog& Catalog(FName Id);

	/** Chamado quando o módulo sai. */
	void Release();
}
