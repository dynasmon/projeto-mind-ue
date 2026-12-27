#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindCasings.generated.h"

class UStaticMeshComponent;

/** Cápsulas que saltam das pistolas, quicam na pedra e ficam um pouco no chão (scripts/fx/fx.gd, casing). */
UCLASS()
class PROJETOMINDUE_API UMindCasings : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Drop(const FVector& At, const FVector& Velocity);
	void Clear();

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnLanded, const FVector&);
	/** O primeiro toque no chão, que é o que se ouve. */
	FOnLanded OnLanded;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
	struct FCasing
	{
		TWeakObjectPtr<UStaticMeshComponent> Body;
		FVector Velocity = FVector::ZeroVector;
		/** Eixo do giro, em radianos por segundo. */
		FVector Spin = FVector::ZeroVector;
		double Left = 0.0;
		int32 Bounces = 0;
	};
	FCasing& Take();

	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;

	TArray<FCasing> Casings;
};
