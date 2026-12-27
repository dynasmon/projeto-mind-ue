#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindHexes.generated.h"

class AMindEnemy;
class AMindHero;

/** Orbe do xamã em voo. */
struct FMindHexOrb
{
	/** Não se repete: quem desenha sabe qual é qual. */
	int32 Id = 0;
	FVector At = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	double Left = 0.0;
	double Damage = 0.0;
	double Push = 0.0;
	TWeakObjectPtr<AMindEnemy> From;
};

/** O que os inimigos lançam (scripts/enemies/hexes.gd): por enquanto só os orbes; a praga e o anel rasteiro ainda faltam. */
UCLASS()
class PROJETOMINDUE_API UMindHexes : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void ThrowOrb(AMindEnemy& From, AMindHero& At, const FVector& Hand, double Damage, double Push);
	/** Um golpe do herói desfaz os orbes no caminho. Devolve quantos. */
	int32 Cut(const FVector& Center, double Reach);
	void Clear() { Orbs.Reset(); }

	const TArray<FMindHexOrb>& GetOrbs() const { return Orbs; }

	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBurst, const FVector&, bool /*acertou o herói*/);
	FOnBurst OnBurst;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void Burst(int32 Index, bool bLanded);

	TArray<FMindHexOrb> Orbs;
	TWeakObjectPtr<AMindHero> Hero;
	int32 Count = 0;
};
