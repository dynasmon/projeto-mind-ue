#pragma once

#include "Components/ActorComponent.h"
#include "MindRequiem.generated.h"

class AMindHero;
class UMindTarget;

/** O que acontece a cada instante do especial, para som e efeitos. */
enum class EMindRequiemBeat : uint8
{
	Started,
	/** O corpo some. */
	Vanished,
	/** Um corte atravessa a praça, de `From` a `To`. */
	Cut,
	/** Reaparece ajoelhado. */
	Returned,
	/** A espada desliza na bainha. */
	Sheathing,
	/** O estalo: todos os cortes se abrem. */
	Click,
	/** Acabou, ou foi interrompido. */
	Ended
};

/**
 * Réquiem Carmesim, o especial do guerreiro (scripts/combat/requiem.gd). O mundo fica preto e branco e os inimigos param:
 * o herói some, corta a praça inteira, reaparece ajoelhado e guarda a espada. No estalo da bainha, todos os cortes se abrem.
 */
UCLASS()
class PROJETOMINDUE_API UMindRequiem : public UActorComponent
{
	GENERATED_BODY()

public:
	void Start();
	void Advance(double Delta);
	/** Interrompe sem espetáculo: recomeço da partida. */
	void Abort();

	bool IsActive() const { return bActive; }
	/** Segundos desde o começo. */
	double GetTime() const { return Time; }

	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnBeat, EMindRequiemBeat, const FVector& /*de*/, const FVector& /*até*/);
	FOnBeat OnBeat;

private:
	AMindHero& Hero() const;
	void Cut();
	void Click();
	void Finish();

	bool bActive = false;
	double Time = 0.0;
	int32 Cuts = 0;
	/** O que já aconteceu. */
	bool bVanished = false;
	bool bReturned = false;
	bool bSheathing = false;
	bool bClicked = false;
	/** Onde o herói reaparece: usado no ar, o especial termina no chão. */
	FVector Home = FVector::ZeroVector;
	double HomeYaw = 0.0;
};
