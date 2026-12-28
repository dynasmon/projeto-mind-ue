#pragma once

#include "Components/ActorComponent.h"
#include "MindEclipse.generated.h"

class AMindHero;
class UMindTarget;

/** O que acontece a cada instante do especial, para som e efeitos. */
enum class EMindEclipseBeat : uint8
{
	Started,
	/** O sino da catedral, três vezes. */
	Bell,
	/** Um anel de pináculos rasga o chão. */
	Ring,
	/** O sol começa a arrastar todos para o centro. */
	Drag,
	/** O sol desaba numa coluna de luz. */
	Fall,
	/** Acabou, ou foi interrompido. */
	Ended
};

/**
 * Missa do Eclipse, o especial do mago (scripts/combat/eclipse_mass.gd). Ele levita, um selo de catedral cobre a praça e o sol
 * se apaga: pináculos rasgam o chão em três anéis, o sol negro arrasta todos para o centro e desaba. A cor segue o foco em uso.
 */
UCLASS()
class PROJETOMINDUE_API UMindEclipse : public UActorComponent
{
	GENERATED_BODY()

public:
	void Start();
	void Advance(double Delta);
	/** Interrompe sem espetáculo: recomeço da partida ou troca de classe. */
	void Abort();

	bool IsActive() const { return bActive; }
	/** Segundos desde o começo. */
	double GetTime() const { return Time; }
	/** O chão no centro do selo. */
	const FVector& GetHome() const { return Home; }

	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBeat, EMindEclipseBeat, int32 /*qual sino ou qual anel, de 0 a 2*/);
	FOnBeat OnBeat;

private:
	AMindHero& Hero() const;
	void Raise(int32 Ring);
	void Drag(double Delta);
	void Fall();
	void Finish();

	bool bActive = false;
	double Time = 0.0;
	FVector Home = FVector::ZeroVector;
	int32 Bells = 0;
	int32 Rings = 0;
	bool bFloating = false;
	bool bDragging = false;
	bool bFallen = false;
	double Wait = 0.0;
	/** Cada um é atingido por um só anel. */
	TArray<TWeakObjectPtr<UMindTarget>> Struck;
};
