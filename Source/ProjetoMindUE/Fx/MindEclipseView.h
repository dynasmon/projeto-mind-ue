#pragma once

#include "Fx/MindFx.h"

class AMindHero;
class UMindEclipse;
enum class EMindEclipseBeat : uint8;

/** O espetáculo da Missa do Eclipse: o selo que cobre a praça, o sol negro, os pináculos e a coluna do fim (scripts/combat/eclipse_mass.gd). */
class FMindEclipseView
{
public:
	/** `Ring`: qual anel, de 0 a 2, em EMindEclipseBeat::Ring. */
	void Handle(UMindFx& Fx, const AMindHero& Hero, EMindEclipseBeat Beat, int32 Ring);
	/** O sol nasce, treme e se encolhe antes de desabar. */
	void Update(UMindFx& Fx, const UMindEclipse& Mass);

private:
	void Open(UMindFx& Fx, const AMindHero& Hero, const FVector& Home);
	void Raise(UMindFx& Fx, const FVector& Home, int32 Ring);
	void Fall(UMindFx& Fx, const FVector& Home);

	/** A cor do foco em uso quando o especial começou. */
	FLinearColor Color;
	FMindFxHandle Sun;
	FMindFxHandle Lamp;
	FMindFxHandle Seal;
	FMindFxHandle Spires;
	FMindFxHandle Suck;
};
