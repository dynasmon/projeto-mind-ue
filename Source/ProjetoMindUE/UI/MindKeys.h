#pragma once

#include "CoreMinimal.h"

enum class EMindPad : uint8;

/** Nomes das teclas como a interface os mostra. "LMB", "RMB", as setas do controle e os símbolos de PlayStation viram desenhos no pintor. */
namespace MindKeys
{
	FString GetLabel(const FKey& Key);
	/** A primeira tecla da ação no aparelho pedido, com as trocas que o jogador fez. */
	FString GetLabel(FName Action, bool bPad);
	/** As quatro teclas de andar, frente, esquerda, trás e direita, ou o direcional do controle. */
	TArray<FString> GetMoveLabels(bool bPad);
	/** O controle em uso: os de PlayStation têm outros nomes nos botões. */
	void UsePad(EMindPad Model);
}
