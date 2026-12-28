#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "Tools/MindBot.h"
#include "MindBalance.generated.h"

/**
 * Joga as hordas em tempo acelerado e escreve no registro uma linha por partida, no formato de `equilibrio_referencia.txt`
 * (tools/balance.gd). Só existe com `-MindEquilibrio=armas:dificuldades:partidas:reflexo:primeira` na linha de comando, por exemplo
 * `-MindEquilibrio=sword_1m,sword_2m:0,1:2:0.6`. Com `-MindImortal` o robô não cai: serve para ver a partida inteira.
 */
UCLASS()
class UMindBalance : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FMatch
	{
		FName Weapon;
		int32 Level = 0;
		int32 Run = 0;
	};

	void Begin();
	void Tell() const;

	TArray<FMatch> Matches;
	int32 Current = INDEX_NONE;
	FMindBot Bot;
	bool bImmortal = false;
	double Time = 0.0;
	int32 Specials = 0;
	/** Mais inimigos em campo ao mesmo tempo. */
	int32 Most = 0;
	FString Waves;
	/** Dano causado por tipo de golpe e sofrido por ataque de cada inimigo. */
	TMap<FName, int32> Shares;
	TMap<FName, int32> Wounds;
	/** Quadros com inimigo em campo, a distância somada do mais próximo, e em quantos ele estava colado ou o herói golpeava. */
	int32 Frames = 0;
	double Gaps = 0.0;
	int32 Close = 0;
	int32 Busy = 0;
};
