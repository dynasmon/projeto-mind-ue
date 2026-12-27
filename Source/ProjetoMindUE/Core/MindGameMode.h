#pragma once

#include "GameFramework/GameModeBase.h"
#include "MindGameMode.generated.h"

/** Monta o nível: o herói na praça, os bonecos nos marcadores, e a apresentação ligada às regras. O resto é de UMindMatch. */
UCLASS()
class PROJETOMINDUE_API AMindGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AMindGameMode();

	virtual void StartPlay() override;
};
