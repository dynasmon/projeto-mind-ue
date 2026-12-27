#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindSiege.generated.h"

/**
 * Procura na praça os lugares em que o herói ficaria a salvo: põe-no parado em cada canto, vão e caixote, manda um inimigo atrás dele e cobra um
 * golpe certeiro. Só existe com `-MindCerco=classe:parte/partes` na linha de comando, por exemplo `-MindCerco=ork_bruto:0/6`.
 */
UCLASS()
class UMindSiege : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FSpot
	{
		FVector Feet = FVector::ZeroVector;
		/** De onde o inimigo parte. */
		FVector From = FVector::ZeroVector;
	};

	void Begin();
	/** Os lugares em que o herói cabe com alguma coisa a menos de um metro e meio dele. */
	void FindSpots();
	void Next();

	FName Class;
	TArray<FSpot> Spots;
	int32 Current = INDEX_NONE;
	double Time = 0.0;
	bool bStruck = false;
	double Slowest = 0.0;
	double Total = 0.0;
	int32 Safe = 0;
};
