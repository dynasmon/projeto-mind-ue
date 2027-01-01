#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class UInputMappingContext;

/**
 * As teclas em uso: o mapeamento do projeto mais as trocas que o jogador fez nas opções (scripts/core/settings.gd, rebind).
 * As ações que se podem trocar estão em `Settings.Rebindable`, com o nome do original: `move_forward`, `dash`, `skill_1`.
 * O controle não muda.
 */
namespace MindBindings
{
	/** O mapeamento que vale agora. É sempre o mesmo objeto: só o conteúdo muda. */
	PROJETOMINDUE_API const UInputMappingContext& GetContext();
	/** Refaz o mapeamento a partir do original e das trocas guardadas nas opções. */
	PROJETOMINDUE_API void Rebuild();

	/** A tecla ou o botão do mouse desta ação. */
	PROJETOMINDUE_API FKey GetKey(FName Action);
	/** Põe a ação nesta tecla. Se ela já era de outra ação, as duas trocam. */
	PROJETOMINDUE_API void Rebind(FName Action, const FKey& Key);
	/** Serve para uma ação: tecla comum ou botão do mouse. A roda e o Esc não. */
	PROJETOMINDUE_API bool CanUse(const FKey& Key);
}
