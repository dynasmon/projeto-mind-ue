#pragma once

#include "Engine/EngineBaseTypes.h"

class AMindHero;
struct FKey;

/** O que as ferramentas que jogam sozinhas têm em comum. */
namespace MindRobot
{
	/** Há um roteiro ou um robô no lugar do jogador. */
	bool IsPlaying();
	/** Há uma pessoa jogando: nem roteiro, nem robô, nem teste. Só então o jogo abre no menu e guarda as opções. */
	bool IsPerson();
	/** Uma tecla de verdade, como se viesse do aparelho. */
	void Press(const UWorld& World, const FKey& Key, EInputEvent Event);
}

/**
 * Joga como uma pessoa mediana: vai até o mais próximo, bate, atira no que está longe, gasta as habilidades e às vezes esquiva
 * (tools/balance.gd). Compara armas e dificuldades com números e enche a praça de luta nos ensaios.
 */
class FMindBot
{
public:
	/** De 0 a 1: com que frequência percebe um golpe chegando. */
	double Reflex = 0.6;

	/** Um quadro no lugar do jogador. */
	void Advance(AMindHero& Hero, double Delta);

private:
	void Think(AMindHero& Hero);
	void Walk(AMindHero& Hero) const;

	/** Segundos até a próxima decisão. */
	double Clock = 0.0;
	/** À frente e à direita da câmera. */
	FVector2D Way = FVector2D::ZeroVector;
	bool bRun = false;
};
