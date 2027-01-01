#include "Player/MindHero.h"

#include "Camera/PlayerCameraManager.h"
#include "Combat/MindCombat.h"
#include "Combat/MindEclipse.h"
#include "Combat/MindGuns.h"
#include "Combat/MindMage.h"
#include "Combat/MindRequiem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindLighting.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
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
	const FName BodyName = TEXT("body__h0");
	const FName RingName = TEXT("anel");
	const FName GloveName = TEXT("luva");
	const FName StaffMesh = TEXT("cajado");
	/** A lua do cajado, nos eixos dele. */
	const FVector StaffTip(0.0, 0.0, 98.5);
	const TCHAR* GunNames[] = { TEXT("pistol_black"), TEXT("pistol_chrome") };
	const TCHAR* Holsters[] = { TEXT("holster_l"), TEXT("holster_r") };
	const TCHAR* Hands[] = { TEXT("weapon_l"), TEXT("weapon_r") };

	/** Nas costas, a lua do cajado fica sobre o ombro direito, com a haste mais em pé que a espada e rente ao corpo. */
	FTransform GetStaffOnBack(double Scale)
	{
		const FQuat Lean(FVector::YAxisVector, FMath::DegreesToRadians(-18.0));
		const FQuat Lay = FQuat(Lean.RotateVector(FVector::XAxisVector), FMath::DegreesToRadians(9.0)) * Lean;
		return FTransform(Lay * FQuat(FVector::YAxisVector, UE_DOUBLE_PI), Lay.RotateVector(FVector::ZAxisVector) * 42.0 - FVector(0.0, 3.0, 0.0), FVector(Scale));
	}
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
	HeroMage = CreateDefaultSubobject<UMindMage>(TEXT("Mago"));
	HeroEclipse = CreateDefaultSubobject<UMindEclipse>(TEXT("Eclipse"));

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
	HandWeapon = Carried(TEXT("ArmaNaMao"));
	BackWeapon = Carried(TEXT("ArmaNasCostas"));
	HolsterGuns = { Carried(TEXT("PistolaEsquerda")), Carried(TEXT("PistolaDireita")) };
	HandGuns = { Carried(TEXT("PistolaNaMaoEsquerda")), Carried(TEXT("PistolaNaMaoDireita")) };
	Trail = CreateDefaultSubobject<UMindBladeTrail>(TEXT("Rastro"));
	Trail->SetupAttachment(GetRootComponent());
}

void AMindHero::BeginPlay()
{
	const FMindSettingsDefaults& Chosen = MindOptions::Get();
	Look = { .bBoots = Chosen.bPlayerBoots, .Chest = Chosen.PlayerChest, .bGloves = Chosen.bPlayerGloves, .Hair = Chosen.PlayerHair, .bHolster = Chosen.bPlayerHolster, .Legs = Chosen.PlayerLegs };
	LastWeapon = { { EMindHeroClass::Warrior, Chosen.PlayerWeapon }, { EMindHeroClass::Mage, Chosen.PlayerFocus } };
	Dress();
	Super::BeginPlay();
	Equip(LastWeapon[Chosen.PlayerClass]);
	LastFeetZ = GetFeet().Z;
	GetMesh()->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &AMindHero::SampleTrail, GetMesh()));
}

UMindHeroAnim* AMindHero::Anim() const
{
	return Cast<UMindHeroAnim>(GetMesh()->GetAnimInstance());
}

// --- aparência ----------------------------------------------------------------------------------

TSet<FName> AMindHero::GetOutfit(EMindHeroClass Class) const
{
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
	if (Class == EMindHeroClass::Mage)
	{
		// o anel e a manopla ocupam as mãos dele
		Worn.Append({ RingName.ToString(), GloveName.ToString() });
	}
	else
	{
		if (Look.bGloves)
		{
			Wear(TEXT("gloves"), EMindGarment::Gloves);
		}
		if (Look.bHolster)
		{
			Worn.Add(TEXT("holster"));
		}
	}

	TSet<FName> Outfit;
	for (const auto& [Name, Asset] : MindData::Catalog(TEXT("Hero")).Items)
	{
		// `body__h2` some quando a roupa de número 2 a cobre
		FString Id = Name.ToString();
		FString HiddenBy;
		Id.Split(TEXT("__h"), &Id, &HiddenBy);
		if (Cast<USkeletalMesh>(Asset) && Worn.Contains(Id) && !EnumHasAnyFlags(Covered, static_cast<EMindGarment>(FCString::Atoi(*HiddenBy))))
		{
			Outfit.Add(Name);
		}
	}
	return Outfit;
}

void AMindHero::Dress()
{
	const UMindCatalog& Art = MindData::Catalog(TEXT("Hero"));
	USkeletalMeshComponent* Leader = GetMesh();
	Leader->SetSkeletalMesh(Art.Find<USkeletalMesh>(BodyName));
	// todas as partes usam a caixa do corpo inteiro, que cabe qualquer golpe: com a da pose parada, as botas sumiam de perto quando ele abria a passada
	Leader->bComponentUseFixedSkelBounds = true;
	Wardrobe = { Leader };
	MindLighting::MarkCharacter(*Leader);
	MindPrimitiveData::Reset(*Leader);
	MakeParts();
	HandWeapon->AttachToComponent(Leader, FAttachmentTransformRules::KeepRelativeTransform, TEXT("weapon_r"));
	BackWeapon->AttachToComponent(Leader, FAttachmentTransformRules::KeepRelativeTransform, TEXT("back_weapon"));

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
}

void AMindHero::MakeParts()
{
	// as partes das duas classes existem desde o começo: a troca só mostra umas e esconde outras
	for (const FName Name : GetOutfit(EMindHeroClass::Warrior).Union(GetOutfit(EMindHeroClass::Mage)))
	{
		if (Name == BodyName || Wardrobe.ContainsByPredicate([&](const USkeletalMeshComponent* Part) { return Part->GetFName() == Name; }))
		{
			continue;
		}
		USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(this, Name);
		Part->SetSkeletalMesh(MindData::Catalog(TEXT("Hero")).Find<USkeletalMesh>(Name));
		Part->SetupAttachment(GetMesh());
		Part->SetLeaderPoseComponent(GetMesh());
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MindLighting::MarkCharacter(*Part);
		Part->RegisterComponent();
		MindPrimitiveData::Reset(*Part);
		Wardrobe.Add(Part);
		RingPart = Name == RingName ? Part : RingPart.Get();
		GlovePart = Name == GloveName ? Part : GlovePart.Get();
	}
}

void AMindHero::Wear(const FMindLook& NewLook)
{
	Look = NewLook;
	MakeParts();
	ShowOutfit();
}

TArray<TObjectPtr<USkeletalMeshComponent>> AMindHero::GetParts(EMindHeroClass Class) const
{
	const TSet<FName> Outfit = GetOutfit(Class);
	return Wardrobe.FilterByPredicate([&](const USkeletalMeshComponent* Part) { return Part == GetMesh() || Outfit.Contains(Part->GetFName()); });
}

void AMindHero::ShowOutfit()
{
	Parts = GetParts(GetHeroClass());
	for (USkeletalMeshComponent* Part : Wardrobe)
	{
		if (!Parts.Contains(Part))
		{
			Part->SetVisibility(false);
		}
	}
	SetBodyShown(bBodyShown);
}

// --- equipamento --------------------------------------------------------------------------------

EMindHeroClass AMindHero::GetHeroClass() const
{
	return Weapon->HeroClass;
}

bool AMindHero::HasPistols() const
{
	return !IsMage() && Look.bHolster;
}

void AMindHero::SetHeroClass(EMindHeroClass Class)
{
	if (Class != GetHeroClass())
	{
		Pick(LastWeapon[Class]);
	}
}

void AMindHero::Pick(FName WeaponId)
{
	if (WeaponId != Weapon->Id)
	{
		Equip(WeaponId);
		OnEquipped.Broadcast(*Weapon);
	}
}

void AMindHero::Equip(FName WeaponId)
{
	const UMindWeaponData& Next = MindData::Weapon(WeaponId);
	const bool bNewClass = !Weapon || GetHeroClass() != Next.HeroClass;
	if (Weapon && bNewClass)
	{
		HeroCombat->Leave();
	}
	Weapon = &Next;
	LastWeapon.Add(Next.HeroClass, WeaponId);

	// o mago leva o cajado às costas mesmo com outro foco em uso
	const double Scale = IsMage() ? MindData::Rules().Wardrobe.StaffScale : 1.0;
	UStaticMesh* Carried = MindData::Catalog(TEXT("Weapons")).Find<UStaticMesh>(IsMage() ? StaffMesh : Weapon->MeshName);
	HandWeapon->SetRelativeTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(Scale)));
	BackWeapon->SetRelativeTransform(IsMage() ? GetStaffOnBack(Scale) : FTransform::Identity);
	for (UStaticMeshComponent* Component : { HandWeapon.Get(), BackWeapon.Get() })
	{
		Component->SetStaticMesh(Carried);
		MindLighting::MarkCharacter(*Component);
		MindPrimitiveData::Reset(*Component);
	}
	if (bNewClass)
	{
		// a vida mantém a proporção
		const double Share = Hp / MaxHp;
		MaxHp = MindData::Rules().Player.Classes[Next.HeroClass].Hp;
		Hp = MaxHp * Share;
		ShowOutfit();
	}
	HeroCombat->HandleWeaponChanged();
}

void AMindHero::CycleWeapon(int32 Step)
{
	if (bControlEnabled && bAlive && !bGhost)
	{
		SwapWeapon(Step);
	}
}

TArray<FName> AMindHero::GetArsenal() const
{
	return MindData::Rules().Player.Weapons.FilterByPredicate([this](FName Id) { return MindData::Weapon(Id).HeroClass == GetHeroClass(); });
}

void AMindHero::SwapWeapon(int32 Step)
{
	const TArray<FName> Arsenal = GetArsenal();
	const int32 Count = Arsenal.Num();
	Pick(Arsenal[(Arsenal.Find(Weapon->Id) + Step + Count) % Count]);
}

// --- vitrine ------------------------------------------------------------------------------------

bool AMindHero::IsCalm() const
{
	return bControlEnabled && !bGhost && !IsStunned() && !IsDodging() && !HeroCombat->IsInSpecial() && HeroMovement->IsMovingOnGround();
}

void AMindHero::SetShowcase(bool bOn, bool bPaused)
{
	bShowcase = bOn;
	bShowcaseArmed = false;
	GetMesh()->SetTickableWhenPaused(bOn && bPaused);
	if (bOn)
	{
		ShowcaseTurn = 0.0;
		HeroMovement->StopMovementImmediately();
		HeroMovement->ClearPushes();
		HeroCombat->Interrupt();
		HeroCombat->DrawWeapon(false);
	}
}

void AMindHero::AdvanceShowcase(double Real)
{
	UpdateMesh(Real);
	UpdateWeapons(Real);
	UpdateGuns();
}

double AMindHero::GetBladeReach() const
{
	const UStaticMesh* Blade = HandWeapon->GetStaticMesh();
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

FVector AMindHero::GetFocusPoint() const
{
	if (Weapon->Id == MindFocus::Staff)
	{
		return HandWeapon->GetComponentTransform().TransformPosition(StaffTip);
	}
	return GetMesh()->GetSocketLocation(Weapon->Id == MindFocus::Ring ? TEXT("middle_01_l") : TEXT("middle_01_r"));
}

bool AMindHero::IsWeaponInHand() const
{
	return (bShowcase ? bShowcaseArmed : HeroCombat->IsWeaponOut() && !HeroGuns->IsAiming()) && (!IsMage() || Weapon->Id == MindFocus::Staff);
}

void AMindHero::SetBodyShown(bool bShown)
{
	bBodyShown = bShown;
	for (USkeletalMeshComponent* Part : Parts)
	{
		Part->SetVisibility(bShown);
	}
	UpdateWeapons(0.0);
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
	const double Taken = Amount * (1.0 - Weapon->Guard) * (1.0 - HeroMage->GetAbsorb());
	Hp = FMath::Max(0.0, Hp - Taken);
	const FVector Flat = MindMath::Flat(GetActorLocation() - From);
	const FVector Away = Flat.SizeSquared() > 100.0 ? Flat.GetSafeNormal() : -GetActorForwardVector();
	HeroMovement->Shove(Away * Push);
	Invulnerable = HurtInvulnerable;
	UMindScore::Get(*GetWorld()).Break(Taken);
	OnHurt.Broadcast({ FMath::RoundToInt32(Taken), Kind, From, Away, By, Amount - Taken });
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
		Animator->PlayHurt(bHeavy, Away);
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
	MoveTo(Feet);
	Face(Yaw);
	View.Yaw = Yaw;
}

void AMindHero::MoveTo(const FVector& Feet)
{
	SetActorLocation(Feet + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + UMindHeroMovement::GetFloorGap()), false, nullptr, ETeleportType::ResetPhysics);
	StepOffset = 0.0;
	LastFeetZ = Feet.Z;
}

void AMindHero::StandAt(const FVector& Feet)
{
	MoveTo(Feet);
	HeroMovement->SetMovementMode(MOVE_Walking);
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

FVector AMindHero::FindGround() const
{
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	const FVector Deep(0.0, 0.0, -4000.0);
	const FVector Feet = GetFeet();
	const FVector At = GetActorLocation();
	// um fio mais magro que o corpo, para descer rente à parede sem começar encostado nela
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 1.0f;
	FHitResult Floor;
	if (GetWorld()->SweepSingleByObjectType(Floor, At, At + Deep, FQuat::Identity, Scenery, FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius() - 1.0f, Half)) && !Floor.bStartPenetrating)
	{
		return Floor.Location - FVector(0.0, 0.0, Half);
	}
	return GetWorld()->LineTraceSingleByObjectType(Floor, Feet + FVector(0.0, 0.0, 30.0), Feet + Deep, Scenery) ? Floor.ImpactPoint : Feet;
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
	UpdateWeapons(Delta);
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
	else if (bGrounded && !IsStunned() && !IsAttacking() && !bGhost && !bShowcase)
	{
		// mais que no original: o corpo se joga na arrancada, na freada e na curva
		Target.X = FMath::Clamp(Acceleration.X * 0.0050, -0.15, 0.15) + Speed * 0.006;
		Target.Y = FMath::Clamp(Acceleration.Y * 0.0055, -0.18, 0.18);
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

	// ao sair da vitrine, o corpo volta ao rumo dele pelo caminho mais curto
	ShowcaseTurn = bShowcase ? ShowcaseTurn : MindMath::Approach(FRotator::NormalizeAxis(ShowcaseTurn), 0.0, 12.0, Delta);
	const double Spin = (Anim() ? Anim()->GetBodySpin() : 0.0) + ShowcaseTurn;
	const FQuat Tilt = FQuat(FVector::XAxisVector, -Lean.X) * FQuat(FVector::YAxisVector, Lean.Y);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.0, 0.0, StepOffset - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - UMindHeroMovement::GetFloorGap()), FRotator(0.0, MeshYaw + Spin, 0.0).Quaternion() * Tilt);
}

/** A arma some das costas e surge na mão em brasas; as runas acendem ao golpear. */
void AMindHero::UpdateWeapons(double Delta)
{
	const bool bInHand = IsWeaponInHand();
	const bool bStriking = bGhost || HeroMage->IsChanneling() || (Anim() && Anim()->IsAttacking());
	// o foco do mago já brilha ao ser sacado
	const double Idle = IsMage() && (bShowcase || HeroCombat->IsWeaponOut()) ? 0.35 : 0.10;
	HandDissolve = MindMath::MoveToward(HandDissolve, bInHand ? 0.0 : 1.0, Delta / 0.13);
	BackDissolve = MindMath::MoveToward(BackDissolve, bInHand ? 1.0 : 0.0, Delta / 0.20);
	WeaponCharge = MindMath::Approach(WeaponCharge, bStriking ? 1.0 : Idle, IsMage() ? 9.0 : 10.0, Delta);
	HandWeapon->SetVisibility(bBodyShown && HandDissolve < 0.99);
	BackWeapon->SetVisibility(bBodyShown && BackDissolve < 0.99);
	MindPrimitiveData::Set(*HandWeapon, MindPrimitiveData::Dissolve, HandDissolve);
	MindPrimitiveData::Set(*BackWeapon, MindPrimitiveData::Dissolve, BackDissolve);
	MindPrimitiveData::Set(*HandWeapon, MindPrimitiveData::Charge, WeaponCharge);
	MindPrimitiveData::Set(*BackWeapon, MindPrimitiveData::Charge, IsMage() ? 0.06f : 0.04f);
	MindPrimitiveData::Set(*RingPart, MindPrimitiveData::Charge, Weapon->Id == MindFocus::Ring ? WeaponCharge : 0.05f);
	MindPrimitiveData::Set(*GlovePart, MindPrimitiveData::Charge, Weapon->Id == MindFocus::Glove ? WeaponCharge : 0.05f);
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
	const bool bActive = !IsMage() && IsWeaponInHand() && Anim() && Anim()->IsAttacking();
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
