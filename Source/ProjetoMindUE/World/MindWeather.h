#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindWeather.generated.h"

/** O tempo na praça: vento, chuva e relâmpagos. Quem precisa saber do tempo pergunta aqui. */
UCLASS()
class PROJETOMINDUE_API UMindWeather : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Vento num ponto, em cm/s: uma brisa constante com rajadas que atravessam a praça. */
	static FVector GetWind(const UWorld* World, const FVector& At);
};
