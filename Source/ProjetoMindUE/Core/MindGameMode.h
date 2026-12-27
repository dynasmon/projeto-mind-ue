#pragma once

#include "GameFramework/GameModeBase.h"
#include "MindGameMode.generated.h"

class AMindHero;

/** A partida: põe o herói na praça, os bonecos nos marcadores, e liga a apresentação às regras. */
UCLASS()
class PROJETOMINDUE_API AMindGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMindGameMode();

	virtual void StartPlay() override;

private:
	void HandleHeroDied();
	/** Põe o herói onde a partida começa, com a câmera atrás dele. */
	void PlaceAtStart(AMindHero& Hero) const;

	/** Onde o herói começou e para onde olhava. */
	FVector Start = FVector::ZeroVector;
	double StartYaw = 0.0;
};
