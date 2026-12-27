#include "Player/MindHero.h"

#include "Camera/PlayerCameraManager.h"
#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Combat/MindRequiem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindLighting.h"
#include "Core/MindMath.h"
#include "Core/MindPrimitiveData.h"
#include "Core/MindScore.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Fx/MindBladeTrail.h"
#include "GameFramework/PlayerController.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"

namespace
{
	/** Duração da proteção depois de cada golpe recebido. */
	constexpr double HurtInvulnerable = 0.30;
	constexpr double KnockInvulnerable = 0.35;
	constexpr double AfterimageInterval = 0.055;
	/** A malha olha para +Y; o ator, para +X. */
	constexpr double MeshYaw = -90.0;
	/** Ponta do cano, nos eixos da pistola. */
	const FVector Barrel(21.0, 0.0, 6.5);
	/** Com o braço ainda subindo, o tiro sai daqui: para o lado, para o alto e à frente do corpo. */
	const FVector RaisedGun(55.0, 32.0, 132.0);
	/** Só ergue as pistolas quem já tirou o braço do lugar. */
	constexpr double GunShown = 0.12;
	constexpr double GunRaised = 0.75;
	/** Pontos por uma esquiva no último instante. */
	constexpr double EvadePoints = 6.0;
	const FName Swords[] = { TEXT("sword_1m"), TEXT("sword_2m"), TEXT("sword_heavy") };
	const TCHAR* GunNames[] = { TEXT("pistol_black"), TEXT("pistol_chrome") };
	const TCHAR* Holsters[] = { TEXT("holster_l"), TEXT("holster_r") };
	const TCHAR* Hands[] = { TEXT("weapon_l"), TEXT("weapon_r") };
}

AMindHero::AMindHero(const FObjectInitializer& Initializer)
	: Super(Initializer.SetDefaultSubobjectClass<UMindHeroMovement>(CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false;
	bUseControllerRotationYaw = false;
	BaseEyeHeight = 60.0f;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(36.0f, 90.0f);
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Capsule->CanCharacterStepUpOn = ECB_No;

	HeroMovement = CastChecked<UMindHeroMovement>(GetCharacterMovement());
	HeroCombat = CreateDefaultSubobject<UMindCombat>(TEXT("Combate"));
	HeroGuns = CreateDefaultSubobject<UMindGuns>(TEXT("Pistolas"));
	HeroRequiem = CreateDefaultSubobject<UMindRequiem>(TEXT("Requiem"));

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -90.0), FRotator(0.0, MeshYaw, 0.0));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetAnimInstanceClass(UMindHeroAnim::StaticClass());
	// o rastro e as partículas leem a pose mesmo com o corpo fora da tela
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// o encaixe no osso fica para Dress: aqui o corpo ainda não tem malha
	const auto Carried = [&](const TCHAR* Name)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Body);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Component;
	};
	HandSword = Carried(TEXT("EspadaNaMao"));
	BackSword = Carried(TEXT("EspadaNasCostas"));
	HolsterGuns = { Carried(TEXT("PistolaEsquerda")), Carried(TEXT("PistolaDireita")) };
	HandGuns = { Carried(TEXT("PistolaNaMaoEsquerda")), Carried(TEXT("PistolaNaMaoDireita")) };
	Trail = CreateDefaultSubobject<UMindBladeTrail>(TEXT("Rastro"));
	Trail->SetupAttachment(GetRootComponent());
}

void AMindHero::BeginPlay()
{
	Dress();
	Super::BeginPlay();
	const UMindRules& Rules = MindData::Rules();
	const FMindHeroClassRules& Class = Rules.Player.Classes[EMindHeroClass::Warrior];
	MaxHp = Class.Hp;
	Hp = MaxHp;
	Equip(Class.Weapon);
	LastFeetZ = GetFeet().Z;
	GetMesh()->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &AMindHero::SampleTrail, GetMesh()));
}

UMindHeroAnim* AMindHero::Anim() const
{
	return Cast<UMindHeroAnim>(GetMesh()->GetAnimInstance());
}

// --- aparência ----------------------------------------------------------------------------------

void AMindHero::Dress()
{
	const UMindCatalog& Art = MindData::Catalog(TEXT("Hero"));
	const FMindLook& Look = MindData::Rules().Wardrobe.DefaultLook;
	TSet<FString> Worn = { TEXT("body"), TEXT("eyes"), TEXT("brow"), TEXT("lash"), TEXT("hair_") + Look.Hair.ToString() };
	EMindGarment Covered = EMindGarment::None;
	const auto Wear = [&](const TCHAR* Part, EMindGarment Garment)
	{
		Worn.Add(Part);
		Covered |= Garment;
	};
	if (Look.Chest == TEXT("camisa") || Look.Chest == TEXT("sobretudo"))
	{
		Wear(TEXT("shirt"), EMindGarment::Shirt);
	}
	if (Look.Chest == TEXT("sobretudo"))
	{
		Wear(TEXT("coat"), EMindGarment::Coat);
	}
	if (Look.Chest == TEXT("terno"))
	{
		Wear(TEXT("terno"), EMindGarment::Terno);
	}
	if (Look.Legs == TEXT("calca"))
	{
		Wear(TEXT("trousers"), EMindGarment::Trousers);
	}
	else
	{
		Worn.Add(TEXT("briefs"));
	}
	if (Look.bBoots)
	{
		Wear(TEXT("boots"), EMindGarment::Boots);
	}
	if (Look.bGloves)
	{
		Wear(TEXT("gloves"), EMindGarment::Gloves);
	}
	if (Look.bHolster)
	{
		Worn.Add(TEXT("holster"));
	}

	// `body__h2` some quando a roupa de número 2 a cobre
	USkeletalMeshComponent* Leader = GetMesh();
	Leader->SetSkeletalMesh(Art.Find<USkeletalMesh>(TEXT("body__h0")));
	Parts = { Leader };
	for (const auto& [Name, Asset] : Art.Items)
	{
		USkeletalMesh* PartMesh = Cast<USkeletalMesh>(Asset);
		FString Id = Name.ToString();
		FString HiddenBy;
		Id.Split(TEXT("__h"), &Id, &HiddenBy);
		if (!PartMesh || Name == TEXT("body__h0") || !Worn.Contains(Id) || EnumHasAnyFlags(Covered, static_cast<EMindGarment>(FCString::Atoi(*HiddenBy))))
		{
			continue;
		}
		USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(this, Name);
		Part->SetSkeletalMesh(PartMesh);
		Part->SetupAttachment(Leader);
		Part->SetLeaderPoseComponent(Leader);
		Part->bUseBoundsFromLeaderPoseComponent = true;
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->RegisterComponent();
		Parts.Add(Part);
	}
	for (USkeletalMeshComponent* Part : Parts)
	{
		MindLighting::MarkCharacter(*Part);
		MindPrimitiveData::Reset(*Part);
	}
	HandSword->AttachToComponent(Leader, FAttachmentTransformRules::KeepRelativeTransform, TEXT("weapon_r"));
	BackSword->AttachToComponent(Leader, FAttachmentTransformRules::KeepRelativeTransform, TEXT("back_weapon"));

	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (const auto& [Gun, Socket] : { TTuple<UStaticMeshComponent*, const TCHAR*>(HolsterGuns[Side], Holsters[Side]), TTuple<UStaticMeshComponent*, const TCHAR*>(HandGuns[Side], Hands[Side]) })
		{
			Gun->SetStaticMesh(MindData::Catalog(TEXT("Weapons")).Find<UStaticMesh>(GunNames[Side]));
			Gun->AttachToComponent(Leader, FAttachmentTransformRules::KeepRelativeTransform, Socket);
			MindLighting::MarkCharacter(*Gun);
			MindPrimitiveData::Reset(*Gun);
		}
	}
	UpdateGuns();
}

bool AMindHero::HasPistols() const
{
	return MindData::Rules().Wardrobe.DefaultLook.bHolster;
}

void AMindHero::Equip(FName WeaponId)
{
	Weapon = &MindData::Weapon(WeaponId);
	UStaticMesh* Blade = MindData::Catalog(TEXT("Weapons")).Find<UStaticMesh>(Weapon->MeshName);
	for (UStaticMeshComponent* Sword : { HandSword.Get(), BackSword.Get() })
	{
		Sword->SetStaticMesh(Blade);
		MindLighting::MarkCharacter(*Sword);
		MindPrimitiveData::Reset(*Sword);
	}
	Combat().HandleWeaponChanged();
}

void AMindHero::CycleWeapon(int32 Step)
{
	if (bControlEnabled && bAlive && !bGhost)
	{
		SwapWeapon(Step);
	}
}

void AMindHero::SwapWeapon(int32 Step)
{
	const int32 Count = UE_ARRAY_COUNT(Swords);
	const int32 Now = FMath::Max(0, MakeArrayView(Swords).Find(Weapon->Id));
	Equip(Swords[(Now + Step + Count) % Count]);
	OnEquipped.Broadcast(*Weapon);
}

double AMindHero::GetBladeReach() const
{
	const UStaticMesh* Blade = HandSword->GetStaticMesh();
	return Blade ? Blade->GetBoundingBox().Max.Z : 0.0;
}

FTransform AMindHero::GetBlade() const
{
	return GetMesh()->GetSocketTransform(TEXT("weapon_r"));
}

void AMindHero::GetAim(FVector& Origin, FVector& Direction) const
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (Player && Player->PlayerCameraManager && Player->GetViewTarget() == this && Player->PlayerCameraManager->GetCameraCacheTime() > 0.0f)
	{
		Origin = Player->PlayerCameraManager->GetCameraLocation();
		Direction = Player->PlayerCameraManager->GetCameraRotation().Vector();
		return;
	}
	// sem a câmera dele, como nos testes: o lugar em que ela estaria
	Direction = View.Vector();
	Origin = GetFeet() + FVector(0.0, 0.0, 172.0) + FRotator(0.0, View.Yaw, 0.0).RotateVector(FVector(0.0, 55.0, 0.0)) - Direction * 430.0;
}

FVector AMindHero::GetMuzzle(int32 Side) const
{
	if (HeroGuns->GetWeight(Side) > GunRaised)
	{
		return HandGuns[Side]->GetComponentTransform().TransformPosition(Barrel);
	}
	return GetFeet() + GetActorRotation().RotateVector(FVector(RaisedGun.X, Side == 0 ? -RaisedGun.Y : RaisedGun.Y, RaisedGun.Z));
}

bool AMindHero::IsSwordInHand() const
{
	return HeroCombat->IsWeaponOut() && !HeroGuns->IsAiming();
}

void AMindHero::SetBodyShown(bool bShown)
{
	bBodyShown = bShown;
	GetMesh()->SetVisibility(bShown, true);
	UpdateSwords(0.0);
	UpdateGuns();
}

// --- vida ---------------------------------------------------------------------------------------

bool AMindHero::IsDodging() const
{
	return HeroMovement->IsDashing() || Grace > 0.0;
}

bool AMindHero::IsAttacking() const
{
	return HeroCombat->IsBusy();
}

bool AMindHero::TakeHit(double Amount, EMindHitKind Kind, const FVector& From, double Push, AActor* By)
{
	if (!bAlive || !bControlEnabled || bGhost)
	{
		return false;
	}
	if (IsDodging())
	{
		if (!bEvadeTold)
		{
			bEvadeTold = true;
			UMindScore::Get(*GetWorld()).RewardEvade();
			HeroCombat->AddPoints(EvadePoints);
			OnEvaded.Broadcast(From);
		}
		return false;
	}
	if (Invulnerable > 0.0 || bShielded)
	{
		return false;
	}

	const bool bHeavy = Kind == EMindHitKind::Heavy;
	const double Taken = Amount * (1.0 - Weapon->Guard);
	Hp = FMath::Max(0.0, Hp - Taken);
	const FVector Flat = MindMath::Flat(GetActorLocation() - From);
	const FVector Away = Flat.SizeSquared() > 100.0 ? Flat.GetSafeNormal() : -GetActorForwardVector();
	HeroMovement->Shove(Away * Push);
	Invulnerable = HurtInvulnerable;
	UMindScore::Get(*GetWorld()).Break(Taken);
	OnHurt.Broadcast({ FMath::RoundToInt32(Taken), Kind, From, Away, By });
	if (Hp <= 0.0)
	{
		Die(Away);
		return true;
	}
	if (bHeavy && !HeroMovement->IsLatched())
	{
		const FMindPlayerRules& Rules = MindData::Rules().Player;
		Stun = Rules.KnockTime;
		StunAge = 0.0;
		Invulnerable = Rules.KnockTime + KnockInvulnerable;
		HeroMovement->ClearPushes();
		HeroMovement->Shove(Away * Push);
		HeroCombat->Interrupt();
		// cai olhando para quem bateu
		Face(MindMath::YawOf(-Away));
	}
	if (UMindHeroAnim* Animator = Anim())
	{
		Animator->PlayHurt(bHeavy);
	}
	return true;
}

void AMindHero::Heal(double Amount)
{
	const double Before = Hp;
	Hp = bAlive ? FMath::Min(MaxHp, Hp + FMath::Max(0.0, Amount)) : Hp;
	if (Hp > Before)
	{
		OnHealed.Broadcast(Hp - Before);
	}
}

void AMindHero::Die(const FVector& Away)
{
	bAlive = false;
	Stun = 0.0;
	HeroCombat->Interrupt();
	HeroCombat->DrawWeapon(false);
	HeroCombat->ClearCombo();
	HeroMovement->DropFromWall();
	Face(MindMath::YawOf(-Away));
	if (UMindHeroAnim* Animator = Anim())
	{
		Animator->PlayDeath();
	}
	OnDied.Broadcast();
}

void AMindHero::Revive()
{
	bAlive = true;
	Hp = MaxHp;
	Invulnerable = 0.0;
	bShielded = false;
	Stun = 0.0;
	Grace = 0.0;
	Lean = FVector2D::ZeroVector;
	HeroMovement->Refresh();
	HeroCombat->Halt();
	HeroCombat->DrawWeapon(false);
	if (UMindHeroAnim* Animator = Anim())
	{
		Animator->Cancel();
	}
	OnRevived.Broadcast();
}

void AMindHero::PlaceAt(const FVector& Feet, double Yaw)
{
	SetActorLocationAndRotation(Feet + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + UMindHeroMovement::GetFloorGap()), FRotator(0.0, Yaw, 0.0), false, nullptr, ETeleportType::ResetPhysics);
	View.Yaw = Yaw;
	StepOffset = 0.0;
	LastFeetZ = Feet.Z;
}

// --- corpo --------------------------------------------------------------------------------------

void AMindHero::Face(double Yaw)
{
	SetActorRotation(FRotator(0.0, Yaw, 0.0));
}

FVector AMindHero::GetFeet() const
{
	return HeroMovement->GetFeet();
}

FVector AMindHero::GetChest() const
{
	return GetFeet() + FVector(0.0, 0.0, HeroMovement->GetState() == EMindPlayerState::Crouch ? 85.0 : 125.0);
}

float AMindHero::GetAirGravityScale() const
{
	return HeroCombat->GetAirGravityScale();
}

void AMindHero::PressJump()
{
	if (bControlEnabled && bAlive && !bGhost)
	{
		HeroMovement->PressJump();
	}
}

void AMindHero::PressDash()
{
	if (!bControlEnabled || !bAlive || bGhost || (Stun > 0.0 && StunAge < MindData::Rules().Player.KnockCancel) || !HeroMovement->StartDash())
	{
		return;
	}
	Stun = 0.0;
	bEvadeTold = false;
	NextAfterimage = 0.0;
	if (UMindHeroAnim* Animator = Anim())
	{
		Animator->Cancel();
	}
	HeroCombat->HandleDash();
	OnDashed.Broadcast();
}

void AMindHero::BeforeMovement(double Delta)
{
	bShielded = Invulnerable > 0.0;
	Invulnerable = FMath::Max(0.0, Invulnerable - Delta);
	Grace = FMath::Max(0.0, Grace - Delta);
	if (Stun > 0.0)
	{
		Stun -= Delta;
		StunAge += Delta;
	}
	HeroCombat->CountDown(Delta);
}

void AMindHero::AfterMovement(double Delta)
{
	if (GetFeet().Z < MindData::Rules().Enemy.Abyss)
	{
		OnLost.Broadcast();
	}
	HeroCombat->Advance(Delta);
	if (HeroMovement->IsDashing())
	{
		NextAfterimage -= Delta;
		if (NextAfterimage <= 0.0)
		{
			NextAfterimage = AfterimageInterval;
			OnAfterimage.Broadcast();
		}
	}
	UpdateMesh(Delta);
	UpdateSwords(Delta);
	UpdateGuns();
}

void AMindHero::UpdateMesh(double Delta)
{
	// inclinação do corpo conforme a aceleração, nos eixos dele
	const FVector Acceleration = GetActorTransform().InverseTransformVectorNoScale(HeroMovement->GetBodyAcceleration()) / 100.0;
	const double Speed = GetVelocity().Size2D() / 100.0;
	const bool bGrounded = HeroMovement->IsMovingOnGround();
	FVector2D Target = FVector2D::ZeroVector;
	if (HeroMovement->IsDashing())
	{
		Target.X = 0.30;
	}
	else if (bGrounded && !IsStunned() && !IsAttacking() && !bGhost)
	{
		Target.X = FMath::Clamp(Acceleration.X * 0.0035, -0.10, 0.10) + Speed * 0.004;
		Target.Y = FMath::Clamp(Acceleration.Y * 0.004, -0.13, 0.13);
	}
	Lean = MindMath::Approach(Lean, Target, 9.0, Delta);

	// num degrau a cápsula sobe de uma vez; o corpo sobe em seguida
	const double FeetZ = GetFeet().Z;
	if (bGrounded && HeroMovement->CurrentFloor.IsWalkableFloor())
	{
		// numa rampa a altura muda com o passo; só o que não vem dela é degrau
		const FVector Normal = HeroMovement->CurrentFloor.HitResult.ImpactNormal;
		const double Slope = Normal.Z > HeroMovement->GetWalkableFloorZ() ? -(Normal.X * GetVelocity().X + Normal.Y * GetVelocity().Y) / Normal.Z * Delta : 0.0;
		StepOffset = FMath::Clamp(StepOffset - (FeetZ - LastFeetZ - Slope), -40.0, 40.0);
	}
	else
	{
		StepOffset = 0.0;
	}
	LastFeetZ = FeetZ;
	StepOffset *= FMath::Exp(-14.0 * Delta);

	const double Spin = Anim() ? Anim()->GetBodySpin() : 0.0;
	const FQuat Tilt = FQuat(FVector::XAxisVector, -Lean.X) * FQuat(FVector::YAxisVector, Lean.Y);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.0, 0.0, StepOffset - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - UMindHeroMovement::GetFloorGap()), FRotator(0.0, MeshYaw + Spin, 0.0).Quaternion() * Tilt);
}

/** A espada some das costas e surge na mão em brasas. */
void AMindHero::UpdateSwords(double Delta)
{
	const bool bInHand = IsSwordInHand();
	const bool bStriking = bGhost || (Anim() && Anim()->IsAttacking());
	HandDissolve = MindMath::MoveToward(HandDissolve, bInHand ? 0.0 : 1.0, Delta / 0.13);
	BackDissolve = MindMath::MoveToward(BackDissolve, bInHand ? 1.0 : 0.0, Delta / 0.20);
	SwordCharge = MindMath::Approach(SwordCharge, bStriking ? 1.0 : 0.10, 10.0, Delta);
	HandSword->SetVisibility(bBodyShown && HandDissolve < 0.99);
	BackSword->SetVisibility(bBodyShown && BackDissolve < 0.99);
	MindPrimitiveData::Set(*HandSword, MindPrimitiveData::Dissolve, HandDissolve);
	MindPrimitiveData::Set(*BackSword, MindPrimitiveData::Dissolve, BackDissolve);
	MindPrimitiveData::Set(*HandSword, MindPrimitiveData::Charge, SwordCharge);
	MindPrimitiveData::Set(*BackSword, MindPrimitiveData::Charge, 0.04f);
}

/** As pistolas saltam dos coldres para as mãos assim que os braços sobem. */
void AMindHero::UpdateGuns()
{
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const bool bRaised = HeroGuns->GetWeight(Side) > GunShown;
		HandGuns[Side]->SetVisibility(bBodyShown && HasPistols() && bRaised);
		HolsterGuns[Side]->SetVisibility(bBodyShown && HasPistols() && !bRaised);
	}
}

/** O rastro lê a lâmina só depois da animação do quadro; antes disso ela ainda está no lugar do quadro anterior. */
void AMindHero::SampleTrail(USkeletalMeshComponent* Body)
{
	const bool bActive = IsSwordInHand() && Anim() && Anim()->IsAttacking();
	Trail->Sample(GetBlade(), GetFeet() + FVector(0.0, 0.0, 120.0), bActive, GetWorld()->GetDeltaSeconds());
}

// --- avisos do movimento ------------------------------------------------------------------------

void AMindHero::NotifyJumped(EMindJump Kind)
{
	if (UMindHeroAnim* Animator = Anim(); Animator && (Kind != EMindJump::Ground || !Animator->IsAttacking()))
	{
		Animator->PlayJump(Kind, HeroMovement->WantsToMove());
	}
	OnJumped.Broadcast(Kind);
}

void AMindHero::NotifyLanded(double Impact)
{
	if (UMindHeroAnim* Animator = Anim())
	{
		Animator->PlayLanding(Impact);
	}
	OnLanded.Broadcast(Impact);
}

void AMindHero::NotifyLatched(const FVector& Normal)
{
	if (UMindHeroAnim* Animator = Anim())
	{
		Animator->Cancel();
	}
	OnLatched.Broadcast(Normal);
}

void AMindHero::NotifyDashEnded()
{
	Grace = MindData::Rules().Player.DodgeGrace;
}
