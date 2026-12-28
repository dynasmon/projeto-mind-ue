#pragma once

#include "Components/ActorComponent.h"
#include "Data/MindTypes.h"
#include "MindCombat.generated.h"

class AMindHero;
class UMindTarget;
struct FMindAttack;
struct FMindBlow;

/** Um acerto, como a apresentação e o medidor de estilo o recebem. */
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

/** O que está sob a mira da câmera. */
struct FMindAim
{
	FVector Origin = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	/** Onde o tiro para, e a normal dali. */
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	UMindTarget* Target = nullptr;
	/** Uma parede entrou na frente. */
	bool bScenery = false;
};

/** A Onda Carmesim em voo: corta uma vez cada um que alcança. */
struct FMindWave
{
	/** Não se repete: quem desenha sabe qual é qual. */
	int32 Id = 0;
	FVector At = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	const FMindAttack* Attack = nullptr;
	double Age = 0.0;
	TArray<TWeakObjectPtr<UMindTarget>> Struck;

	static constexpr double Life = 0.85;
	static constexpr double Speed = 2200.0;
};

/** Botões de habilidade, na ordem da barra. */
enum class EMindSkill : uint8 { Launcher, Spin, Barrage, Wave, Special };

/**
 * Combate do herói: combo com fila, iniciador depois da esquiva, quatro habilidades, pontos para o especial, alvos e dano
 * (scripts/combat/combat.gd e warrior.gd). Do Guerreiro, as pistolas estão em UMindGuns e o especial em UMindRequiem;
 * do Mago, as magias estão em UMindMage e o especial em UMindEclipse.
 * Som, efeitos e tremor respondem aos avisos; as regras não os conhecem.
 */
UCLASS()
class PROJETOMINDUE_API UMindCombat : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Habilidades com recarga: todas menos o especial, que gasta pontos. */
	static constexpr int32 SkillCount = 4;
	/** Nome da habilidade nos dados: `s1`, `s2`, `s3` ou `sq`. */
	static FName GetSkillId(EMindSkill Skill);

	/** O botão secundário está preso: pistolas ou magia canalizada. Quem controla escreve. */
	bool bTrigger = false;

	// --- pedidos ---
	void PressAttack();
	void PressSkill(EMindSkill Skill);
	void DrawWeapon(bool bOut);
	/** Um golpe forte interrompeu o que estava em curso. */
	void Interrupt();
	/** Para tudo e zera recargas, combo e pontos: recomeço de partida. */
	void Halt();
	/** A classe vai mudar: solta tudo o que estava em curso e zera as recargas; o combo e os pontos ficam. */
	void Leave();
	/** Outra arma na mão: o golpe em curso se perde, as recargas ficam. */
	void HandleWeaponChanged();
	void ClearCombo();

	// --- chamados pelo herói ---
	/** Antes do movimento: só os relógios. */
	void CountDown(double Delta);
	/** Depois do movimento: golpes que acertam agora, fila, tiros e guarda da arma. */
	void Advance(double Delta);
	void HandleDash();

	// --- consultas ---
	bool IsBusy() const { return AttackTimer > 0.0; }
	/** Quanto falta para poder atacar de novo. */
	double GetBusyTime() const { return AttackTimer; }
	/** Um golpe já saiu e ainda não acertou. */
	bool IsSwinging() const { return Pending != nullptr; }
	bool IsWeaponOut() const { return bWeaponOut; }
	/** Com as pistolas erguidas ou canalizando uma magia. */
	bool IsAiming() const;
	bool IsInSpecial() const;
	/** Logo depois da esquiva: o próximo golpe é o iniciador. */
	bool IsStarterReady() const { return DashWindow > 0.0; }
	/** Quanto resta desse tempo, e do que mantém o combo, de 0 a 1. */
	double GetStarterShare() const;
	double GetComboShare() const;
	int32 GetCombo() const { return Combo; }
	int32 GetBestCombo() const { return BestCombo; }
	double GetCooldown(EMindSkill Skill) const { return Cooldowns[static_cast<int32>(Skill)]; }
	/** A recarga inteira, na arma em uso. */
	double GetCooldownTime(EMindSkill Skill) const;
	/** Pontos para o especial, de 0 a `SpecialCost`. */
	double GetPoints() const { return Points; }
	bool IsSpecialFull() const;
	/** Golpes no ar sustentam o corpo, cada vez menos; atirar também, um pouco. */
	float GetAirGravityScale() const;
	/** O que a mira da câmera aponta, com folga em volta dos alvos. */
	FMindAim AimRay(double Range, double Assist) const;
	const TArray<FMindWave>& GetWaves() const { return Waves; }

	// --- dano ---
	/** Acerta um alvo: combo, pontos, estilo e avisos. */
	void Apply(UMindTarget& Target, const FMindBlow& Blow, FName Attack);
	/** Golpe em arco à frente do herói. `Blow` sem ponto nem direção: são de cada alvo. Devolve quem foi atingido. */
	TArray<UMindTarget*> Melee(double Reach, double ArcCos, const FMindBlow& Blow, FName Attack);
	/** Dano em volta de um ponto do chão, menos em `Skip`. `bOutward` empurra para longe dele; senão, para a frente do herói. */
	TArray<UMindTarget*> Blast(const FVector& At, double Radius, const FMindBlow& Blow, FName Attack, const TArray<TWeakObjectPtr<UMindTarget>>& Skip = {}, bool bOutward = true);
	void AddPoints(double Amount);

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnAttack, const FMindAttack&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHit, const FMindHit&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnSkill, EMindSkill);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnCombo, int32);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnDrawn, bool);
	FOnAttack OnAttackStarted;
	FOnAttack OnAttackImpact;
	FOnHit OnHit;
	FOnSkill OnSkillUsed;
	/** A habilidade ainda recarrega ou não pode sair agora. */
	FOnSkill OnSkillDenied;
	FOnCombo OnComboChanged;
	FOnDrawn OnWeaponDrawn;
	FSimpleMulticastDelegate OnSpecialReady;

private:
	AMindHero& Hero() const;
	void Begin(const FMindAttack& Attack, bool bTurn = true);
	void ComboSlash();
	void Starter();
	void UseSpecial();
	/** Gasta a recarga; falso, com aviso, se a habilidade não pode sair agora. */
	bool Spend(EMindSkill Skill);
	/** Resolve o golpe que ainda não acertou. */
	void Flush();
	/** Esquece o golpe que ainda não acertou, a fila e o passo do combo. */
	void Forget();
	void LowerArms();
	double GetComboReset() const;
	/** Para onde o herói se vira ao golpear. */
	double GetAttackYaw(const FMindAttack& Attack) const;
	void AdvanceWaves(double Delta);
	/** Golpes desfazem os orbes do xamã que estiverem no caminho. */
	void CutHexes(const FVector& At, double Reach);
	/** Ajuda leve de mira: a guinada do alvo mais alinhado e próximo, ou a da câmera. */
	double GetAssistedYaw(double Reach) const;
	/** Avanço encurtado para não atravessar o alvo. */
	double GetLungeDistance(const FMindAttack& Attack) const;

	const FMindAttack* Pending = nullptr;
	double PendingTime = 0.0;
	double AttackTimer = 0.0;
	double DashWindow = 0.0;
	int32 ComboStep = 0;
	double ComboReset = 0.0;
	bool bQueued = false;
	int32 Combo = 0;
	int32 BestCombo = 0;
	double ComboTimer = 0.0;
	double Cooldowns[SkillCount] = {};
	double Points = 0.0;
	bool bWeaponOut = false;
	double Sheathe = 0.0;
	TArray<FMindWave> Waves;
	int32 WaveCount = 0;
};
