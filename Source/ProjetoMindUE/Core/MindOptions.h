#pragma once

#include "Data/MindPresentationRules.h"
#include "InputCoreTypes.h"

/**
 * O que o jogador escolheu (scripts/core/settings.gd): vídeo, som, controles, acessibilidade, personagem e recordes.
 * Começa sempre pelos padrões do jogo. Só uma sessão de verdade chama `Load`, e só depois disso `Save` toca no disco:
 * testes, ensaios e robôs nunca leem nem mudam o arquivo do jogador.
 */
namespace MindOptions
{
	/** O que vale agora. */
	PROJETOMINDUE_API const FMindSettingsDefaults& Get();
	/** Muda o que quiser e, se algo mudou mesmo, avisa. Valores fora do alcance voltam para ele. */
	PROJETOMINDUE_API void Change(TFunctionRef<void(FMindSettingsDefaults&)> Edit);
	/** Muda uma opção pelo nome do campo, como ele fica no arquivo. Falso se o nome ou o valor não servirem. */
	PROJETOMINDUE_API bool Set(FName Field, const FString& Value);
	/** Volta aos padrões e às teclas de fábrica. Personagem, portão e recordes ficam. */
	PROJETOMINDUE_API void Restore();
	/** Tudo como na primeira vez, e de novo sem tocar no disco. */
	PROJETOMINDUE_API void Forget();

	/** As teclas trocadas pelo jogador, pelo nome da ação: `dash`, `move_forward`. Quem as aplica é MindBindings. */
	PROJETOMINDUE_API const TMap<FName, FKey>& GetKeys();
	PROJETOMINDUE_API void SetKeys(const TMap<FName, FKey>& Keys);

	/** Lê o arquivo do jogador. Falso se ainda não existe. */
	PROJETOMINDUE_API bool Load();
	PROJETOMINDUE_API void Save();
	/** Uma sessão de verdade: o que mudar é guardado. */
	PROJETOMINDUE_API bool IsKept();

	/** As opções em texto, uma por linha, e de volta. O que não se entende fica no padrão. */
	PROJETOMINDUE_API FString Write();
	PROJETOMINDUE_API void Read(const FString& Text);

	PROJETOMINDUE_API FSimpleMulticastDelegate& OnChanged();

	/** O controle desliza de 0 a 1, e o ouvido percebe o quadrado. */
	PROJETOMINDUE_API double GetVolume(double Slider);
}
