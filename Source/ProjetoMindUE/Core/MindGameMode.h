#pragma once

#include "GameFramework/GameModeBase.h"
#include "MindGameMode.generated.h"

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

	/** Onde o herói começou. */
	FVector Start = FVector::ZeroVector;
};
