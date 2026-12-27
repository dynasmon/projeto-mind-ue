#pragma once

#include "Combat/MindTarget.h"
#include "GameFramework/Character.h"
#include "MindEnemy.generated.h"

class AMindHero;
class UCapsuleComponent;
class UMindBladeTrail;
class UMindEnemyAnim;
class UMindEnemyData;
class UMindEnemyMovement;
class UMindSkirmish;
struct FMindDifficulty;
struct FMindEnemyAttack;

/**
 * Inimigo: persegue, cerca, avisa e ataca; sente cada golpe, voa, cai, levanta e morre em sombra (scripts/enemies/enemy.gd).
 * Os números vêm de UMindEnemyData. Quem dá a vez de atacar é UMindSkirmish, para ninguém ser massacrado de uma vez.
 */
UCLASS()
class PROJETOMINDUE_API AMindEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	explicit AMindEnemy(const FObjectInitializer& Initializer);

	/** Antes de `BeginPlay`. */
	void Setup(const UMindEnemyData& InData);
	virtual void BeginPlay() override;

	/** Entra em campo inteiro, andando na direção pedida. */
	void Appear(const FVector& Feet, const FVector& Direction, const FMindDifficulty& Rank);
	/** Some na hora. */
	void Dismiss();
	/** Por este tempo não escolhe ataque nenhum. */
	void Wait(double Seconds) { Pause = FMath::Max(Pause, Seconds); }
	/** Começa um ataque pelo nome, sem esperar a vez. */
	void ForceAttack(FName Id);

	// --- chamados pelo movimento ---
	void Think(double Delta);
	void AfterMovement(double Delta);

	const UMindEnemyData& GetData() const { return *Data; }
	UMindTarget& GetTarget() const { return *Target; }
	EMindEnemyState GetState() const { return State; }
	const FMindEnemyAttack* GetAttack() const { return Attack; }
	FVector GetFeet() const;
	FVector GetBone(FName Bone) const;
	/** O instante do clipe `Clock` segundos depois do aviso: a arma sobe, para no alto, cai de uma vez e recolhe. */
	double GetClipTime(double Clock) const;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemy, AMindEnemy&);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAttack, AMindEnemy&, const FMindEnemyAttack&);
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnStruck, AMindEnemy&, const FMindEnemyAttack&, bool /*acertou o herói*/);
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnFell, AMindEnemy&, const FVector&, double /*força, de 0 a 1*/);
	FOnAttack OnWarned;
	/** A arma começa a cair. */
	FOnAttack OnSwung;
	FOnStruck OnStruck;
	FOnFell OnFell;
	FOnEnemy OnEmerged;
	FOnEnemy OnCheered;
	FOnEnemy OnDied;
	FOnEnemy OnVanished;

private:
	void Go(EMindEnemyState Next);
	void HandleStrike(const FMindBlow& Blow);
	void Die(const FMindBlow& Blow);

	// --- decisões; cada uma devolve a velocidade que quer, em cm/s ---
	FVector Hunt(double Delta);
	FVector TickAttack(double Delta);
	void Decide(double Distance);
	void Celebrate(double Delta, const FVector& ToHero);
	FVector Steer(const FVector& Direct);
	/** Quem entrou no espaço de outro é empurrado para fora, o leve mais que o pesado. No do herói também. */
	FVector Apart() const;
	double GetBodyGap() const;
	/** Afasta dos companheiros próximos. */
	FVector Spread() const;
	bool Sees() const;
	/** O corpo inteiro cabe no caminho reto? */
	bool Fits() const;

	// --- ataque ---
	void StartAttack(const FMindEnemyAttack& Chosen);
	void Cut();
	void Impact(const FMindEnemyAttack& Current);
	void EndAttack();
	void DropAttack();
	double GetWindup() const;
	double GetPeak() const;
	double GetFallTime() const;

	// --- corpo ---
	void Fly(double Delta);
	void TurnTo(double Yaw, double Delta, double Rate = 1.0);
	void Locomote(const FVector& Want);
	void Place();
	void UpdateLook(double Delta);
	void UpdateGaze();
	void SampleTrails();

	UMindSkirmish& Skirmish() const;
	UMindEnemyAnim& Anim() const;
	FVector ToHero() const;

	UPROPERTY(Transient)
	TObjectPtr<const UMindEnemyData> Data;

	UPROPERTY(Transient)
	TObjectPtr<AMindHero> Hero;

	UPROPERTY(Transient)
	TObjectPtr<UMindEnemyMovement> EnemyMovement;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindTarget> Target;

	/** Segura o herói. A cápsula do próprio corpo só enxerga o cenário. */
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UCapsuleComponent> Blocker;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMindBladeTrail>> Trails;

	struct FWeapon
	{
		FName Bone;
		FVector Tip;
	};
	TArray<FWeapon, TInlineAllocator<2>> Weapons;

	double DamageMult = 1.0;
	double SpeedMult = 1.0;

	EMindEnemyState State = EMindEnemyState::Off;
	/** Tempo no estado atual. */
	double Clock = 0.0;
	double Yaw = 0.0;
	FVector Walk = FVector::ZeroVector;
	FVector Knock = FVector::ZeroVector;
	FVector Exit = FVector::ForwardVector;

	const FMindEnemyAttack* Attack = nullptr;
	TMap<FName, double> Cooldowns;
	/** Impactos já resolvidos e cortes já anunciados do ataque em curso. */
	int32 Strikes = 0;
	int32 Swings = 0;
	/** Centímetros do avanço já percorridos. */
	double Gone = 0.0;
	FVector Aim = FVector::ZeroVector;
	double CutUntil = 0.0;
	/** Segura a vez de atacar, e há quanto tempo. */
	bool bHasTurn = false;
	bool bRangedTurn = false;
	double TurnAge = 0.0;

	double Pause = 0.0;
	double Poise = 0.0;
	double PoiseTime = 0.0;
	double EvadeWait = 0.0;
	double Thinking = 0.0;
	double Orbit = 1.0;
	double Party = 0.0;
	bool bSees = true;
	bool bDirect = true;
	TArray<FVector> Path;
	int32 PathIndex = 0;

	double Flash = 0.0;
	double Dissolve = 1.0;
	double Eyes = 0.6;
};
