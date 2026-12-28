#pragma once

#include "Fx/MindFx.h"

class AMindHero;
class UMindTarget;
enum class EMindSpellBeat : uint8;
struct FMindAttack;
struct FMindSpell;

/** Uma magia em curso e as peças que a mostram. */
struct FMindSpellShown
{
	explicit FMindSpellShown(const TSharedRef<FMindSpell>& InSpell) : Spell(InSpell) {}

	TSharedRef<const FMindSpell> Spell;
	TArray<FMindFxHandle, TInlineAllocator<12>> Pieces;
	/** Segundos até soltar o próximo rastro. */
	double Clock = 0.0;
	/** Para onde o mago olhava no lançamento, em graus. */
	double Yaw = 0.0;
	bool bSeen = true;
};

/**
 * O desenho das magias do Mago (scripts/fx/mage_art.gd): só compõe peças de UMindFx a partir do que Combat/MindMage conta.
 * Os clarões respondem aos instantes de cada magia; o que voa, gira ou prende é levado ao lugar a cada quadro.
 */
class FMindMageView
{
public:
	/** O gesto começou: o foco acende e, nas magias maiores, um selo se abre sob os pés. */
	void WindUp(UMindFx& Fx, const AMindHero& Hero, const FMindAttack& Attack) const;
	void Handle(UMindFx& Fx, const AMindHero& Hero, EMindSpellBeat Beat, const FMindAttack& Attack, const FVector& From, const FVector& To) const;
	void Update(UMindFx& Fx, const AMindHero& Hero);

private:
	void ShowSpells(UMindFx& Fx, const AMindHero& Hero);
	void ShowGlass(UMindFx& Fx, const AMindHero& Hero);
	void ShowChains(UMindFx& Fx, const AMindHero& Hero);
	void ShowChannel(UMindFx& Fx, const AMindHero& Hero);

	/** Alguém preso pelas correntes. */
	struct FBound
	{
		TWeakObjectPtr<UMindTarget> Target;
		FMindFxHandle Links;
		/** Por onde sai a primeira das quatro, em radianos. */
		double Turn = 0.0;
		bool bSeen = true;
	};

	TArray<FMindSpellShown> Spells;
	TArray<FBound> Bound;
	/** A cauda de cada caco de vitral no ar. */
	TMap<int32, FMindFxHandle> Glass;
	/** A magia do botão secundário; nula enquanto ele está solto. */
	const FMindAttack* Channel = nullptr;
	TArray<FMindFxHandle, TInlineAllocator<5>> Held;
	double HeldClock = 0.0;
};
