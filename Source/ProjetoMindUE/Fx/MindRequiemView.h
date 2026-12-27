#pragma once

#include "Fx/MindFx.h"

class AMindHero;
enum class EMindRequiemBeat : uint8;

/** O espetáculo do Réquiem Carmesim: cortes que ficam no ar, vultos, penas, pétalas e o estalo (scripts/combat/requiem.gd). */
class FMindRequiemView
{
public:
	void Handle(UMindFx& Fx, AMindHero& Hero, EMindRequiemBeat Beat, const FVector& From, const FVector& To);
	/** Os cortes nascem largos e afinam. `Now`: segundos do mundo. */
	void Update(UMindFx& Fx, double Now);

private:
	void Click(UMindFx& Fx, AMindHero& Hero, const FVector& Home);

	struct FCut
	{
		FMindFxHandle Line;
		double Born = 0.0;
	};
	TArray<FCut> Cuts;
};
