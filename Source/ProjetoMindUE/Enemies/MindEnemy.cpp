#include "Enemies/MindEnemy.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindLighting.h"
#include "Core/MindMath.h"
#include "Core/MindPrimitiveData.h"
#include "Animation/AnimSequence.h"
#include "Combat/MindCombat.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemyAnim.h"
#include "Enemies/MindEnemyMovement.h"
#include "Enemies/MindHexes.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Fx/MindBladeTrail.h"
#include "Horde/MindHorde.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Player/MindHero.h"

namespace
{
	/** O corpo vira sombra este tempo depois do golpe, e nunca antes de ficar um instante deitado... */
	constexpr double FadeDelay = 0.85;
	constexpr double LieTime = 0.35;
	/** ...mas quem foi parar longe do chão não espera mais que isto. */
	constexpr double FadeLatest = 1.7;
	/** A pele já se desfaz um pouco antes de a sombra se soltar. */
	constexpr double FadeLead = 0.10;
	constexpr double DownTime = 0.55;
	constexpr double RiseTime = 0.78;
	/** Saída do portão: o goblin vem correndo; o ork, andando. */
	constexpr double EmergeTime = 1.05;
	constexpr double EmergeSpeed = 260.0;
	constexpr double BigEmergeTime = 1.35;
	constexpr double BigEmergeSpeed = 170.0;
	/** Dano acumulado esquecido depois deste tempo sem apanhar. */
	constexpr double PoiseMemory = 1.8;
	/** Um golpe que lança acima disto, em cm/s, tira os pés do chão. */
	constexpr double LiftToFly = 260.0;
	constexpr double FlashTime = 1.0 / 8.5;
	constexpr double LeapResponse = 60.0;
	/** Quem encosta num companheiro ainda entra esta fração do corpo antes de o passo parar; do passo perdido, esta parte vira desvio. */
	constexpr double YieldDepth = 0.25;
	constexpr double YieldSlide = 0.7;
	/** Quem morre leva esta parte do empurrão nos pés, e mais esta na cabeça: é o que o derruba para o lado do golpe. */
	constexpr double TopplePush = 0.35;
	constexpr double ToppleSpin = 0.9;
	/** Nem o mais pesado tomba mais devagar que isto, em rad/s. */
	constexpr double ToppleLeast = 1.0;

	/** A arma cai acelerando, e o corpo se recompõe cada vez mais devagar: expoentes da curva de cada parte. */
	constexpr double FallCurve = 1.55;
	constexpr double RestCurve = 1.5;
	/** Quanto o tronco leva adiante o próprio giro, em radianos por rad/s: num golpe e fora dele. */
	constexpr double AttackCarry = 0.030;
	constexpr double CalmCarry = 0.010;

	// --- fúria ---
	constexpr double FurySpeed = 1.25;
	constexpr double FuryDamage = 1.15;
	constexpr double FuryHaste = 1.18;
	constexpr double FuryRest = 0.6;
	/** Contorno vermelho, em cor linear. */
	const FLinearColor FuryAura(1.0f, 0.010f, 0.004f, 0.9f);

	// --- magias que arrastam e prendem ---
	/** Quanto o corpo demora a ceder ao puxão, e quanto ele pega num corpo pesado. */
	constexpr double PullResponse = 10.0;
	constexpr double HeavyPull = 0.38;
	constexpr double HeavyBind = 0.45;

	/** O anel de choque machuca menos que a pancada que o soltou. */
	constexpr double RingShare = 0.6;
	/** Pés acima disto escapam da pancada no chão. */
	constexpr double AreaHeight = 110.0;
	constexpr double HitSlack = 30.0;
	/** Um golpe em arco mira o herói a esta fração do alcance. */
	constexpr double ArcShare = 0.62;

	// --- caminho ---
	/** Altura do corpo para escolher a malha de navegação: as duas foram geradas para 2 m. */
	constexpr float AgentHeight = 200.0f;
	/** Quem quer andar e em um segundo não sai do lugar está preso. */
	constexpr double WatchTime = 1.0;
	constexpr double WatchDistance = 30.0;
	constexpr double WatchSpeed = 150.0;
	constexpr double DetourTime = 2.0;

	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);

	double Chance(double From, double To) { return FMath::FRandRange(From, To); }
}

AMindEnemy::AMindEnemy(const FObjectInitializer& Initializer)
	: Super(Initializer.SetDefaultSubobjectClass<UMindEnemyMovement>(CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false;
	bUseControllerRotationYaw = false;
	AutoPossessAI = EAutoPossessAI::Disabled;

	EnemyMovement = CastChecked<UMindEnemyMovement>(GetCharacterMovement());
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Capsule->SetCanEverAffectNavigation(false);

	Blocker = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Colisao"));
	Blocker->SetupAttachment(Capsule);
	Blocker->SetCollisionObjectType(ECC_Pawn);
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->CanCharacterStepUpOn = ECB_No;

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
	Body->SetAnimInstanceClass(UMindEnemyAnim::StaticClass());
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->bReceivesDecals = false;

	Target = CreateDefaultSubobject<UMindTarget>(TEXT("Alvo"));
	Target->bAlive = false;
}

void AMindEnemy::Setup(const UMindEnemyData& InData)
{
	Data = &InData;
	const double Radius = Data->Radius * 0.85;
	const double HalfHeight = FMath::Max(Data->Tall / 2.0, Radius + 2.5);
	GetCapsuleComponent()->SetCapsuleSize(Radius, HalfHeight);
	Blocker->SetCapsuleSize(Radius, HalfHeight);

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetRelativeScale3D(FVector(Data->Scale));
	Body->SetSkeletalMesh(MindData::Catalog(Data->GetCatalogId()).Find<USkeletalMesh>(Data->Model));
	Ragdoll.Setup(*Body);
	MindLighting::MarkCharacter(*Body);
	MindPrimitiveData::Reset(*Body);

	Target->Shape = { Data->Radius, Data->Tall * 0.58, Data->Tall * 1.06, Data->Girth };
	Target->OriginHeight = GetActorLocation().Z - GetFeet().Z;
	Target->OnStruck.BindUObject(this, &AMindEnemy::HandleStrike);
	Target->OnPulled.BindUObject(this, &AMindEnemy::HandlePull);
	Target->OnBound.BindUObject(this, &AMindEnemy::HandleBind);

	for (const auto& [Bone, Tip] : { TPair<FName, FVector>(TEXT("weapon_r"), Data->TipR), TPair<FName, FVector>(TEXT("weapon_l"), Data->TipL) })
	{
		if (Tip.Size() > 10.0)
		{
			UMindBladeTrail* Trail = NewObject<UMindBladeTrail>(this);
			Trail->SetupAttachment(GetRootComponent());
			Trail->RegisterComponent();
			Trails.Add(Trail);
			Weapons.Add({ Bone, Tip });
		}
	}
}

void AMindEnemy::BeginPlay()
{
	Super::BeginPlay();
	GetMesh()->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &AMindEnemy::SampleTrails));
	SetActorHiddenInGame(true);
	EnemyMovement->SetComponentTickEnabled(false);
}

UMindHorde& AMindEnemy::Horde() const
{
	return UMindHorde::Get(*GetWorld());
}

UMindEnemyAnim& AMindEnemy::Anim() const
{
	return *CastChecked<UMindEnemyAnim>(GetMesh()->GetAnimInstance());
}

FVector AMindEnemy::GetFeet() const
{
	return EnemyMovement->GetFeet();
}

FVector AMindEnemy::GetRemains() const
{
	const FVector Feet = GetFeet();
	if (!Ragdoll.IsLoose())
	{
		return Feet;
	}
	const FVector Hip = Ragdoll.GetLocation();
	return FVector(Hip.X, Hip.Y, FMindRagdoll::FindFloor(*GetWorld(), Hip + FVector(0.0, 0.0, Data->Girth), Feet.Z));
}

FVector AMindEnemy::GetBone(FName Bone) const
{
	return GetMesh()->GetBoneLocation(Bone);
}

FVector AMindEnemy::ToHero() const
{
	return MindMath::Flat(Hero->GetFeet() - GetFeet());
}

// --- vida e morte -------------------------------------------------------------------------------

void AMindEnemy::Appear(const FVector& Feet, const FVector& Direction, const FMindDifficulty& Rank)
{
	Hero = Horde().GetHero();
	bAngry = false;
	Aura = AuraGoal = FLinearColor::Transparent;
	Bound = 0.0;
	Target->MaxHp = FMath::Max(1, FMath::RoundToInt32(Data->MaxHp * Rank.Hp));
	DamageMult = Rank.Damage;
	SpeedMult = Rank.Speed;
	Target->Restore();
	Poise = PoiseTime = 0.0;
	Detour = Stride = 0.0;
	Cooldowns.Reset();
	Pause = Chance(0.2, 0.9);
	Orbit = FMath::RandBool() ? 1.0 : -1.0;
	EvadeWait = Chance(1.0, 3.0);
	Party = Chance(0.5, 2.2);
	Exit = Direction;
	PlaceAt(Feet, MindMath::YawOf(Direction));
	Flash = 0.0;
	Dissolve = 0.72;
	Eyes = 1.0;
	Anim().Flex.bCalm = true;
	for (UMindBladeTrail* Trail : Trails)
	{
		Trail->Wipe();
	}
	SetActorHiddenInGame(false);
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	EnemyMovement->SetComponentTickEnabled(true);
	EnemyMovement->SetMovementMode(MOVE_Walking);
	Go(EMindEnemyState::Emerge);
	UpdateLook(0.0);
}

void AMindEnemy::PlaceAt(const FVector& Feet, double InYaw)
{
	Yaw = InYaw;
	Walk = Knock = FVector::ZeroVector;
	Target->Height = Target->LiftSpeed = 0.0;
	Path.Reset();
	Trying = 0.0;
	SetActorLocationAndRotation(Feet + GetActorLocation() - GetFeet(), FRotator(0.0, Yaw, 0.0), false, nullptr, ETeleportType::ResetPhysics);
	Place();
}

void AMindEnemy::Dismiss()
{
	DropAttack();
	Ragdoll.Restore();
	Anim().bLoose = false;
	State = EMindEnemyState::Off;
	Target->bAlive = false;
	SetActorHiddenInGame(true);
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EnemyMovement->SetComponentTickEnabled(false);
	OnVanished.Broadcast(*this);
}

void AMindEnemy::HandleStrike(const FMindBlow& Blow)
{
	const bool bGun = Blow.Kind == EMindHitKind::Gun;
	const bool bTick = Blow.Kind == EMindHitKind::Tick;
	const auto ByKind = [&](double Heavy, double Starter, double Gun, double Tick, double Normal)
	{
		return Blow.Kind == EMindHitKind::Heavy ? Heavy : Blow.Kind == EMindHitKind::Starter ? Starter : bGun ? Gun : bTick ? Tick : Normal;
	};
	Flash = 1.0;
	Eyes = 1.0;

	// o tronco cede para onde o golpe vai, com um pouco de torção
	const FVector Local = GetMesh()->GetComponentTransform().InverseTransformVectorNoScale(Blow.Direction);
	const FVector Torque = FVector::CrossProduct(FVector::UpVector, Local) + FVector::UpVector * Chance(-0.6, 0.6);
	Anim().Flex.Kick += Torque * ByKind(9.0, 7.5, 2.2, 1.6, 5.0) * (Data->Weight > 0.5 ? 1.0 : 0.55);
	if (!Target->bAlive)
	{
		Die(Blow);
		return;
	}

	// resistência: os golpes somam e, passando do limite, interrompem o ataque
	Poise += Blow.Damage * (Blow.IsStrong() ? 1.6 : Blow.IsLight() ? 0.45 : 1.0);
	PoiseTime = PoiseMemory;
	const FVector Away = MindMath::Flat(Blow.Direction);
	const double Push = ByKind(550.0, 450.0, 70.0, 0.0, 220.0) * Data->Weight;
	const bool bGuarded = Attack && Attack->bArmor;
	const double Lift = Blow.Lift * Data->Weight;
	if (State != EMindEnemyState::Air)
	{
		Knock = Away * Push * (bGuarded ? 0.35 : 1.0);
	}
	if (Lift > LiftToFly && !bGuarded && State != EMindEnemyState::Emerge)
	{
		Target->LiftSpeed = FMath::Max(Target->LiftSpeed, Lift);
		Knock = Away * Push * 0.45;
		DropAttack();
		if (State != EMindEnemyState::Air)
		{
			Go(EMindEnemyState::Air);
		}
	}
	else if (State == EMindEnemyState::Air)
	{
		// cada acerto segura o alvo no ar
		Target->LiftSpeed = FMath::Max(Target->LiftSpeed, Blow.Lift > 0.0 ? Blow.Lift * 0.8 : 160.0);
	}
	else if (Poise >= Data->Poise && !bGuarded && State != EMindEnemyState::Down && State != EMindEnemyState::Rise)
	{
		Poise = 0.0;
		DropAttack();
		Go(EMindEnemyState::Stagger);
	}
	if (!bAngry && Data->EnrageAt > 0.0f && Target->Hp <= Target->MaxHp * Data->EnrageAt)
	{
		bAngry = true;
		AuraGoal = FuryAura;
		OnEnraged.Broadcast(*this);
	}
}

void AMindEnemy::HandlePull(const FVector& To, double Speed, double Delta)
{
	if (State == EMindEnemyState::Emerge)
	{
		return;
	}
	const bool bLight = Data->Weight > 0.5;
	const FVector Want = MindMath::Flat(To - GetFeet()).GetClampedToMaxSize(100.0) / 100.0 * Speed * (bLight ? 1.0 : HeavyPull);
	Knock = MindMath::Approach(Knock, Want, PullResponse, Delta);
	if (State == EMindEnemyState::Attack && bLight)
	{
		DropAttack();
		Go(EMindEnemyState::Stagger);
	}
}

void AMindEnemy::HandleBind(double Seconds)
{
	const bool bLight = Data->Weight > 0.3;
	Bound = FMath::Max(Bound, Seconds * (bLight ? 1.0 : HeavyBind));
	if (bLight)
	{
		DropAttack();
		if (State == EMindEnemyState::Hunt || State == EMindEnemyState::Attack)
		{
			Go(EMindEnemyState::Stagger);
		}
	}
}

void AMindEnemy::SetAura(const FLinearColor& Color)
{
	AuraGoal = bAngry && Target->bAlive ? FuryAura : Color;
}

void AMindEnemy::Die(const FMindBlow& Blow)
{
	bDiedDown = State == EMindEnemyState::Down;
	FadeAt = FadeDelay;
	bFaded = false;
	Bound = 0.0;
	DropAttack();
	AuraGoal = FLinearColor::Transparent;
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Knock = MindMath::Flat(Blow.Direction) * (Blow.IsStrong() ? 700.0 : 350.0) * FMath::Clamp(Data->Weight + 0.25, 0.3, 1.0);
	if ((Blow.Lift > 150.0 || Target->Height > 20.0) && Data->Weight > 0.3)
	{
		Target->LiftSpeed = FMath::Max(Target->LiftSpeed, FMath::Clamp(Blow.Lift, 300.0, 600.0) * Data->Weight);
	}
	Go(EMindEnemyState::Dead);
	OnDied.Broadcast(*this);
}

void AMindEnemy::Collapse()
{
	// o alto do corpo vai com o golpe e os pés quase ficam: é assim que ele tomba para esse lado
	const FVector Along = Knock * TopplePush;
	const FVector Topple = FVector::CrossProduct(FVector::UpVector, Knock.GetSafeNormal()) * FMath::Max(ToppleLeast, Knock.Size() * ToppleSpin / Data->Tall) + FVector::UpVector * Chance(-1.2, 1.2);
	if (Ragdoll.Release(Along + FVector::UpVector * Target->LiftSpeed, Topple, GetFeet() + FVector::UpVector * Target->Height, bDiedDown))
	{
		FadeAt = bDiedDown ? FadeDelay : FadeLatest;
		// daqui em diante quem anda é o corpo; a cápsula espera por ele, parada
		Knock = FVector::ZeroVector;
		Target->LiftSpeed = 0.0;
		EnemyMovement->SetMovementMode(MOVE_None);
		Anim().bLoose = true;
	}
}

// --- estados ------------------------------------------------------------------------------------

void AMindEnemy::Go(EMindEnemyState Next)
{
	State = Next;
	Clock = 0.0;
	UMindEnemyAnim& Body = Anim();
	const auto Any = [](std::initializer_list<const TCHAR*> Names) { return FName(*(Names.begin() + FMath::RandRange(0, static_cast<int32>(Names.size()) - 1))); };
	switch (Next)
	{
	case EMindEnemyState::Emerge:
		if (Data->IsBig())
		{
			Body.Loop(Data->WalkClip, 0.0, BigEmergeSpeed / Data->WalkSpeed);
		}
		else
		{
			Body.Loop(Data->RunClip, 0.0, FMath::Max(EmergeSpeed / Data->RunSpeed, 0.6));
		}
		break;
	case EMindEnemyState::Hunt:
		Thinking = 0.0;
		break;
	case EMindEnemyState::Stagger:
		if (IsBound())
		{
			Body.Loop(TEXT("dizzy"), 0.05, 1.0);
		}
		else
		{
			Body.Once(Any({ TEXT("hit_chest"), TEXT("hit_head") }), 0.05, 0.42 / Data->StaggerTime);
		}
		break;
	case EMindEnemyState::Air:
		Body.Once(TEXT("knockdown"), 0.06, 1.0, 0.07, 0.27);
		break;
	case EMindEnemyState::Down:
		Body.Once(TEXT("knockdown"), 0.08, 1.0, 0.27, 0.62);
		break;
	case EMindEnemyState::Rise:
		Body.Once(TEXT("getup"), 0.12, 1.75, 0.12, 1.5);
		break;
	case EMindEnemyState::Dead:
	{
		const bool bFlying = Target->Height > 20.0 || Target->LiftSpeed > 0.0;
		const FName Clip = bFlying ? FName(TEXT("death_c")) : Any({ TEXT("death_c"), TEXT("death_b"), TEXT("death_d") });
		Body.Once(Clip, 0.08, 1.25, Clip == TEXT("death_c") ? 0.10 : 0.0);
		break;
	}
	default:
		break;
	}
}

void AMindEnemy::Think(double Delta)
{
	Ragdoll.Hold(CustomTimeDilation < 0.5f);
	if (State == EMindEnemyState::Off || Delta <= 0.0 || !Hero)
	{
		EnemyMovement->Planned = FVector::ZeroVector;
		return;
	}
	Clock += Delta;
	for (auto& [Id, Left] : Cooldowns)
	{
		Left = FMath::Max(0.0, Left - Delta);
	}
	Pause = FMath::Max(0.0, Pause - Delta);
	Bound = FMath::Max(0.0, Bound - Delta);
	EvadeWait = FMath::Max(0.0, EvadeWait - Delta);
	PoiseTime -= Delta;
	Poise = PoiseTime > 0.0 ? Poise : 0.0;

	FVector Want = FVector::ZeroVector;
	switch (State)
	{
	case EMindEnemyState::Emerge:
		Want = Exit * (Data->IsBig() ? BigEmergeSpeed : EmergeSpeed);
		if (Clock > (Data->IsBig() ? BigEmergeTime : EmergeTime))
		{
			OnEmerged.Broadcast(*this);
			Go(EMindEnemyState::Hunt);
		}
		break;
	case EMindEnemyState::Hunt:
		Want = Hunt(Delta);
		WatchProgress(Want, Delta);
		break;
	case EMindEnemyState::Attack:
		Want = TickAttack(Delta);
		break;
	case EMindEnemyState::Stagger:
		if (Clock >= Data->StaggerTime && !IsBound())
		{
			Go(EMindEnemyState::Hunt);
		}
		break;
	case EMindEnemyState::Air:
		Fly(Delta);
		break;
	case EMindEnemyState::Down:
		if (Clock > DownTime)
		{
			Go(EMindEnemyState::Rise);
		}
		break;
	case EMindEnemyState::Rise:
		if (Clock > RiseTime)
		{
			Pause = FMath::Max(Pause, 0.35);
			Go(EMindEnemyState::Hunt);
		}
		break;
	case EMindEnemyState::Dead:
		if (!Ragdoll.IsLoose())
		{
			Collapse();
		}
		if (Ragdoll.IsLoose())
		{
			Ragdoll.Tick(Delta);
			if (const TOptional<double> Speed = Ragdoll.TakeLanding())
			{
				FadeAt = FMath::Clamp(Clock + LieTime, FadeDelay, FadeLatest);
				OnFell.Broadcast(*this, GetRemains(), FMath::Clamp(*Speed / 900.0, 0.2, 1.0));
			}
		}
		else
		{
			Fly(Delta);
		}
		if (!bFaded && Clock >= FadeAt)
		{
			bFaded = true;
			OnFaded.Broadcast(*this);
		}
		if (Clock > FadeAt + MindData::Rules().Enemy.Dissolve)
		{
			Dismiss();
			return;
		}
		break;
	default:
		break;
	}

	// salto interrompido por um golpe: o corpo termina de cair em vez de ficar suspenso
	const bool bLeaping = State == EMindEnemyState::Attack && Attack && Attack->LungeFrom > 0.0f;
	if (Target->Height > 0.0 && State != EMindEnemyState::Air && State != EMindEnemyState::Dead && !bLeaping)
	{
		Fly(Delta);
	}

	const bool bMoves = !IsBound() && (State == EMindEnemyState::Emerge || State == EMindEnemyState::Hunt || State == EMindEnemyState::Attack);
	// quem salta não patina: os pés cravam onde caem, na frente do herói e não dentro dele
	const double Response = bLeaping ? LeapResponse : MindMath::ContinuousRate(Data->Accel);
	Walk = bMoves ? MindMath::Approach(Walk, Want, Response, Delta) : FVector::ZeroVector;
	// o empurrão percorre a mesma distância em qualquer taxa de quadros
	const double Drag = MindMath::ContinuousRate(Target->Height > 5.0 ? 3.2 : 7.5);
	const FVector Shoved = Knock * MindMath::Ease(Drag, Delta) / (Drag * Delta);
	Knock *= FMath::Exp(-Drag * Delta);
	EnemyMovement->Planned = Yield() + Shoved + Apart();
}

void AMindEnemy::AfterMovement(double Delta)
{
	if (State == EMindEnemyState::Off)
	{
		return;
	}
	if (State == EMindEnemyState::Attack)
	{
		const FVector Forward = FRotator(0.0, Yaw, 0.0).Vector();
		Gone += FMath::Max(0.0, FVector::DotProduct(EnemyMovement->Velocity, Forward) * Delta);
		Anim().Pose(Attack->Clip, GetClipTime(Clock));
	}
	if (GetFeet().Z < MindData::Rules().Enemy.Abyss && Target->bAlive)
	{
		Horde().Rescue(*this);
		return;
	}
	if (!Data->Step.IsNone() && (State == EMindEnemyState::Hunt || State == EMindEnemyState::Emerge) && EnemyMovement->Velocity.Size2D() > 80.0)
	{
		Stride += EnemyMovement->Velocity.Size2D() * Delta;
		if (Stride > Data->Tall * 0.62)
		{
			Stride = 0.0;
			OnStep.Broadcast(*this);
		}
	}
	if (!Ragdoll.IsLoose())
	{
		SetActorRotation(FRotator(0.0, Yaw, 0.0));
		Place();
		UpdateGaze();
	}
	UpdateLook(Delta);
}

/** O corpo sobe e desce por `Height`; o ator continua no chão. */
void AMindEnemy::Place()
{
	const double Origin = GetFeet().Z - GetActorLocation().Z;
	GetMesh()->SetRelativeLocation(FVector(0.0, 0.0, Origin + Target->Height + Data->Sole * Data->Scale));
	Blocker->SetRelativeLocation(FVector(0.0, 0.0, Target->Height));
}

void AMindEnemy::Fly(double Delta)
{
	if (Target->Height <= 0.0 && Target->LiftSpeed <= 0.0)
	{
		return;
	}
	MindMath::Fly(Target->Height, Target->LiftSpeed, MindData::Rules().Enemy.LiftGravity, Delta);
	if (Target->Height > 0.0)
	{
		return;
	}
	const double Force = FMath::Clamp(-Target->LiftSpeed / 900.0, 0.2, 1.0);
	Target->Height = Target->LiftSpeed = 0.0;
	OnFell.Broadcast(*this, GetFeet(), Force);
	if (State == EMindEnemyState::Air)
	{
		Go(EMindEnemyState::Down);
	}
}

void AMindEnemy::TurnTo(double Wanted, double Delta, double Rate)
{
	const double Step = Data->TurnRate * Rate * Delta;
	Yaw = FRotator::NormalizeAxis(Yaw + FMath::Clamp(MindMath::Turn(Yaw, Wanted), -Step, Step));
}

// --- perseguição --------------------------------------------------------------------------------

FVector AMindEnemy::Hunt(double Delta)
{
	const FVector To = ToHero();
	const double Distance = To.Size();
	const FVector Forward = To.GetSafeNormal();
	if (!Hero->IsAlive())
	{
		Celebrate(Delta, Forward);
		return FVector::ZeroVector;
	}
	if (bHasTurn)
	{
		// ganhou a vez e o jogador fugiu: passa para outro
		TurnAge += Delta;
		if (TurnAge > MindData::Rules().Enemy.TokenPatience)
		{
			DropAttack();
			Pause = 0.5;
		}
	}
	Thinking -= Delta;
	if (Thinking <= 0.0)
	{
		Thinking = Chance(0.16, 0.26);
		Decide(Distance);
		if (State != EMindEnemyState::Hunt)
		{
			return FVector::ZeroVector;
		}
	}

	const double Fast = Data->Speed * SpeedMult * (bAngry ? FurySpeed : 1.0);
	const FVector Side = FVector(-Forward.Y, Forward.X, 0.0) * Orbit;
	const bool bNear = bSees && Distance < Data->WaitRadius + 120.0;
	FVector Want;
	if (bNear && !bHasTurn && Distance < Data->WaitRadius + 60.0)
	{
		// sem a vez de atacar: ronda o jogador em círculo, sem amontoar
		Want = Side * Fast * 0.42 + Forward * FMath::Clamp((Distance - Data->WaitRadius) / 100.0, -1.0, 1.0) * Fast * 0.7;
	}
	else if (bNear && Distance < Data->KeepMin)
	{
		Want = -Forward * Fast * 0.75;
	}
	else if (bNear && Distance < Data->KeepMax)
	{
		Want = Side * Fast * (Data->KeepMin > 200.0 ? 0.30 : 0.0);
	}
	else
	{
		Want = Steer(Forward) * Fast;
	}
	Want = IsBound() ? FVector::ZeroVector : (Want + Spread() * 240.0).GetClampedToMaxSize(Fast);

	// as pernas acompanham o passo, até 70 graus para o lado; a cabeça é que não larga o jogador
	double Ahead = MindMath::YawOf(Forward);
	if (Want.SizeSquared() > FMath::Square(70.0))
	{
		const double Off = MindMath::Turn(Ahead, MindMath::YawOf(Want));
		Ahead += !bNear ? Off : FMath::Abs(Off) < 126.0 ? FMath::Clamp(Off, -69.0, 69.0) : 0.0;
	}
	TurnTo(Ahead, Delta);
	Locomote(Want);
	return Want;
}

void AMindEnemy::Celebrate(double Delta, const FVector& Forward)
{
	DropAttack();
	TurnTo(MindMath::YawOf(Forward), Delta);
	Party -= Delta;
	UMindEnemyAnim& Body = Anim();
	if (Party <= 0.0)
	{
		Party = Body.FindClip(Data->CheerClip).GetPlayLength() + Chance(1.0, 3.5);
		Body.Once(Data->CheerClip, 0.2);
		OnCheered.Broadcast(*this);
	}
	else if (Body.GetClip() != Data->CheerClip || !Body.IsPlaying())
	{
		Locomote(FVector::ZeroVector);
	}
}

void AMindEnemy::Decide(double Distance)
{
	bSees = Sees();
	bDirect = bSees && Detour <= 0.0 && Fits();
	if (!bDirect)
	{
		FindPath();
	}
	if (FMath::FRand() < 0.05)
	{
		Orbit = -Orbit;
	}

	// salta para fora do alcance de quem está golpeando
	if (bSees && EvadeWait <= 0.0 && Distance < 300.0 && Hero->IsAttacking() && FMath::FRand() < Data->Evade)
	{
		EvadeWait = Chance(3.5, 6.0);
		const FVector Away = -ToHero().GetSafeNormal();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, GetActorForwardVector());
		const int32 Way = FMath::RandRange(0, 2);
		Go(EMindEnemyState::Stagger);
		Clock = Data->StaggerTime - 0.38;
		Knock = (Way == 0 ? Away : (Away * 0.5 + Right * (Way == 1 ? -1.0 : 1.0)).GetSafeNormal()) * 900.0;
		Anim().Once(Way == 0 ? TEXT("dodge_back") : Way == 1 ? TEXT("dodge_left") : TEXT("dodge_right"), 0.06, 1.7, 0.05, 0.75);
		return;
	}
	if (Pause > 0.0 || IsBound() || !bSees)
	{
		return;
	}

	const FMindEnemyAttack* Pick = nullptr;
	double Total = 0.0;
	for (const FMindEnemyAttack& Option : Data->Attacks)
	{
		// do círculo onde ronda já pode pedir a vez: só então avança até o alcance do golpe
		const double Far = Option.bRanged ? Option.MaxRange + 90.0 : FMath::Max(Option.MaxRange + 90.0, Data->WaitRadius + 100.0);
		if (Cooldowns.FindRef(Option.Id) > 0.0 || Distance < Option.MinRange || Distance > Far)
		{
			continue;
		}
		Total += Option.Weight;
		Pick = FMath::FRand() * Total <= Option.Weight ? &Option : Pick;
	}
	if (!Pick)
	{
		return;
	}
	if (!bHasTurn)
	{
		if (!Horde().TakeTurn(Pick->bRanged))
		{
			return;
		}
		bHasTurn = true;
		bRangedTurn = Pick->bRanged;
		TurnAge = 0.0;
	}
	if (Distance <= Pick->MaxRange)
	{
		StartAttack(*Pick);
	}
}

void AMindEnemy::FindPath()
{
	Path.Reset();
	PathIndex = 0;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Floor = Navigation ? Navigation->GetNavDataForProps(FNavAgentProperties(GetCapsuleComponent()->GetScaledCapsuleRadius(), AgentHeight)) : nullptr;
	if (!Floor)
	{
		return;
	}
	const FPathFindingResult Found = Navigation->FindPathSync(FPathFindingQuery(this, *Floor, GetFeet(), Hero->GetFeet()));
	if (Found.IsSuccessful())
	{
		for (const FNavPathPoint& Point : Found.Path->GetPathPoints())
		{
			Path.Add(Point.Location);
		}
	}
}

void AMindEnemy::WatchProgress(const FVector& Want, double Delta)
{
	Detour = FMath::Max(0.0, Detour - Delta);
	Trying = Want.Size() > WatchSpeed ? Trying + Delta : 0.0;
	if (Trying > 0.0 && Trying < WatchTime)
	{
		return;
	}
	if (Trying >= WatchTime && FVector::Dist2D(GetFeet(), TriedFrom) < WatchDistance)
	{
		Detour = DetourTime;
		Orbit = -Orbit;
		bDirect = false;
		FindPath();
	}
	Trying = 0.0;
	TriedFrom = GetFeet();
}

/** Caminho livre: vai reto. Com obstáculo no meio: segue a malha de navegação. */
FVector AMindEnemy::Steer(const FVector& Direct)
{
	if (bDirect || Path.IsEmpty())
	{
		return Direct;
	}
	while (PathIndex < Path.Num() - 1 && FVector::Dist2D(Path[PathIndex], GetFeet()) < 50.0)
	{
		++PathIndex;
	}
	const FVector To = MindMath::Flat(Path[PathIndex] - GetFeet());
	return To.SizeSquared() > 100.0 ? To.GetSafeNormal() : Direct;
}

FVector AMindEnemy::Apart() const
{
	FVector Push = FVector::ZeroVector;
	if (!Target->bAlive || Target->Height > 0.0 || State == EMindEnemyState::Emerge)
	{
		return Push;
	}
	// `Share`: quanto do recuo cabe a este corpo
	const auto Leave = [&](const FVector& Center, double Need, double Share)
	{
		const FVector Offset = MindMath::Flat(GetFeet() - Center);
		if (const double Overlap = Need - Offset.Size(); Overlap > 0.0)
		{
			Push += (Offset.Size() > 1.0 ? Offset.GetSafeNormal() : GetActorRightVector()) * Overlap * 14.0 * Share;
		}
	};
	for (const AMindEnemy* Other : Horde().Living)
	{
		if (Other != this && Other->Target->Height <= 0.0 && Other->State != EMindEnemyState::Emerge)
		{
			const double Sum = Data->Radius + Other->Data->Radius;
			Leave(Other->GetFeet(), Sum * 0.95, Other->Data->Radius / Sum);
		}
	}
	if (Hero->IsAlive() && FMath::Abs(Hero->GetFeet().Z - GetFeet().Z) < Data->Tall)
	{
		Leave(Hero->GetFeet(), GetBodyGap(), 1.0);
	}
	return Push.GetClampedToMaxSize(500.0);
}

FVector AMindEnemy::Yield() const
{
	FVector Step = Walk;
	if (State != EMindEnemyState::Hunt)
	{
		return Step;
	}
	for (const AMindEnemy* Other : Horde().Living)
	{
		if (Other == this || Other->Target->Height > 0.0 || Other->State == EMindEnemyState::Emerge)
		{
			continue;
		}
		const FVector Offset = MindMath::Flat(Other->GetFeet() - GetFeet());
		const double Depth = 1.0 - Offset.Size() / (Data->Radius + Other->Data->Radius);
		const FVector Toward = Offset.GetSafeNormal();
		// pode ir atrás de quem se afasta, no passo dele
		const double Excess = FVector::DotProduct(Step, Toward) - FMath::Max(0.0, FVector::DotProduct(Other->EnemyMovement->Velocity, Toward));
		if (Depth > 0.0 && Excess > 0.0)
		{
			const double Lost = Excess * FMath::Min(1.0, Depth / YieldDepth) * FMath::Min(1.0, Other->Data->Radius / Data->Radius);
			// de frente, cada um passa pela sua direita; de raspão, segue para onde já ia
			const FVector Right(-Toward.Y, Toward.X, 0.0);
			const double Way = FVector::DotProduct(Step, Right) > -0.25 * Step.Size() ? 1.0 : -1.0;
			Step += Right * Way * Lost * YieldSlide - Toward * Lost;
		}
	}
	return Step;
}

FVector AMindEnemy::Spread() const
{
	FVector Push = FVector::ZeroVector;
	for (const AMindEnemy* Other : Horde().Living)
	{
		const FVector Offset = MindMath::Flat(GetFeet() - Other->GetFeet());
		const double Need = Data->Radius + Other->Data->Radius + 35.0;
		if (Other != this && Offset.Size() < Need)
		{
			Push += Offset.GetSafeNormal() * (1.0 - Offset.Size() / Need);
		}
	}
	return Push;
}

/** Distância entre os centros deste corpo e do herói quando se encostam. */
double AMindEnemy::GetBodyGap() const
{
	return Blocker->GetScaledCapsuleRadius() + Hero->GetCapsuleComponent()->GetScaledCapsuleRadius();
}

bool AMindEnemy::Sees() const
{
	FHitResult Hit;
	const FVector Knee(0.0, 0.0, 45.0);
	return !GetWorld()->LineTraceSingleByObjectType(Hit, GetFeet() + Knee, Hero->GetFeet() + Knee, Scenery);
}

bool AMindEnemy::Fits() const
{
	const double Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector To = ToHero();
	const FVector From = GetFeet() + FVector(0.0, 0.0, Radius + 35.0);
	const FVector Way = To.GetClampedToMaxSize(FMath::Max(0.0, To.Size() - Radius - 40.0)) + FVector(0.0, 0.0, Hero->GetFeet().Z - GetFeet().Z);
	FHitResult Hit;
	return !GetWorld()->SweepSingleByObjectType(Hit, From, From + Way, FQuat::Identity, Scenery, FCollisionShape::MakeSphere(Radius));
}

void AMindEnemy::Locomote(const FVector& Want)
{
	const double Speed = EnemyMovement->Velocity.Size2D();
	UMindEnemyAnim& Body = Anim();
	// recuando de frente para o jogador, o passo toca ao contrário
	const double Way = FVector::DotProduct(Want, FRotator(0.0, Yaw, 0.0).Vector()) < -0.35 * Want.Size() - 1.0 ? -1.0 : 1.0;
	if (Speed < 35.0 && Want.Size() < 50.0)
	{
		Body.Loop(Data->IdleClip, 0.22);
	}
	else if (Speed < Data->WalkSpeed * 2.6 && Data->WalkClip != Data->RunClip)
	{
		Body.Loop(Data->WalkClip, 0.18, Way * FMath::Clamp(Speed / Data->WalkSpeed, 0.7, 2.6));
	}
	else
	{
		Body.Loop(Data->RunClip, 0.16, Way * FMath::Clamp(Speed / Data->RunSpeed, 0.55, 1.9));
	}
}

// --- ataque -------------------------------------------------------------------------------------

void AMindEnemy::ForceAttack(FName Id)
{
	if (const FMindEnemyAttack* Found = Data->Attacks.FindByPredicate([&](const FMindEnemyAttack& Option) { return Option.Id == Id; }))
	{
		StartAttack(*Found);
	}
}

void AMindEnemy::StartAttack(const FMindEnemyAttack& Chosen)
{
	Attack = &Chosen;
	Windup = Chosen.Windup / (bAngry ? FuryHaste : 1.0);
	bLocked = false;
	Strikes = Swings = 0;
	Gone = 0.0;
	CutUntil = 0.0;
	Cooldowns.Add(Chosen.Id, Chosen.Cooldown * Chance(0.85, 1.25));
	State = EMindEnemyState::Attack;
	Clock = 0.0;
	Aim = Hero->GetFeet();
	Eyes = 1.0;
	OnWarned.Broadcast(*this, Chosen);
}

double AMindEnemy::GetPeak() const
{
	return Attack->ClipPeak > Attack->ClipFrom ? Attack->ClipPeak : FMath::Lerp(Attack->ClipFrom, Attack->ClipHit, 0.55f);
}

/** Quanto dura a queda da arma: a velocidade natural do clipe, um pouco mais rápida. O resto do aviso é preparação. */
double AMindEnemy::GetFallTime() const
{
	return FMath::Min((Attack->ClipHit - GetPeak()) / 1.15, Windup * (Attack->LungeFrom > 0.0f ? 0.72 : 0.5));
}

double AMindEnemy::GetStrikeDistance() const
{
	return Attack->Area > 0.0f ? Attack->AreaAt : Attack->Reach * ArcShare;
}

FVector AMindEnemy::GetLanding() const
{
	if (bLocked)
	{
		return Landing;
	}
	const FVector Forward = FRotator(0.0, Yaw, 0.0).Vector();
	const double Gap = FVector::DotProduct(Aim - GetFeet(), Forward) - GetStrikeDistance();
	return GetFeet() + Forward * (GetStrikeDistance() + FMath::Clamp(Gap, 0.0, FMath::Max(0.0, Attack->Lunge - Gone)));
}

TOptional<FMindWarning> AMindEnemy::GetWarning() const
{
	if (State != EMindEnemyState::Attack || !Attack || Attack->Area <= 0.0f || Attack->Projectile != EMindProjectile::None || Clock >= Windup)
	{
		return {};
	}
	return FMindWarning{ GetLanding(), Attack->Area, Clock / Windup };
}

double AMindEnemy::GetClipTime(double At) const
{
	const double Falling = GetFallTime();
	const double Peak = GetPeak();
	if (At < Windup - Falling)
	{
		const double K = FMath::Max(0.0, At) / (Windup - Falling);
		return FMath::Lerp(static_cast<double>(Attack->ClipFrom), Peak, K * (2.0 - K));
	}
	if (At < Windup)
	{
		// a arma cai acelerando e chega ao alvo na hora do dano; num salto a queda é a do corpo, que segue o relógio
		const double K = (At - Windup + Falling) / Falling;
		return FMath::Lerp(Peak, static_cast<double>(Attack->ClipHit), Attack->LungeFrom > 0.0f ? K : FMath::Pow(K, FallCurve));
	}
	const double K = FMath::Min((At - Windup) / Attack->Recover, 1.0);
	// o embalo do golpe acaba logo e ele demora a se recompor; quem ainda vai bater de novo segue o relógio
	return FMath::Lerp(static_cast<double>(Attack->ClipHit), static_cast<double>(Attack->ClipTo), Attack->ExtraHits.IsEmpty() ? 1.0 - FMath::Pow(1.0 - K, RestCurve) : K);
}

FVector AMindEnemy::TickAttack(double Delta)
{
	const FMindEnemyAttack& Current = *Attack;
	const double Falling = GetFallTime();
	const bool bLeap = Current.LungeFrom > 0.0f;
	FVector Move = FVector::ZeroVector;
	if (Swings == 0 && Clock >= Windup - (bLeap ? Falling * 0.4 : Falling))
	{
		Cut();
	}
	if (Clock < Windup)
	{
		// mira até 72% da preparação e depois trava: é quando a esquiva para o lado funciona
		if (Clock < Windup * (bLeap ? 0.60 : 0.72))
		{
			TurnTo(MindMath::YawOf(ToHero()), Delta, 0.9);
			Aim = Hero->GetFeet();
		}
		else if (!bLocked)
		{
			Landing = GetLanding();
			bLocked = true;
		}
		if (Current.Lunge > 0.0f)
		{
			// o passo acompanha a queda da arma; o salto só anda enquanto os pés estão no ar
			const auto At = [&](double Clip) { return Windup - Falling + Falling * (Clip - GetPeak()) / (Current.ClipHit - GetPeak()); };
			const double From = bLeap ? At(Current.LungeFrom) : Windup - Falling - 0.10;
			const double To = bLeap ? At(Current.LungeTo) : Windup - 0.02;
			if (Clock > From && Clock < To)
			{
				// o corpo vai para onde a arma alcança o ponto avisado, mesmo que um golpe o tenha tirado do caminho
				const FVector Stand = GetLanding() - FRotator(0.0, Yaw, 0.0).Vector() * GetStrikeDistance();
				Move = MindMath::Flat(Stand - GetFeet()) / FMath::Max(To - Clock, 0.05);
				Move = Move.GetClampedToMaxSize(FMath::Max(1200.0, Current.Lunge / (To - From)));
			}
			if (bLeap)
			{
				Target->Height = FMath::Sin(FMath::Clamp((Clock - From) / (To - From), 0.0, 1.0) * UE_DOUBLE_PI) * 0.12 * Current.Lunge;
			}
		}
	}
	else if (Strikes == 0)
	{
		Target->Height = 0.0;
		Strikes = 1;
		Impact(Current);
	}
	else if (Current.ExtraHits.IsValidIndex(Strikes - 1))
	{
		const double Now = GetClipTime(Clock);
		const double Next = Current.ExtraHits[Strikes - 1];
		if (Swings == Strikes && Now >= Next - 0.14)
		{
			Cut();
		}
		if (Now >= Next)
		{
			++Strikes;
			Impact(Current);
		}
	}
	// o golpe pode ter sido respondido no mesmo instante
	if (State != EMindEnemyState::Attack)
	{
		return FVector::ZeroVector;
	}
	if (Clock >= Windup + Current.Recover)
	{
		EndAttack();
	}
	return Move;
}

/** A arma desce: o assobio e o rastro começam aqui, antes do impacto. */
void AMindEnemy::Cut()
{
	++Swings;
	if (Attack->Projectile != EMindProjectile::None || Attack->Summon > 0)
	{
		return;
	}
	CutUntil = UE_BIG_NUMBER;
	const bool bHeavy = Attack->Kind == EMindHitKind::Heavy || Attack->Area > 0.0f;
	const FLinearColor Color = bHeavy ? FLinearColor(0.89f, 0.022f, 0.010f) : Data->IsBig() ? FLinearColor(0.604f, 0.073f, 0.033f) : FLinearColor(0.342f, 0.319f, 0.234f);
	for (UMindBladeTrail* Trail : Trails)
	{
		Trail->Open(Color, 1.0);
	}
	OnSwung.Broadcast(*this, *Attack);
}

bool AMindEnemy::IsHit(const FMindEnemyAttack& Current, const FVector& At) const
{
	if (Current.Area > 0.0f)
	{
		return FVector::Dist2D(Hero->GetFeet(), At) < Current.Area + HitSlack && Hero->GetFeet().Z - At.Z < AreaHeight;
	}
	const FVector Offset = Hero->GetFeet() - GetFeet();
	const double Distance = Offset.Size2D();
	const bool bFacing = Distance < 70.0 || FMath::Abs(MindMath::Turn(Yaw, MindMath::YawOf(Offset))) < Current.Arc;
	return Distance < Current.Reach + HitSlack && FMath::Abs(Offset.Z) < Data->Tall && bFacing;
}

void AMindEnemy::Impact(const FMindEnemyAttack& Current)
{
	CutUntil = FMath::Min(CutUntil, Clock + 0.08);
	const FVector At = Current.Area > 0.0f ? GetLanding() : GetFeet() + FRotator(0.0, Yaw, 0.0).Vector() * Current.Reach * 0.6;
	const double Damage = Current.Damage * DamageMult * (bAngry ? FuryDamage : 1.0);
	bool bLanded = false;
	if (Current.Projectile != EMindProjectile::None)
	{
		GetWorld()->GetSubsystem<UMindHexes>()->Throw(*this, Current, Damage);
	}
	else if (Current.Summon > 0)
	{
		Horde().Summon(Current.Summon);
	}
	else if (Current.Damage > 0)
	{
		bLanded = IsHit(Current, At) && Hero->TakeHit(Damage, Current.Kind, GetFeet(), Current.Push, this);
		if (Current.bShockwave)
		{
			GetWorld()->GetSubsystem<UMindHexes>()->Shake(*this, At, Damage * RingShare);
		}
	}
	OnStruck.Broadcast(*this, Current, At, bLanded);
}

void AMindEnemy::EndAttack()
{
	DropAttack();
	Pause = Chance(Data->Patience.Min, Data->Patience.Max) * (bAngry ? FuryRest : 1.0);
	Go(EMindEnemyState::Hunt);
}

void AMindEnemy::DropAttack()
{
	Attack = nullptr;
	if (bHasTurn)
	{
		bHasTurn = false;
		Horde().GiveTurn(bRangedTurn);
	}
}

// --- aparência ----------------------------------------------------------------------------------

void AMindEnemy::UpdateGaze()
{
	FMindFlexInput& Flex = Anim().Flex;
	Flex.Stiffness = Data->Weight > 0.5 ? 150.0 : 190.0;
	Flex.Look = FVector2D::ZeroVector;
	Flex.Carry = State == EMindEnemyState::Attack ? AttackCarry : CalmCarry;
	Flex.Lean = State == EMindEnemyState::Attack && Clock < Windup + 0.12 ? FMath::DegreesToRadians(Attack->AimUp) : 0.0;
	if (State != EMindEnemyState::Hunt && State != EMindEnemyState::Attack)
	{
		return;
	}
	// segue o rosto do jogador, com menos força no meio de um golpe
	const FVector To = Hero->GetFeet() + FVector(0.0, 0.0, 155.0) - GetFeet() - FVector(0.0, 0.0, Data->Tall * 0.86);
	const double Side = FMath::DegreesToRadians(MindMath::Turn(Yaw, MindMath::YawOf(To)));
	if (FMath::Abs(Side) < 2.3 && To.Size2D() < 1600.0)
	{
		Flex.Look = FVector2D(FMath::Clamp(Side, -0.95, 0.95), FMath::Clamp(FMath::Atan2(To.Z, FMath::Max(To.Size2D(), 90.0)), -0.45, 0.5)) * (State == EMindEnemyState::Attack ? 0.4 : 1.0);
	}
}

void AMindEnemy::UpdateLook(double Delta)
{
	// o clarão e a aura correm no tempo do jogo: no meio do especial os inimigos estão parados, mas cada corte pisca
	const double Now = GetWorld()->GetDeltaSeconds();
	Flash = FMath::Max(0.0, Flash - Now / FlashTime);
	Aura = MindMath::Approach(Aura, AuraGoal, 6.0, Now);
	Eyes = MindMath::Approach(Eyes, !Target->bAlive ? 0.0 : State == EMindEnemyState::Attack || bAngry ? 1.0 : 0.55, 4.0, Delta);
	Dissolve = Target->bAlive ? FMath::Max(0.0, Dissolve - Delta / 0.8) : FMath::Clamp((Clock - FadeAt + FadeLead) / MindData::Rules().Enemy.Dissolve, 0.0, 1.0);
	USkeletalMeshComponent& Body = *GetMesh();
	MindPrimitiveData::Set(Body, MindPrimitiveData::Flash, Flash * Flash * 0.85);
	MindPrimitiveData::Set(Body, MindPrimitiveData::Dissolve, Dissolve);
	MindPrimitiveData::Set(Body, MindPrimitiveData::Eyes, Eyes);
	MindPrimitiveData::Set(Body, MindPrimitiveData::Aura, Aura);
}

/** Depois da animação do quadro, com as armas já no lugar em que aparecem. */
void AMindEnemy::SampleTrails()
{
	const bool bOpen = State == EMindEnemyState::Attack && Swings > 0 && Clock < CutUntil;
	const FVector Center = GetFeet() + FVector(0.0, 0.0, Data->Tall * 0.55);
	for (int32 Index = 0; Index < Trails.Num(); ++Index)
	{
		if (!bOpen)
		{
			Trails[Index]->Close();
			if (Trails[Index]->GetSampleCount() == 0)
			{
				continue;
			}
		}
		const FTransform Hand = GetMesh()->GetBoneTransform(Weapons[Index].Bone);
		const FVector Tip = Hand.TransformPosition(Weapons[Index].Tip);
		Trails[Index]->SampleLine(FMath::Lerp(Hand.GetTranslation(), Tip, 0.45), Tip, Center, bOpen, GetWorld()->GetDeltaSeconds());
	}
}
