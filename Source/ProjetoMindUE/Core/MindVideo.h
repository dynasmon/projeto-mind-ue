#pragma once

#include "CoreMinimal.h"

/**
 * Aplica as opções de vídeo (scripts/core/settings.gd). A imagem 3D é desenhada na resolução escolhida e, com a resolução dinâmica ligada,
 * desce sozinha quando a placa de vídeo não segura a meta de quadros. A interface fica sempre na resolução da tela.
 * No editor nada muda: lá quem manda é ele.
 */
namespace MindVideo
{
	/** Baixa, Média, Alta e Ultra são os níveis 0 a 3 da Unreal. */
	inline constexpr int32 Highest = 3;

	/** Ao abrir: põe em vigor as opções guardadas, e passa a acompanhar as mudanças. `bFirstTime`: ainda não havia opções guardadas. */
	PROJETOMINDUE_API void Start(bool bFirstTime);
	/** Leva à Unreal o que mudou nas opções desde a última vez. */
	PROJETOMINDUE_API void Apply();
	PROJETOMINDUE_API void ToggleFullscreen();

	/** A qualidade em uso, de 0 a 3, também quando ela é automática. */
	PROJETOMINDUE_API int32 GetLevel();
	/**
	 * A qualidade automática mede a placa de vídeo atrás da tela de carregamento, uma vez por placa. Chamado a cada quadro com a praça já assentada;
	 * verdadeiro quando não há mais nada a medir.
	 */
	PROJETOMINDUE_API bool Tune();

	/** Parte da resolução da tela em que a imagem 3D é desenhada agora, de 0 a 1. */
	PROJETOMINDUE_API double GetImageScale();
	/** Até onde ela pode ir: a escolha do jogador ou, na qualidade automática, o que cabe no nível. */
	PROJETOMINDUE_API double GetLargestScale(double Chosen, int32 Quality, int32 Level, double Pixels);
	/** Meta da resolução dinâmica, em milissegundos por quadro: 60 quadros por segundo, ou o limite escolhido, se for menor. */
	PROJETOMINDUE_API double GetGoal(double FpsLimit);
}
