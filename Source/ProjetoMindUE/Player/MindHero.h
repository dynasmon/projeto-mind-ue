#pragma once

#include "Data/MindHeroRules.h"
#include "Data/MindTypes.h"
#include "GameFramework/Character.h"
#include "MindHero.generated.h"

class UMindBladeTrail;
class UMindCombat;
class UMindEclipse;
class UMindGuns;
class UMindHeroAnim;
class UMindHeroMovement;
class UMindMage;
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
	/** O que a arma e as luas em órbita seguraram. */
	double Absorbed = 0.0;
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
	UMindMage& Mage() const { return *HeroMage; }
	UMindEclipse& Eclipse() const { return *HeroEclipse; }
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
	EMindHeroClass GetHeroClass() const;
	bool IsMage() const { return GetHeroClass() == EMindHeroClass::Mage; }
	/** Troca de classe com a última arma usada nela. A vida mantém a proporção; o combo e os pontos ficam. */
	void SetHeroClass(EMindHeroClass Class);
	/** Uma arma da outra classe troca também a classe. */
	void Equip(FName WeaponId);
	/** O mesmo, por escolha do jogador: quem ouve `OnEquipped` fica sabendo. */
	void Pick(FName WeaponId);
	/** A arma seguinte (1) ou a anterior (-1) da classe. */
	void SwapWeapon(int32 Step);
	/** O mesmo, no meio da luta: só se o herói obedecer. */
	void CycleWeapon(int32 Step);
	/** As armas da classe em uso, na ordem do arsenal. */
	TArray<FName> GetArsenal() const;
	/** O coldre, e com ele as pistolas, faz parte da roupa do Guerreiro. */
	bool HasPistols() const;
	const FMindLook& GetLook() const { return Look; }
	/** Troca a roupa e o cabelo. */
	void Wear(const FMindLook& NewLook);

	// --- vitrine: a primeira tela e o arsenal ---
	/** Parado, em pose de exibição e sem seguir a mira; `bPaused`: animado também com o mundo parado. */
	void SetShowcase(bool bOn, bool bPaused = false);
	bool IsShowcase() const { return bShowcase; }
	/** Na vitrine, mostra a arma em punho. */
	bool bShowcaseArmed = false;
	/** Na vitrine, quanto o corpo está virado em relação ao rumo dele, em graus. */
	double ShowcaseTurn = 0.0;
	/** Com o mundo parado, leva adiante o corpo e as armas; a pose é da própria malha. */
	void AdvanceShowcase(double Real);

	// --- vida ---
	/** Falso se a esquiva ou a invulnerabilidade anularam o golpe. `Push` em cm/s. */
	bool TakeHit(double Amount, EMindHitKind Kind, const FVector& From, double Push, AActor* By = nullptr);
	void Heal(double Amount);
	/** Volta de pé, inteiro, sem nada em curso. */
	void Revive();
	/** Põe o corpo e a câmera de frente para `Yaw`. */
	void PlaceAt(const FVector& Feet, double Yaw);
	/** Leva o corpo a outro lugar na hora, sem mexer na câmera. */
	void MoveTo(const FVector& Feet);
	/** O mesmo, de pé no chão. */
	void StandAt(const FVector& Feet);

	bool IsAlive() const { return bAlive; }
	bool IsStunned() const { return Stun > 0.0 || !bAlive; }
	bool IsDodging() const;
	bool IsAttacking() const;
	/** O especial é dono do corpo: nada o atinge e ele não obedece ao jogador. */
	bool IsGhost() const { return bGhost; }
	void SetGhost(bool bOn) { bGhost = bOn; }
	/** De pé no chão, sem apanhar, esquivar nem usar o especial: dá para parar e abrir o arsenal. */
	bool IsCalm() const;
	/** Esconde o corpo e tudo o que ele carrega. */
	void SetBodyShown(bool bShown);
	double GetHp() const { return Hp; }
	double GetMaxHp() const { return MaxHp; }

	// --- corpo ---
	void Face(double Yaw);
	FVector GetFeet() const;
	FVector GetChest() const;
	/** Onde o corpo inteiro pousa se cair daqui: no chão ou em cima do que houver embaixo, nunca dentro. */
	FVector FindGround() const;
	float GetAirGravityScale() const;
	/** Do punho à ponta da lâmina, em cm. */
	double GetBladeReach() const;
	/** A lâmina como ela aparece neste quadro: sobe em +Z a partir do punho. Vale depois da animação. */
	FTransform GetBlade() const;
	/** De onde a câmera olha e para onde: é a linha dos tiros. */
	void GetAim(FVector& Origin, FVector& Direction) const;
	/** Ponta do cano: 0 esquerdo, 1 direito. */
	FVector GetMuzzle(int32 Side) const;
	/** De onde sai a magia do foco em uso. */
	FVector GetFocusPoint() const;
	/** A espada ou o cajado está na mão, e não nas costas nem atrás das pistolas. */
	bool IsWeaponInHand() const;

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

	/** Partes do corpo que a classe em uso mostra, na ordem em que foram criadas; a primeira conduz as outras. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Parts;

	/** Todas as partes, também as que só a outra classe usa. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USkeletalMeshComponent>> Wardrobe;
	/** As partes que uma classe mostra, na mesma ordem de `Parts`. */
	TArray<TObjectPtr<USkeletalMeshComponent>> GetParts(EMindHeroClass Class) const;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> HandWeapon;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> BackWeapon;

	/** Nos coldres das coxas e nas mãos, esquerda e direita: cada par só aparece quando o outro some. */
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TArray<TObjectPtr<UStaticMeshComponent>> HolsterGuns;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TArray<TObjectPtr<UStaticMeshComponent>> HandGuns;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindBladeTrail> Trail;

private:
	/** Os nomes das partes de uma classe no catálogo, com a roupa em uso. */
	TSet<FName> GetOutfit(EMindHeroClass Class) const;
	void Dress();
	/** Cria as partes que a roupa pede e ainda não existem. */
	void MakeParts();
	/** Mostra o que a classe em uso veste. */
	void ShowOutfit();
	void Die(const FVector& Away);
	void UpdateMesh(double Delta);
	void UpdateWeapons(double Delta);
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

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindMage> HeroMage;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UMindEclipse> HeroEclipse;

	UPROPERTY(Transient)
	TObjectPtr<const UMindWeaponData> Weapon;

	/** O anel e a manopla do Mago são partes do corpo, presas aos ossos dos dedos. */
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> RingPart;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> GlovePart;

	/** A última arma usada em cada classe. */
	TMap<EMindHeroClass, FName> LastWeapon;

	FMindLook Look;
	bool bShowcase = false;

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
	double WeaponCharge = 0.1;
};
