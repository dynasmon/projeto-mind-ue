#pragma once

#include "CoreMinimal.h"
#include "Engine/TargetPoint.h"
#include "MindDummySpawn.generated.h"

/** Onde nasce um boneco de treino, olhando para a frente do marcador. */
UCLASS()
class PROJETOMINDUE_API AMindDummySpawn : public ATargetPoint
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boneco")
	int32 Hp = 250;

	/** Qual boneco: `dummy`, `dummy_b` ou `dummy_heavy`. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boneco")
	FName Model;
};
