#pragma once

#include "Fx/MindShown.h"

class AMindHero;

/**
 * Desenha o que as regras mantêm no ar ou no chão: ondas, orbes, pragas, avisos de perigo, essências e portões abertos.
 * A cada quadro compara as listas delas com o que já está à mostra; as regras não sabem que são desenhadas.
 */
class FMindSpellView
{
public:
	void Update(UMindFx& Fx, const AMindHero& Hero);
	void Clear(UMindFx& Fx);

private:
	void ShowWaves(UMindFx& Fx, const AMindHero& Hero);
	void ShowOrbs(UMindFx& Fx);
	void ShowPlagues(UMindFx& Fx);
	void ShowWarnings(UMindFx& Fx);
	void ShowEssences(UMindFx& Fx);
	void ShowGates(UMindFx& Fx);

	FMindShownList Waves;
	FMindShownList Orbs;
	FMindShownList Plagues;
	FMindShownList Warnings;
	FMindShownList Essences;
	FMindShownList Gates;
};
