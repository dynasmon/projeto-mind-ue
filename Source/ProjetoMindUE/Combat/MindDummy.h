#pragma once

#include "Combat/MindTarget.h"
#include "GameFramework/Actor.h"
#include "MindDummy.generated.h"

class AMindDummySpawn;
class UCapsuleComponent;
class UStaticMeshComponent;

/** Boneco de treino: balança com os golpes, voa, tomba e volta (scripts/combat/dummy.gd). */
UCLASS()
class PROJETOMINDUE_API AMindDummy : public AActor
{
	GENERATED_BODY()

public:
	AMindDummy();

	/** Antes de `BeginPlay`. */
	void Setup(FName InModel, int32 Hp);
	UMindTarget& GetTarget() const { return *Target; }
	/** Guarda o boneco enquanto há luta de verdade, ou o traz de volta inteiro. */
	void SetPresent(bool bPresent);
	/** Quanto já tombou: 0 de pé, 1 no chão. */
	double GetFall() const { return Fall; }

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLanded, const FVector&, double /*força, de 0 a 1*/);
	/** Bateu no chão, depois de voar ou ao tombar. */
	FOnLanded OnLanded;

private:
	void HandleStrike(const FMindBlow& Blow);
	void Fly(double Delta);
	void Wobble(double Delta);
	void Topple(double Delta);
	void Revive();
	void Place();

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> Base;

	/** Gira e sobe; o corpo e a colisão vão junto. */
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<USceneComponent> Pivot;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UCapsuleComponent> Blocker;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindTarget> Target;

	FName Model = TEXT("dummy");
	/** Inclinação do corpo, em radianos, como vetor de rotação; Z é a torção. */
	FVector Tilt = FVector::ZeroVector;
	FVector TiltSpeed = FVector::ZeroVector;
	FVector FallAxis = FVector::XAxisVector;
	double Fall = 0.0;
	double FallSpeed = 0.0;
	double RespawnLeft = 0.0;
	double Flash = 0.0;
	double Dissolve = 0.0;
	double Eyes = 0.35;
	bool bFlew = false;
};
