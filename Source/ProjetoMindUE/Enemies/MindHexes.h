#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindHexes.generated.h"

class AMindEnemy;
class AMindHero;
struct FMindEnemyAttack;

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

/** Praga: o círculo avisa, depois o chão se abre. */
struct FMindPlague
{
	int32 Id = 0;
	FVector At = FVector::ZeroVector;
	double Radius = 0.0;
	double Left = 0.0;
	double Damage = 0.0;
	TWeakObjectPtr<AMindEnemy> From;
};

/** Anel rasteiro que corre da pancada para fora. */
struct FMindGroundRing
{
	FVector At = FVector::ZeroVector;
	double Radius = 0.0;
	double Damage = 0.0;
	bool bStruck = false;
	TWeakObjectPtr<AMindEnemy> From;
};

/** O que os inimigos lançam: orbes e pragas do xamã, anéis de choque dos orks (scripts/enemies/hexes.gd). O desenho é de FMindSpellView. */
UCLASS()
class PROJETOMINDUE_API UMindHexes : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Raio em que o anel de choque se desfaz. */
	static constexpr double RingReach = 900.0;

	/** O orbe ou a praga do ataque. */
	void Throw(AMindEnemy& From, const FMindEnemyAttack& Attack, double Damage);
	/** Anel rasteiro: quem estiver no chão quando ele passa, apanha. Pular escapa. */
	void Shake(AMindEnemy& From, const FVector& At, double Damage);
	/** Um golpe do herói desfaz os orbes no caminho. Devolve quantos. */
	int32 Cut(const FVector& Center, double Reach);
	void Clear();

	const TArray<FMindHexOrb>& GetOrbs() const { return Orbs; }
	const TArray<FMindPlague>& GetPlagues() const { return Plagues; }
	const TArray<FMindGroundRing>& GetRings() const { return Rings; }

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlace, const FVector&);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBurst, const FVector&, bool /*acertou o herói*/);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPlague, const FVector&, double /*raio*/);
	/** O xamã lançou, e de onde. */
	FOnPlace OnCast;
	/** Um orbe se desfez. */
	FOnBurst OnBurst;
	/** Uma praga estourou. */
	FOnPlague OnErupted;
	FOnPlace OnShaken;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void Burst(int32 Index, bool bLanded);
	void AdvanceOrbs(double Delta);
	void AdvancePlagues(double Delta);
	void AdvanceRings(double Delta);

	TArray<FMindHexOrb> Orbs;
	TArray<FMindPlague> Plagues;
	TArray<FMindGroundRing> Rings;
	TWeakObjectPtr<AMindHero> Hero;
	int32 Count = 0;
};
