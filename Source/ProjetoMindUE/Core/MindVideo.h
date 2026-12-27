#pragma once

#include "CoreMinimal.h"

/**
 * Opções de vídeo de `settings.gd`. A imagem 3D é desenhada na resolução escolhida e, com a resolução dinâmica ligada,
 * desce sozinha quando a placa de vídeo não segura a meta de quadros. A interface fica sempre na resolução da tela.
 */
namespace MindVideo
{
	/** Só no jogo empacotado: grava os padrões do original na primeira abertura e, em todas, liga o que está gravado. */
	PROJETOMINDUE_API void Start();
	PROJETOMINDUE_API void ToggleFullscreen();
	/** Troca entre a imagem cheia e a leve, que o TSR amplia. Provisório: vira opção no menu da Fase 7. */
	PROJETOMINDUE_API void ToggleLightImage();

	/** Parte da resolução da tela em que a imagem 3D é desenhada agora, de 0 a 1. */
	PROJETOMINDUE_API double GetImageScale();
	/** Meta da resolução dinâmica, em milissegundos por quadro: 60 quadros por segundo, ou o limite escolhido, se for menor. */
	PROJETOMINDUE_API double GetGoal(double FpsLimit);
}
