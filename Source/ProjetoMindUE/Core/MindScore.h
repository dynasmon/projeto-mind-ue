#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindScore.generated.h"

struct FMindHit;

/** Medidor de estilo e contas da partida: o que rende nota e o que a derruba (scripts/core/game.gd). */
UCLASS()
class PROJETOMINDUE_API UMindScore : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindScore& Get(const UWorld& World) { return *World.GetSubsystem<UMindScore>(); }

	/** A classificação mais alta, `SSS`. */
	static constexpr int32 Highest = 7;

	/** Alternar golpes rende mais que repetir o mesmo. */
	void AddHit(const FMindHit& Hit);
	/** Apanhar custa caro: a classificação cai na proporção do golpe. */
	void Break(double Damage);
	/** Esquiva no último instante. */
	void RewardEvade();
	void Reset();

	/** De 0 (nada) a 7 (`SSS`). */
	int32 GetRank() const { return static_cast<int32>(Style); }
	/** O que a luta pede da música, de 0 a 7: a classificação na tela ou a sequência de golpes, a maior das duas. */
	int32 GetIntensity(int32 Combo) const;
	/** Quanto falta para a próxima classificação, de 0 a 1. */
	double GetProgress() const { return GetRank() < Highest ? FMath::Frac(Style) : 1.0; }
	/** Nota de 1 (D) a 7 (SSS): estilo, combo, golpes sofridos, esquivas e, para quem vence, o tempo. */
	int32 GetGrade(bool bVictory, int32 BestCombo, double MaxHp, double Par) const;

	double Style = 0.0;
	int32 BestRank = 0;
	int32 Kills = 0;
	int32 Damage = 0;
	int32 Hurt = 0;
	int32 Evades = 0;
	/** Segundos de partida. */
	double Time = 0.0;
	/** O relógio da partida só anda enquanto ela dura. */
	bool bRunning = false;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnRank, int32);
	/** Subiu de classificação. */
	FOnRank OnRankUp;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void Drop(double Amount);

	/** Os últimos golpes, para medir a variedade. */
	TArray<FName> Recent;
	/** Segundos até o estilo começar a cair. */
	double Hold = 0.0;
};
