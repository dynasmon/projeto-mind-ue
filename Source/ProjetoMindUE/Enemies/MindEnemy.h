#pragma once

#include "Combat/MindTarget.h"
#include "Enemies/MindRagdoll.h"
#include "GameFramework/Character.h"
#include "MindEnemy.generated.h"

class AMindHero;
class UCapsuleComponent;
class UMindBladeTrail;
class UMindEnemyAnim;
class UMindEnemyData;
class UMindEnemyMovement;
class UMindHorde;
struct FMindDifficulty;
struct FMindEnemyAttack;

/** Onde a pancada em curso vai cair, e quanto do aviso já passou, de 0 a 1. */
struct FMindWarning
{
	FVector At = FVector::ZeroVector;
	double Radius = 0.0;
	double Share = 0.0;
};

/**
 * Inimigo: persegue, cerca, avisa e ataca; sente cada golpe, voa, cai, levanta e morre em sombra (scripts/enemies/enemy.gd).
 * Os números vêm de UMindEnemyData. Quem dá a vez de atacar é UMindHorde, para ninguém ser massacrado de uma vez.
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
	/** Leva o corpo até ali, parado e no chão. */
	void PlaceAt(const FVector& Feet, double InYaw);
	/** Por este tempo não escolhe ataque nenhum. */
	void Wait(double Seconds) { Pause = FMath::Max(Pause, Seconds); }
	/** Começa um ataque pelo nome, sem esperar a vez. */
	void ForceAttack(FName Id);
	/** Contorno de energia em volta do corpo, em cor linear; o canal A é a força. A fúria tem o dela e não o larga. */
	void SetAura(const FLinearColor& Color);

	// --- chamados pelo movimento ---
	void Think(double Delta);
	void AfterMovement(double Delta);

	const UMindEnemyData& GetData() const { return *Data; }
	UMindTarget& GetTarget() const { return *Target; }
	EMindEnemyState GetState() const { return State; }
	const FMindEnemyAttack* GetAttack() const { return Attack; }
	AMindHero* GetHero() const { return Hero; }
	/** Está com a vez de atacar. */
	bool HoldsTurn() const { return bHasTurn; }
	/** Em fúria: mais rápido, mais forte e com menos aviso. */
	bool IsAngry() const { return bAngry; }
	/** Preso no lugar por uma magia. */
	bool IsBound() const { return Bound > 0.0; }
	/** Só para pancadas no chão, enquanto a arma não cai. */
	TOptional<FMindWarning> GetWarning() const;
	/** Quanto do aviso já passou, de 0 a 1; 1 depois que a arma cai. */
	double GetWindupShare() const { return Attack ? FMath::Clamp(Clock / Windup, 0.0, 1.0) : 1.0; }
	FVector GetFeet() const;
	/** Onde o corpo está caído, no chão: longe dos pés de quem foi arremessado ao morrer. */
	FVector GetRemains() const;
	FVector GetBone(FName Bone) const;
	/** O instante do clipe `Clock` segundos depois do aviso: a arma sobe, para no alto, cai de uma vez e recolhe. */
	double GetClipTime(double Clock) const;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEnemy, AMindEnemy&);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAttack, AMindEnemy&, const FMindEnemyAttack&);
	DECLARE_MULTICAST_DELEGATE_FourParams(FOnStruck, AMindEnemy&, const FMindEnemyAttack&, const FVector& /*onde caiu*/, bool /*acertou o herói*/);
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnFell, AMindEnemy&, const FVector&, double /*força, de 0 a 1*/);
	FOnAttack OnWarned;
	/** A arma começa a cair. */
	FOnAttack OnSwung;
	FOnStruck OnStruck;
	FOnFell OnFell;
	FOnEnemy OnEmerged;
	/** Um pé pesado no chão. */
	FOnEnemy OnStep;
	FOnEnemy OnEnraged;
	FOnEnemy OnCheered;
	FOnEnemy OnDied;
	/** O corpo caído começa a virar sombra. */
	FOnEnemy OnFaded;
	FOnEnemy OnVanished;

private:
	void Go(EMindEnemyState Next);
	void HandleStrike(const FMindBlow& Blow);
	void HandlePull(const FVector& To, double Speed, double Delta);
	void HandleBind(double Seconds);
	void Die(const FMindBlow& Blow);
	/** Entrega o corpo à física, na direção do golpe que o matou. */
	void Collapse();

	// --- decisões; cada uma devolve a velocidade que quer, em cm/s ---
	FVector Hunt(double Delta);
	FVector TickAttack(double Delta);
	void Decide(double Distance);
	void Celebrate(double Delta, const FVector& ToHero);
	FVector Steer(const FVector& Direct);
	/** Quem entrou no espaço de outro é empurrado para fora, o leve mais que o pesado. No do herói também. */
	FVector Apart() const;
	/** O passo de quem encosta num companheiro: desliza para o lado em vez de atravessá-lo. O grande abre caminho entre os pequenos. */
	FVector Yield() const;
	double GetBodyGap() const;
	/** Afasta dos companheiros próximos. */
	FVector Spread() const;
	bool Sees() const;
	/** O corpo inteiro cabe no caminho reto? */
	bool Fits() const;
	/** Caminho pela malha de navegação do porte dele. */
	void FindPath();
	/** Quer andar e não sai do lugar: larga o caminho reto por um tempo. */
	void WatchProgress(const FVector& Want, double Delta);

	// --- ataque ---
	void StartAttack(const FMindEnemyAttack& Chosen);
	void Cut();
	void Impact(const FMindEnemyAttack& Current);
	void EndAttack();
	void DropAttack();
	double GetPeak() const;
	double GetFallTime() const;
	/** Do centro do corpo ao ponto que a arma atinge. */
	double GetStrikeDistance() const;
	/** Onde a arma vai bater. Depois que a mira trava não muda mais: o golpe cai onde o aviso mostrou. */
	FVector GetLanding() const;
	bool IsHit(const FMindEnemyAttack& Current, const FVector& At) const;

	// --- corpo ---
	void Fly(double Delta);
	void TurnTo(double Yaw, double Delta, double Rate = 1.0);
	void Locomote(const FVector& Want);
	void Place();
	void UpdateLook(double Delta);
	void UpdateGaze();
	void SampleTrails();

	UMindHorde& Horde() const;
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
	FMindRagdoll Ragdoll;
	/** Morreu caído: o corpo não tem mais o que derrubar. */
	bool bDiedDown = false;
	/** Quanto depois da morte o corpo vira sombra, e se já virou. */
	double FadeAt = 0.0;
	bool bFaded = false;

	double DamageMult = 1.0;
	double SpeedMult = 1.0;
	bool bAngry = false;

	EMindEnemyState State = EMindEnemyState::Off;
	/** Tempo no estado atual. */
	double Clock = 0.0;
	double Yaw = 0.0;
	FVector Walk = FVector::ZeroVector;
	FVector Knock = FVector::ZeroVector;
	FVector Exit = FVector::ForwardVector;

	const FMindEnemyAttack* Attack = nullptr;
	/** Aviso do ataque em curso: a fúria só encurta os que vierem depois. */
	double Windup = 0.0;
	TMap<FName, double> Cooldowns;
	/** Impactos já resolvidos e cortes já anunciados do ataque em curso. */
	int32 Strikes = 0;
	int32 Swings = 0;
	/** Centímetros do avanço já percorridos. */
	double Gone = 0.0;
	FVector Aim = FVector::ZeroVector;
	FVector Landing = FVector::ZeroVector;
	bool bLocked = false;
	double CutUntil = 0.0;
	/** Segura a vez de atacar, e há quanto tempo. */
	bool bHasTurn = false;
	bool bRangedTurn = false;
	double TurnAge = 0.0;

	double Pause = 0.0;
	/** Segundos que ainda fica preso no lugar. */
	double Bound = 0.0;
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
	/** Segundos querendo andar desde a última conferida, e onde estava. */
	double Trying = 0.0;
	FVector TriedFrom = FVector::ZeroVector;
	/** Segundos em que o caminho reto fica proibido. */
	double Detour = 0.0;
	/** Centímetros andados desde o último passo ouvido. */
	double Stride = 0.0;

	double Flash = 0.0;
	double Dissolve = 1.0;
	double Eyes = 0.6;
	FLinearColor Aura = FLinearColor::Transparent;
	FLinearColor AuraGoal = FLinearColor::Transparent;
};
