#pragma once

#include "Components/ActorComponent.h"
#include "Data/MindTypes.h"
#include "MindCombat.generated.h"

class AMindHero;
class UMindTarget;
struct FMindAttack;
struct FMindBlow;

/** Um acerto, como a apresentação o recebe. */
struct FMindHit
{
	UMindTarget* Target = nullptr;
	int32 Damage = 0;
	EMindHitKind Kind = EMindHitKind::Normal;
	FVector Point = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	/** Pausa de impacto, em segundos, e tremor que a arma pede. */
	double Hitstop = 0.0;
	double Shake = 0.0;
	FName Attack;
	bool bKilled = false;
	bool bAirborne = false;
};

/** Habilidades da espada, na ordem dos botões. */
enum class EMindSkill : uint8 { Launcher, Spin };

/**
 * Combate do guerreiro: combo de três golpes com fila, iniciador depois da esquiva, habilidades da espada, alvos e dano
 * (scripts/combat/combat.gd e warrior.gd). Som, efeitos e tremor respondem aos avisos; as regras não os conhecem.
 */
UCLASS()
class PROJETOMINDUE_API UMindCombat : public UActorComponent
{
	GENERATED_BODY()

public:
	// --- pedidos ---
	void PressAttack();
	void PressSkill(EMindSkill Skill);
	void DrawWeapon(bool bOut);
	/** Um golpe forte interrompeu o que estava em curso. */
	void Interrupt();
	/** Para tudo e zera as recargas: recomeço ou troca de arma. */
	void Halt();
	void ClearCombo();

	// --- chamados pelo herói ---
	/** Antes do movimento: só os relógios. */
	void CountDown(double Delta);
	/** Depois do movimento: golpes que acertam agora, fila e guarda da arma. */
	void Advance(double Delta);
	void HandleDash();

	// --- consultas ---
	bool IsBusy() const { return AttackTimer > 0.0; }
	bool IsWeaponOut() const { return bWeaponOut; }
	int32 GetCombo() const { return Combo; }
	int32 GetBestCombo() const { return BestCombo; }
	double GetCooldown(EMindSkill Skill) const { return Cooldowns[static_cast<int32>(Skill)]; }
	/** Golpes no ar sustentam o corpo, cada vez menos. */
	float GetAirGravityScale() const;

	/** Golpe em arco à frente do herói. Devolve quantos alvos acertou. */
	int32 Melee(double Reach, double ArcCos, int32 Damage, EMindHitKind Kind, double Lift);

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnAttack, const FMindAttack&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHit, const FMindHit&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnSkill, EMindSkill);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnCombo, int32);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnDrawn, bool);
	FOnAttack OnAttackStarted;
	FOnAttack OnAttackImpact;
	FOnHit OnHit;
	/** A habilidade ainda recarrega ou não pode sair agora. */
	FOnSkill OnSkillDenied;
	FOnCombo OnComboChanged;
	FOnDrawn OnWeaponDrawn;

private:
	AMindHero& Hero() const;
	void Begin(const FMindAttack& Attack, bool bTurn = true);
	void ComboSlash();
	void Starter();
	/** Resolve o golpe que ainda não acertou. */
	void Flush();
	void Apply(UMindTarget& Target, const FMindBlow& Blow);
	/** Ajuda leve de mira: a guinada do alvo mais alinhado e próximo, ou a da câmera. */
	double GetAssistedYaw(double Reach) const;
	/** Avanço encurtado para não atravessar o alvo. */
	double GetLungeDistance(const FMindAttack& Attack) const;

	const FMindAttack* Pending = nullptr;
	double PendingTime = 0.0;
	double AttackTimer = 0.0;
	/** Logo depois da esquiva, o golpe é o iniciador. */
	double DashWindow = 0.0;
	int32 ComboStep = 0;
	double ComboReset = 0.0;
	bool bQueued = false;
	FName LastAttack;
	int32 Combo = 0;
	int32 BestCombo = 0;
	double ComboTimer = 0.0;
	double Cooldowns[2] = { 0.0, 0.0 };
	bool bWeaponOut = false;
	double Sheathe = 0.0;
};
