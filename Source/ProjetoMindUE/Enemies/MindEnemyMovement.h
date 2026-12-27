#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "MindEnemyMovement.generated.h"

/** Anda na velocidade que o inimigo decidiu, com chão, degraus e paredes por conta do motor. */
UCLASS()
class PROJETOMINDUE_API UMindEnemyMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UMindEnemyMovement();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

	/** Velocidade média deste quadro, com passo, empurrões e afastamento. */
	FVector Planned = FVector::ZeroVector;

	FVector GetFeet() const;
};
