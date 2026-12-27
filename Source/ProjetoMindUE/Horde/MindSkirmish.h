#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindSkirmish.generated.h"

class AMindEnemy;
class AMindHero;
class UMindEnemyData;
struct FMindDifficulty;

/**
 * Quem está lutando agora e quem pode atacar. A vez de atacar é o que impede o jogador de ser massacrado de uma vez
 * (scripts/horde/horde.gd). As ondas e os portais entram na Fase 4; por enquanto um grupo aparece a pedido.
 */
UCLASS()
class PROJETOMINDUE_API UMindSkirmish : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Falso se já há ataques demais em curso. Quem recebe a vez tem de devolvê-la. */
	bool TakeTurn(bool bRanged);
	void GiveTurn(bool bRanged);

	/** Um grupo novo em volta do herói; se já houver um em campo, ele se desfaz. */
	void Toggle(int32 Count = 3);
	void Dismiss();
	/** Atrás da tela de carregamento: cria o primeiro grupo, mostra-o lado a lado de frente para quem olha para `Yaw` e o esconde. */
	void Prepare();
	void Parade(const FVector& Middle, double Yaw);
	void EndParade();
	AMindEnemy* Spawn(FName Id, const FVector& Feet, const FVector& Direction);
	/** Traz de volta quem saiu do mapa. */
	void Rescue(AMindEnemy& Lost);
	const FMindDifficulty& GetRank() const;

	AMindHero* GetHero() const;
	bool IsActive() const { return bActive; }

	/** Vivos em campo. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AMindEnemy>> Living;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemy, AMindEnemy&);
	/** Um inimigo novo entrou no nível: é quando a apresentação se liga a ele. */
	FOnEnemy OnJoined;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnToggled, bool /*há luta*/);
	FOnToggled OnToggled;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** Um corpo novo, ainda escondido. */
	AMindEnemy* Make(const UMindEnemyData& Data, const FVector& Feet);
	void CallGroup();
	/** Um ponto livre do chão mais ou menos a esta distância do herói, à vista dele e perto desta direção. */
	bool FindPlace(double Yaw, double Distance, FVector& Feet) const;
	bool IsPlaceGood(const FVector& Wanted, FVector& Feet) const;

	/** Corpos que já sumiram, prontos para outra luta. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AMindEnemy>> Resting;

	int32 Turns[2] = { 0, 0 };
	int32 GroupSize = 3;
	bool bActive = false;
	/** Segundos até o próximo grupo. */
	double Breath = 0.0;
};
