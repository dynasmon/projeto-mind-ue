#pragma once

#include "CoreMinimal.h"

/**
 * Rege a música da luta (scripts/core/conductor.gd). Os arranjos do mesmo tema, do lento ao metal mais pesado, tocam em sincronia;
 * aqui se decide quanto de cada um se ouve. O tempo vem da própria música: toda subida chega na batida e toda descida começa no compasso.
 */
class PROJETOMINDUE_API FMindConductor
{
public:
	FMindConductor() { Reset(); }

	/** Do começo: só o arranjo lento. */
	void Reset();
	/** A luta recomeçou: volta direto ao arranjo pedido, sem descer degrau por degrau. */
	void Relax() { bDrop = true; }
	/** `Now`: tempo da música, sempre crescente. `Target`: o arranjo que a luta pede. `Step`: a duração do quadro, para acertar a batida mais próxima. */
	void Advance(double Now, int32 Target, double Step);

	/** O arranjo que manda agora, de 0 (lento) a 7 (metal). */
	int32 GetLevel() const { return Level; }
	/** A parte de cada arranjo. Somam 1. */
	const TArray<double>& GetParts() const { return Parts; }
	/** Volume de um arranjo, de 0 a 1. */
	double GetVolume(int32 Index) const;

	DECLARE_DELEGATE_OneParam(FOnSurged, int32);
	/** Um arranjo mais pesado acabou de entrar, em cima da batida. */
	FOnSurged OnSurged;

private:
	void Begin(double Now, double InEnd, bool bUp);
	void Mix(double Now, double Step);

	TArray<double> Parts;
	/** As partes quando a troca em curso começou. */
	TArray<double> Before;
	int32 Level = 0;
	/** O arranjo que espera a hora de entrar, ou -1, e a hora marcada. */
	int32 Next = INDEX_NONE;
	double At = 0.0;
	/** A troca em curso. Sem nenhuma, `End` é 0. */
	double Start = 0.0;
	double End = 0.0;
	bool bRising = false;
	/** Desde quando a luta pede menos, ou -1. */
	double Cold = -1.0;
	/** Depois de subir, não desce antes desta hora. */
	double Held = 0.0;
	bool bDrop = false;
};
