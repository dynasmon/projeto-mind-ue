#pragma once

#include "CoreMinimal.h"

/** Nomes das teclas como a interface os mostra. "LMB", "RMB" e as setas do controle viram desenhos no pintor. */
namespace MindKeys
{
	FString GetLabel(const FKey& Key);
	/** A primeira tecla da ação no aparelho pedido, lida do mapeamento em uso. */
	FString GetLabel(FName Action, bool bPad);
}
