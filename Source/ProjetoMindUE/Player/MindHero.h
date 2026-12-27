#pragma once

#include "Data/MindTypes.h"
#include "GameFramework/Character.h"
#include "MindHero.generated.h"

class UMindBladeTrail;
class UMindCombat;
class UMindGuns;
class UMindHeroAnim;
class UMindHeroMovement;
class UMindRequiem;
class UMindWeaponData;
class UStaticMeshComponent;

UENUM()
enum class EMindJump : uint8 { Ground, Double, Wall };

/** Um golpe recebido pelo herói. */
struct FMindHurt
{
	int32 Damage = 0;
	EMindHitKind Kind = EMindHitKind::Normal;
	FVector From = FVector::ZeroVector;
	/** Para onde o golpe empurra, no plano do chão. */
	FVector Away = FVector::ForwardVector;
	AActor* By = nullptr;
};

/**
 * O protagonista: vida, equipamento e aparência. O movimento está em UMindHeroMovement, o combate em UMindCombat
 * e as animações em UMindHeroAnim (scripts/player/player.gd e hero_visual.gd).
 */
UCLASS()
class PROJETOMINDUE_API AMindHero : public ACharacter
{
	GENERATED_BODY()

public:
	explicit AMindHero(const FObjectInitializer& Initializer);

	virtual void BeginPlay() override;

	UMindHeroMovement& Movement() const { return *HeroMovement; }
	UMindCombat& Combat() const { return *HeroCombat; }
	UMindGuns& Guns() const { return *HeroGuns; }
	UMindRequiem& Requiem() const { return *HeroRequiem; }
	UMindHeroAnim* Anim() const;

	/** Falso nos menus e nas cenas: o corpo não obedece a ninguém. */
	bool bControlEnabled = true;
	/** Para onde a câmera olha. Quem controla escreve; o corpo, a mira e a câmera leem. */
	FRotator View = FRotator(-7.0, 0.0, 0.0);

	// --- pedidos de quem controla ---
	void PressJump();
	void PressDash();

	// --- equipamento ---
	const UMindWeaponData& GetWeapon() const { return *Weapon; }
	void Equip(FName WeaponId);
	/** A espada seguinte (1) ou a anterior (-1). */
	void SwapWeapon(int32 Step);
	/** O mesmo, no meio da luta: só se o herói obedecer. */
	void CycleWeapon(int32 Step);
	/** O coldre, e com ele as pistolas, faz parte da roupa. */
	bool HasPistols() const;

	// --- vida ---
	/** Falso se a esquiva ou a invulnerabilidade anularam o golpe. `Push` em cm/s. */
	bool TakeHit(double Amount, EMindHitKind Kind, const FVector& From, double Push, AActor* By = nullptr);
	void Heal(double Amount);
	/** Volta de pé, inteiro, sem nada em curso. */
	void Revive();
	void PlaceAt(const FVector& Feet, double Yaw);

	bool IsAlive() const { return bAlive; }
	bool IsStunned() const { return Stun > 0.0 || !bAlive; }
	bool IsDodging() const;
	bool IsAttacking() const;
	/** O especial é dono do corpo: nada o atinge e ele não obedece ao jogador. */
	bool IsGhost() const { return bGhost; }
	void SetGhost(bool bOn) { bGhost = bOn; }
	/** Esconde o corpo e tudo o que ele carrega. */
	void SetBodyShown(bool bShown);
	double GetHp() const { return Hp; }
	double GetMaxHp() const { return MaxHp; }

	// --- corpo ---
	void Face(double Yaw);
	FVector GetFeet() const;
	FVector GetChest() const;
	float GetAirGravityScale() const;
	/** Do punho à ponta da lâmina, em cm. */
	double GetBladeReach() const;
	/** A lâmina como ela aparece neste quadro: sobe em +Z a partir do punho. Vale depois da animação. */
	FTransform GetBlade() const;
	/** De onde a câmera olha e para onde: é a linha dos tiros. */
	void GetAim(FVector& Origin, FVector& Direction) const;
	/** Ponta do cano: 0 esquerdo, 1 direito. */
	FVector GetMuzzle(int32 Side) const;
	/** Inteiro na espada da mão: nem sumindo, nem com as pistolas à frente. */
	bool IsSwordInHand() const;

	// --- chamados pelo movimento ---
	void BeforeMovement(double Delta);
	void AfterMovement(double Delta);
	void NotifyJumped(EMindJump Kind);
	void NotifyLanded(double Impact);
	void NotifyLatched(const FVector& Normal);
	void NotifyDashEnded();

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnEquipped, const UMindWeaponData&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnJumped, EMindJump);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnImpact, double /*cm por segundo*/);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnVector, const FVector&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHurt, const FMindHurt&);
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHealed, double);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnFootstep, int32 /*0 esquerdo, 1 direito*/, const FVector&);
	FOnJumped OnJumped;
	FOnImpact OnLanded;
	FSimpleMulticastDelegate OnDashed;
	/** Durante a esquiva, a cada pós-imagem que deve ficar para trás. */
	FSimpleMulticastDelegate OnAfterimage;
	FOnVector OnLatched;
	/** Um golpe passou durante a esquiva; o ponto é de onde ele veio. */
	FOnVector OnEvaded;
	FOnHurt OnHurt;
	FOnHealed OnHealed;
	FSimpleMulticastDelegate OnDied;
	FSimpleMulticastDelegate OnRevived;
	/** Caiu para fora do mapa. */
	FSimpleMulticastDelegate OnLost;
	FOnFootstep OnFootstep;
	/** O jogador trocou de arma. */
	FOnEquipped OnEquipped;

	/** Segundos sem receber dano. */
	double Invulnerable = 0.0;

	/** Partes do corpo que aparecem, na ordem em que foram criadas; a primeira conduz as outras. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Parts;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> HandSword;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> BackSword;

	/** Nos coldres das coxas e nas mãos, esquerda e direita: cada par só aparece quando o outro some. */
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TArray<TObjectPtr<UStaticMeshComponent>> HolsterGuns;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TArray<TObjectPtr<UStaticMeshComponent>> HandGuns;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindBladeTrail> Trail;

private:
	void Dress();
	void Die(const FVector& Away);
	void UpdateMesh(double Delta);
	void UpdateSwords(double Delta);
	void UpdateGuns();
	void SampleTrail(USkeletalMeshComponent* Body);

	UPROPERTY(Transient)
	TObjectPtr<UMindHeroMovement> HeroMovement;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindCombat> HeroCombat;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindGuns> HeroGuns;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindRequiem> HeroRequiem;

	UPROPERTY(Transient)
	TObjectPtr<const UMindWeaponData> Weapon;

	double MaxHp = 100.0;
	double Hp = 100.0;
	bool bAlive = true;
	bool bGhost = false;
	bool bBodyShown = true;
	double Stun = 0.0;
	double StunAge = 0.0;
	/** A esquiva ainda protege por um instante depois de parar. */
	double Grace = 0.0;
	bool bEvadeTold = false;
	/** A proteção vale até o fim do quadro em que se esgota: dura o mesmo a 30 e a 240 quadros por segundo. */
	bool bShielded = false;
	double NextAfterimage = 0.0;
	/** Inclinação do corpo, em radianos: para a frente e para o lado direito. */
	FVector2D Lean = FVector2D::ZeroVector;
	/** Altura que falta percorrer depois de um degrau, para o corpo subir sem tranco. */
	double StepOffset = 0.0;
	double LastFeetZ = 0.0;
	double HandDissolve = 1.0;
	double BackDissolve = 0.0;
	double SwordCharge = 0.1;
};
