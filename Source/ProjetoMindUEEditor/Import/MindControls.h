#pragma once

#include "CoreMinimal.h"

/**
 * As teclas de `Dados/controles.json` como assets do Enhanced Input: uma ação `IA_*` por ação da Godot e o contexto `IMC_Mind`.
 * As quatro direções de `move_*` viram uma ação só, `IA_Move` (X direita, Y frente); as de `look_*`, `IA_Look` (X direita, Y cima).
 */
class FMindControls
{
public:
	/** Cria ou refaz os assets. Só grava o que mudou. */
	void Import();

	/** Confere cada tecla do JSON simulando o aperto e olhando o valor que chega à ação. */
	void Compare();

	TArray<FString> Errors;
	int32 NumValues = 0;

	/** Zonas mortas de ações sem eixo analógico: não têm efeito em nenhum dos dois motores. */
	int32 NumSkipped = 0;
};
