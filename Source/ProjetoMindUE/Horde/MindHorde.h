#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindHorde.generated.h"

class AMindEnemy;
class AMindHero;
class AMindPortal;
class UMindEnemyData;
struct FMindDifficulty;

enum class EMindPhase : uint8
{
	Off,
	/** Entre uma onda e outra. */
	Breath,
	Fight,
	/** Venceu ou caiu: ninguém mais sai dos portões. */
	Over
};

/** Vida que escapa de quem caiu e voa até o herói. */
struct FMindEssence
{
	/** Não se repete: quem desenha sabe qual é qual. */
	int32 Id = 0;
	FVector At = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	double Age = 0.0;
	double Amount = 0.0;
};

/**
 * Dirige as hordas (scripts/horde/horde.gd): monta cada onda conforme a dificuldade, abre os portões nos cantos da praça,
 * reveza quem pode atacar e decide vitória e derrota. A vez de atacar é o que impede o jogador de ser massacrado de uma vez.
 */
UCLASS()
class PROJETOMINDUE_API UMindHorde : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMindHorde& Get(const UWorld& World) { return *World.GetSubsystem<UMindHorde>(); }

	// --- partida ---
	/** Começa do zero na dificuldade pedida, de 0 a 3. `Seed` diferente de zero repete sempre as mesmas ondas. */
	void Start(int32 InLevel, int32 Seed = 0);
	/** Acaba na hora: some quem está em campo, de pé ou caído, e os portões fecham. */
	void Stop();

	EMindPhase GetPhase() const { return Phase; }
	bool IsActive() const { return Phase == EMindPhase::Breath || Phase == EMindPhase::Fight; }
	int32 GetLevel() const { return Level; }
	const FMindDifficulty& GetRank() const;
	/** Da primeira, 1, à última. */
	int32 GetWave() const { return Wave; }
	/** Ondas já vencidas nesta partida. */
	int32 GetCleared() const { return Cleared; }
	/** Segundos até a próxima onda. */
	double GetWait() const { return Phase == EMindPhase::Breath ? Wait : 0.0; }
	/** Quantos faltam nesta onda, em campo ou ainda por sair. */
	int32 GetLeft() const { return Queue.Num() + Living.Num(); }
	/** O senhor da guerra, enquanto estiver de pé. */
	AMindEnemy* GetBoss() const { return Boss; }
	AMindHero* GetHero() const;

	/** Classes de uma onda, na ordem em que saem. O orçamento cresce a cada onda e com a dificuldade. */
	static TArray<FName> Compose(int32 Wave, int32 Level, FRandomStream& Random);

	// --- em campo ---
	AMindEnemy& Spawn(FName Id, const FVector& Feet, const FVector& Direction);
	/** Vivos em campo, inclusive saindo de um portão. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AMindEnemy>> Living;

	const TArray<TObjectPtr<AMindPortal>>& GetGates() const { return Gates; }
	const TArray<FMindEssence>& GetEssences() const { return Essences; }

	// --- chamados pelos inimigos ---
	/** Falso se já há ataques demais em curso. Quem recebe a vez tem de devolvê-la. */
	bool TakeTurn(bool bRanged);
	void GiveTurn(bool bRanged);
	/** Quantos estão com a vez, de perto e de longe. */
	int32 GetTurns() const { return Turns[0] + Turns[1]; }
	/** O rugido do chefe chama goblins pelos portões abertos. */
	void Summon(int32 Count);
	/** Quem escapou do mapa volta por um portão aberto: a onda nunca fica presa a um inimigo perdido. */
	void Rescue(AMindEnemy& Lost);

	// --- atrás da tela de carregamento ---
	/** Cria os portões e os primeiros corpos de cada classe. */
	void Prepare();
	/** Um de cada classe e um portão diante de quem olha para `Yaw` a partir de `Feet`. */
	void Parade(const FVector& Feet, double Yaw);
	void EndParade();

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemy, AMindEnemy&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPortal, AMindPortal&);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnWave, int32 /*onda*/, int32 /*de quantas*/);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEssence, double /*vida devolvida*/);
	/** Um corpo ou um portão novo entrou no nível: é quando a apresentação se liga a ele. */
	FOnEnemy OnJoined;
	FOnPortal OnRaised;
	FOnWave OnWaveStarted;
	FOnWave OnWaveCleared;
	FOnEnemy OnBossArrived;
	FOnEssence OnEssence;
	FSimpleMulticastDelegate OnVictory;
	FSimpleMulticastDelegate OnDefeat;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void BeginWave();
	void FinishWave();
	void OpenGates();
	void CloseGates(bool bNow);
	void SpawnNext();
	void HandleHeroDied();
	void HandleDied(AMindEnemy& Fallen);

	/** Um corpo novo, ainda escondido. */
	AMindEnemy& Make(const UMindEnemyData& Data);
	/** Cria aos poucos, um por quadro, os corpos que a próxima onda vai pedir. */
	void MakeAhead();
	void RaiseGates();
	void AdvanceEssences(double Delta);

	/** Todos os corpos já criados, em campo ou não. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AMindEnemy>> Bodies;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AMindPortal>> Gates;

	UPROPERTY(Transient)
	TObjectPtr<AMindEnemy> Boss;

	FRandomStream Random;
	EMindPhase Phase = EMindPhase::Off;
	int32 Level = 1;
	int32 Wave = 0;
	int32 Cleared = 0;
	double Wait = 0.0;
	/** Quem ainda vai sair nesta onda, e a próxima, já montada. */
	TArray<FName> Queue;
	TArray<FName> Next;
	double SpawnClock = 0.0;
	int32 GateIndex = 0;
	/** Ataques em curso: corpo a corpo e à distância. */
	int32 Turns[2] = { 0, 0 };
	TArray<FMindEssence> Essences;
	int32 EssenceCount = 0;
	bool bWatchesHero = false;
};
