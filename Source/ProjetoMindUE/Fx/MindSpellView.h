#pragma once

#include "Fx/MindFx.h"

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
	struct FShown
	{
		TArray<FMindFxHandle, TInlineAllocator<5>> Pieces;
		double Clock = 0.0;
		bool bSeen = false;
	};
	using FShownMap = TMap<int32, FShown>;

	/** Quem entrou na lista ganha peças, quem saiu as perde. */
	template <typename TItem>
	static void Sync(UMindFx& Fx, FShownMap& Shown, const TArray<TItem>& Items, TFunctionRef<void(const TItem&, FShown&)> Make, TFunctionRef<void(const TItem&, FShown&)> Move);

	void ShowWaves(UMindFx& Fx, const AMindHero& Hero);
	void ShowOrbs(UMindFx& Fx);
	void ShowPlagues(UMindFx& Fx);
	void ShowWarnings(UMindFx& Fx);
	void ShowEssences(UMindFx& Fx);
	void ShowGates(UMindFx& Fx);

	FShownMap Waves;
	FShownMap Orbs;
	FShownMap Plagues;
	FShownMap Warnings;
	FShownMap Essences;
	FShownMap Gates;
};
