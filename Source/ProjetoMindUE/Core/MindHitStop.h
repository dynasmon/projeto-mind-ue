#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindHitStop.generated.h"

/**
 * Dono único da velocidade do tempo: a pausa de impacto, com prazo em tempo real (scripts/core/game.gd).
 * A pausa termina no meio de um quadro se for preciso, então dura o mesmo a 30 ou a 240 quadros por segundo.
 */
UCLASS()
class PROJETOMINDUE_API UMindHitStop : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Segundos de tempo real. Um pedido maior que o atual estende a pausa; um menor não a encurta. */
	void Stop(double Seconds);
	bool IsStopped() const { return Left > 0.0; }
	/** Falso nas medições: lá os segundos são os do jogo. */
	bool bEnabled = true;

	/** Segundos reais do quadro, com teto: tremor e câmera não congelam junto com o golpe. */
	static double GetRealDelta(const UWorld& World);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void Apply(double FrameTime);

	double Left = 0.0;
};
