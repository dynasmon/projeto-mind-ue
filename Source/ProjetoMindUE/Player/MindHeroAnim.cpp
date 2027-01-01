#include "Player/MindHeroAnim.h"

#include "Animation/AnimSequence.h"
#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Combat/MindMage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "World/MindWeather.h"

namespace
{
	/** Alcance dos raios que procuram o chão sob os pés, para cima e para baixo do plano do corpo. */
	constexpr double FootRayUp = 55.0;
	constexpr double FootRayDown = 50.0;
	constexpr double MaxFootOffset = 42.0;
	/**
	 * Cajado apontado como uma lança: a mão direita no quadril, a esquerda à frente e o ombro dela adiante.
	 * No original a esquerda ficava atrás da direita, do outro lado do corpo, onde não alcança.
	 */
	const FVector PointHand(-20.0, 2.0, -16.0);
	constexpr double PointAcross = 0.16;
	constexpr double PointLow = -0.35;
	constexpr double PointHigh = 0.70;
	constexpr double PointTwist = 0.35;
	constexpr double PointGrip = 34.0;
	/** Clipes soltos que qualquer passo interrompe. */
	const FName Gestures[] = { TEXT("idle_shakeoff"), TEXT("idle_foldarms"), TEXT("idle_subtle") };
	const FName Settles[] = { TEXT("jump_land"), TEXT("land_three_point"), TEXT("hit_chest"), TEXT("hit_head") };

	/** Trancos no corpo: quadril em cm/s (frente em +Y) e tronco em rad/s (X negativo curva para a frente). */
	const FVector StrikeHip(0.0, 34.0, -165.0);
	const FVector StrikeChest(-1.5, 0.0, 0.0);
	const FVector LandChest(-3.2, 0.0, 0.0);
	const FVector ShotChest(0.55, 0.0, 0.30);
	constexpr double LandHip = 0.20;
	constexpr double MaxLandHip = 340.0;
	constexpr double HurtChest = 5.0;
	/** Quanto o corpo exagera o clipe fora dos golpes: na corrida o balanço já vem do clipe. */
	constexpr double CalmVigor = 0.30;

	double BlowOf(EMindHitKind Kind)
	{
		switch (Kind)
		{
		case EMindHitKind::Heavy:
			return 1.0;
		case EMindHitKind::Starter:
			return 0.8;
		case EMindHitKind::Normal:
			return 0.5;
		default:
			return 0.0;
		}
	}

	template <typename TArrayType>
	FName Pick(const TArrayType& Names, int32 Count) { return Names[FMath::RandHelper(Count)]; }
}

void FMindHeroAnimProxy::PreEvaluateAnimation(UAnimInstance* Instance)
{
	Super::PreEvaluateAnimation(Instance);
	FMindRigInput& Asked = CastChecked<UMindHeroAnim>(Instance)->RigInput;
	if (!CastChecked<UMindHeroAnim>(Instance)->bWeight)
	{
		Asked.HipKick = Asked.ChestKick = FVector::ZeroVector;
		Asked.Vigor = Asked.WeaponMass = 0.0;
	}
	Input = Asked;
	Asked.HipKick = Asked.ChestKick = FVector::ZeroVector;
}

// --- pedidos ------------------------------------------------------------------------------------

void UMindHeroAnim::OneShot(FName Clip, double Blend, double Speed, double From, double To, TOptional<double> HoldTime)
{
	Phase = EPhase::Free;
	bReacting = false;
	Play(Clip, Blend, Speed, From, To);
	Busy = HoldTime.Get((To - From) / Speed);
}

void UMindHeroAnim::PlayAttack(const FMindAttack& Attack, double HitDelay, double Duration)
{
	bReacting = false;
	Phase = EPhase::Windup;
	Busy = 0.0;
	HitTime = Attack.ClipHit;
	RecoverTime = Attack.Recover;
	RecoverAge = 0.0;
	WindupAge = 0.0;
	WindupTime = FMath::Max(HitDelay, 0.02);
	WindupSpeed = (Attack.ClipHit - Attack.ClipFrom) / WindupTime;
	Blow = BlowOf(Attack.Kind);
	// num golpe em volta toda quem acelera é o corpo: as duas curvas juntas dariam mais de meia volta entre dois quadros
	bEased = bWeight && Attack.BodySpin == 0.0f;
	RecoverSpeed = (Attack.ClipTo - Attack.ClipHit) / FMath::Max(Attack.Recover, 0.05f);
	Play(Attack.Clip, 0.05, WindupSpeed, Attack.ClipFrom, Attack.ClipTo);
	if (Attack.BodySpin != 0.0f)
	{
		SpinTurn = Attack.BodySpin * 360.0;
		SpinTime = Duration;
		SpinAge = 0.0;
	}
}

void UMindHeroAnim::PlayJump(EMindJump Kind, bool bDirected)
{
	switch (Kind)
	{
	case EMindJump::Ground:
		OneShot(TEXT("jump_start"), 0.06, 1.7, 0.16, 0.62);
		break;
	case EMindJump::Double:
		if (bDirected)
		{
			OneShot(TEXT("backflip"), 0.05, 2.5, 0.72, 1.62);
		}
		else
		{
			OneShot(TEXT("ninjajump_start"), 0.06, 1.6, 0.10, 0.80);
		}
		break;
	case EMindJump::Wall:
		OneShot(TEXT("backflip"), 0.05, 2.4, 0.72, 1.62);
		break;
	}
}

void UMindHeroAnim::PlayLanding(double Impact)
{
	const double Fall = FMath::Min(Impact * LandHip, MaxLandHip);
	RigInput.HipKick.Z -= Fall;
	RigInput.ChestKick += LandChest * (Fall / MaxLandHip);
	if (IsAttacking() || bReacting)
	{
		return;
	}
	if (Impact > 1550.0)
	{
		OneShot(TEXT("land_three_point"), 0.06, 1.25, 0.50, 1.40);
	}
	else if (Impact > 400.0)
	{
		OneShot(TEXT("jump_land"), 0.05, 1.5, 0.14, 0.95);
	}
}

void UMindHeroAnim::PlayHurt(bool bHeavy, const FVector& Away)
{
	// o peito é jogado para o lado do golpe, com os pés no lugar
	RigInput.ChestKick += FVector::CrossProduct(FVector::UpVector, GetSkelMeshComponent()->GetComponentTransform().InverseTransformVectorNoScale(Away)) * HurtChest;
	if (bHeavy)
	{
		Cancel();
		OneShot(TEXT("hit_knockback"), 0.05, 1.12, 0.0, 0.82);
		bReacting = true;
	}
	else if (!IsAttacking() && !IsReacting())
	{
		OneShot(FMath::RandBool() ? TEXT("hit_chest") : TEXT("hit_head"), 0.05, 1.25, 0.0, 0.34);
		bReacting = true;
	}
}

void UMindHeroAnim::PlayRecoil(int32 Side)
{
	RigInput.ChestKick += FVector(ShotChest.X, 0.0, Side == 0 ? -ShotChest.Z : ShotChest.Z);
}

void UMindHeroAnim::PlayDeath()
{
	Cancel();
	OneShot(TEXT("death_b"), 0.08, 1.05, 0.15, 2.45, UE_BIG_NUMBER);
	bReacting = true;
}

void UMindHeroAnim::PlayRequiem(bool bKneeling)
{
	Cancel();
	if (bKneeling)
	{
		OneShot(TEXT("land_three_point"), 0.02, 0.62, 0.62, 1.10, UE_BIG_NUMBER);
	}
	else
	{
		OneShot(TEXT("sword_dash_rm"), 0.08, 0.35, 0.02, 0.17, UE_BIG_NUMBER);
	}
	bReacting = true;
}

void UMindHeroAnim::PlayLevitate(bool bFloating)
{
	Cancel();
	if (bFloating)
	{
		Play(TEXT("levitate"), 0.3);
		Busy = UE_BIG_NUMBER;
	}
	else
	{
		OneShot(TEXT("levitate_in"), 0.12, 1.5, 0.0, 1.9, UE_BIG_NUMBER);
	}
	bReacting = true;
}

void UMindHeroAnim::Cancel()
{
	Phase = EPhase::Free;
	bReacting = false;
	Busy = 0.0;
	Spin = SpinTime = 0.0;
}

// --- a cada quadro ------------------------------------------------------------------------------

void UMindHeroAnim::Decide(double Delta)
{
	const AMindHero* Hero = Cast<AMindHero>(GetOwningActor());
	if (!Hero || !Hero->HasActorBegunPlay())
	{
		return;
	}
	UpdateRig(*Hero, Delta);

	if (SpinTime > 0.0)
	{
		SpinAge += Delta;
		const double K = FMath::Min(SpinAge / SpinTime, 1.0);
		Spin = K < 1.0 ? SpinTurn * (1.0 - FMath::Pow(1.0 - K, 2.2)) : 0.0;
		SpinTime = K < 1.0 ? SpinTime : 0.0;
	}

	const UMindHeroMovement& Movement = Hero->Movement();
	if (Phase == EPhase::Windup && Clips.GetTime() >= HitTime - 0.004)
	{
		Phase = EPhase::Recover;
		RigInput.HipKick += StrikeHip * Blow;
		RigInput.ChestKick += StrikeChest * Blow;
	}
	else if (Phase == EPhase::Windup && Delta > 0.0)
	{
		// arranca devagar e chega ao impacto acelerando, na mesma hora de sempre
		const double Before = WindupAge / WindupTime;
		WindupAge += Delta;
		Clips.Rate = bEased ? (MindWeight::Windup(WindupAge / WindupTime) - MindWeight::Windup(Before)) * WindupTime / Delta : 1.0;
	}
	if (Phase == EPhase::Recover)
	{
		RecoverAge += Delta;
		// desacelera no fim da finalização, para dar peso
		const double K = FMath::Clamp(RecoverAge / RecoverTime, 0.0, 1.0);
		Clips.Rate = RecoverSpeed / WindupSpeed * FMath::Lerp(1.45, 0.45, K);
		if (K >= 1.0 || (K > 0.35 && Movement.WantsToMove() && !Hero->IsAttacking()) || !Clips.IsPlaying())
		{
			Phase = EPhase::Free;
		}
	}
	if (Phase != EPhase::Free)
	{
		return;
	}
	if (Busy > 0.0)
	{
		Busy -= Delta;
		const bool bGrounded = Movement.IsMovingOnGround();
		const bool bLeavesGesture = MakeArrayView(Gestures).Contains(Current) && (Movement.WantsToMove() || Movement.GetState() != EMindPlayerState::Ground || Hero->Combat().IsAiming());
		const bool bLeavesSettle = MakeArrayView(Settles).Contains(Current) && Movement.WantsToMove() && bGrounded;
		if (Busy > 0.0 && !bLeavesGesture && !bLeavesSettle)
		{
			return;
		}
		Busy = 0.0;
		bReacting = false;
	}
	Locomote(*Hero, Delta);
}

void UMindHeroAnim::Loop(FName Clip, double Blend, double Speed)
{
	if (Current != Clip || !Clips.IsPlaying())
	{
		// a troca de marcha preserva a fase da passada
		const TMap<FName, float>& Gait = MindData::Rules().Animator.Gait;
		const FMindClip* Before = Clips.GetCurrent();
		const double Phase01 = Before && Gait.Contains(Clip) && Gait.Contains(Current) ? Before->Time / Before->To : 0.0;
		Play(Clip, Blend);
		Clips.Seek(Phase01 * Clips.GetCurrent()->To);
	}
	Clips.Rate = Speed;
}

void UMindHeroAnim::Hold(FName Clip, double Time, double Blend)
{
	if (Current != Clip)
	{
		Play(Clip, Blend, 0.0);
		Clips.Seek(Time);
	}
}

void UMindHeroAnim::Locomote(const AMindHero& Hero, double Delta)
{
	const UMindHeroMovement& Movement = Hero.Movement();
	const TMap<FName, float>& Gait = MindData::Rules().Animator.Gait;
	const double Speed = Hero.GetVelocity().Size2D();
	const auto Stride = [&](FName Clip, double Blend, double Min, double Max) { Loop(Clip, Blend, FMath::Clamp(Speed / Gait[Clip], Min, Max)); };
	if (Speed > 25.0 || Movement.GetState() != EMindPlayerState::Ground)
	{
		IdleTime = 0.0;
	}
	switch (Movement.GetState())
	{
	case EMindPlayerState::Latch:
		Hold(TEXT("climb_wall"), 0.0, 0.14);
		break;
	case EMindPlayerState::Dash:
		Loop(TEXT("wall_run"), 0.05, 0.35);
		break;
	case EMindPlayerState::Air:
		if (Hero.GetVelocity().Z < -900.0)
		{
			Loop(TEXT("freefall"), 0.35);
		}
		else
		{
			Loop(TEXT("jump_air"), 0.22);
		}
		break;
	case EMindPlayerState::Crouch:
		if (Speed < 25.0)
		{
			Loop(TEXT("crouch_idle"), 0.22);
		}
		else
		{
			Stride(TEXT("crouch_walk"), 0.18, 0.6, 3.1);
		}
		break;
	default:
		if (Hero.IsShowcase())
		{
			Loop(Hero.bShowcaseArmed ? Hero.GetWeapon().IdleClip : FName(TEXT("idle_a")), 0.35);
		}
		else if (Speed < 25.0)
		{
			Loop(Hero.Combat().IsAiming() ? Hero.GetWeapon().AimClip : Hero.Combat().IsWeaponOut() ? Hero.GetWeapon().IdleClip : FName(TEXT("idle_a")), 0.24);
			Fidget(Hero, Delta);
		}
		else if (Speed < 280.0)
		{
			Stride(TEXT("walk_relaxed"), 0.2, 0.7, 2.3);
		}
		else if (Speed < 700.0)
		{
			Stride(TEXT("jog"), 0.2, 0.7, 1.35);
		}
		else
		{
			Stride(TEXT("sprint"), 0.22, 0.9, 1.4);
		}
		break;
	}
}

/** Parado por um tempo, o personagem se solta: pequenos gestos quebram a repetição. */
void UMindHeroAnim::Fidget(const AMindHero& Hero, double Delta)
{
	IdleTime = Hero.Combat().IsWeaponOut() || Hero.Combat().IsAiming() ? 0.0 : IdleTime + Delta;
	if (IdleTime < 9.0)
	{
		return;
	}
	IdleTime = FMath::FRandRange(-6.0, 0.0);
	const FName Clip = Pick(Gestures, UE_ARRAY_COUNT(Gestures));
	const double Length = FMath::Min(FindClip(Clip).GetPlayLength(), 6.0);
	OneShot(Clip, 0.45, 1.0, 0.0, Length, Length - 0.5);
}

// --- camada procedural --------------------------------------------------------------------------

void UMindHeroAnim::UpdateRig(const AMindHero& Hero, double Delta)
{
	const UMindHeroMovement& Movement = Hero.Movement();
	const UMindWeaponData& Weapon = Hero.GetWeapon();
	const FTransform& Body = GetSkelMeshComponent()->GetComponentTransform();
	const bool bGrounded = Movement.IsMovingOnGround();
	const bool bCalm = !Hero.IsStunned() && !Movement.IsDashing() && !Hero.IsGhost();
	const bool bMage = Hero.IsMage();
	const UMindMage& Mage = Hero.Mage();

	const bool bInHand = Hero.IsWeaponInHand();
	// canalizando, o cajado aponta para a mira com as duas mãos, mesmo andando
	const bool bPoints = bInHand && Mage.IsChanneling();
	const FVector Sight = Body.InverseTransformVector(Mage.GetAimPoint() - Hero.GetChest());
	const FVector Shaft(PointAcross, 1.0, FMath::Clamp(Sight.Z / FMath::Max(Sight.Size2D(), 1.0), PointLow, PointHigh));
	const bool bStill = bGrounded && Hero.GetVelocity().Size2D() < 100.0 && Movement.GetState() == EMindPlayerState::Ground;
	const bool bGuard = !IsAttacking() && !IsReacting() && (bPoints || bStill);
	const bool bTwoHands = Weapon.bTwoHanded && bInHand && (IsAttacking() || bPoints || (bGuard && Weapon.bGuardTwoHands));
	RigInput.GripOffset = bPoints ? PointGrip : Weapon.LeftGrip;
	RigInput.GripWeight = MindMath::MoveToward(RigInput.GripWeight, bTwoHands ? 1.0 : 0.0, Delta * (bMage ? 10.0 : bTwoHands ? 14.0 : 7.0));

	// só a espada pesada e o cajado têm uma guarda própria; nas outras armas vale a do clipe
	const bool bOwnGuard = bGuard && bInHand && !Weapon.GuardHand.IsZero();
	if (bOwnGuard)
	{
		RigInput.GuardHand = bPoints ? PointHand : Weapon.GuardHand;
		RigInput.GuardSword = (bPoints ? FRotationMatrix::MakeFromZX(Shaft, FVector::XAxisVector) : FRotationMatrix::MakeFromZX(Weapon.GuardBlade, Weapon.GuardEdge)).ToQuat();
		RigInput.GuardTwist = bPoints ? PointTwist : FMath::DegreesToRadians(Weapon.GuardTwist);
	}
	RigInput.GuardWeight = MindMath::MoveToward(RigInput.GuardWeight, bOwnGuard ? 1.0 : 0.0, Delta * (!bGuard ? 14.0 : bMage ? 7.0 : 4.0));

	const UMindGuns& Guns = Hero.Guns();
	RigInput.AimPoint = Body.InverseTransformPosition(bMage ? Mage.GetAimPoint() : Guns.GetAimPoint());
	for (int32 Side = 0; Side < 2; ++Side)
	{
		RigInput.AimWeight[Side] = bMage ? Mage.GetWeight(Side) : Guns.GetWeight(Side);
		RigInput.Recoil[Side] = bMage ? Mage.GetRecoil(Side) : Guns.GetRecoil(Side);
	}

	RigInput.Vigor = MindMath::Approach(RigInput.Vigor, IsAttacking() || bReacting ? 1.0 : CalmVigor, 14.0, Delta);
	RigInput.WeaponMass = MindMath::Approach(RigInput.WeaponMass, !bInHand ? 0.0 : Weapon.bHeavy ? 1.0 : Weapon.bTwoHanded ? 0.7 : 0.45, 14.0, Delta);

	const bool bLooks = bCalm && !Movement.IsLatched() && !Hero.IsAttacking() && !Hero.IsShowcase();
	RigInput.LookWeight = MindMath::MoveToward(RigInput.LookWeight, bLooks ? 0.8 : 0.0, Delta * 4.0);
	RigInput.LookPoint = Body.InverseTransformPosition(Hero.GetPawnViewLocation() + Hero.View.Vector() * 1000.0);
	RigInput.Wind = UMindWeather::GetWind(GetWorld(), Hero.GetActorLocation());

	RigInput.FootWeight = MindMath::MoveToward(RigInput.FootWeight, bFootIk && bGrounded && bCalm ? 1.0 : 0.0, Delta * 7.0);
	const FMindRigOutput& Last = GetProxyOnGameThread<FMindHeroAnimProxy>().Output;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		double Offset = 0.0;
		FVector Normal = FVector::UpVector;
		if (RigInput.FootWeight > 0.01)
		{
			const FVector Foot = Body.TransformPosition(FVector(Last.Foot[Side].X, Last.Foot[Side].Y, 0.0));
			FHitResult Hit;
			// só o cenário sustenta os pés: pelo canal, o raio também batia no corpo dos inimigos, até no dos que esperam escondidos
			if (GetWorld()->LineTraceSingleByObjectType(Hit, Foot + FVector(0.0, 0.0, FootRayUp), Foot - FVector(0.0, 0.0, FootRayDown), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(MindFoot), false, &Hero)))
			{
				Offset = FMath::Clamp(Hit.ImpactPoint.Z - Foot.Z, -MaxFootOffset, MaxFootOffset);
				Normal = Hit.ImpactNormal.Z >= 0.6 ? FVector(Body.InverseTransformVectorNoScale(Hit.ImpactNormal)) : FVector::UpVector;
			}
		}
		RigInput.Ground[Side] = Offset;
		RigInput.Slope[Side] = Normal;
	}
}

void UMindHeroAnim::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	const AMindHero* Hero = Cast<AMindHero>(GetOwningActor());
	if (!Hero)
	{
		return;
	}
	const FMindRigOutput& Output = GetProxyOnGameThread<FMindHeroAnimProxy>().Output;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (Output.Contact[Side])
		{
			Hero->OnFootstep.Broadcast(Side, GetSkelMeshComponent()->GetComponentTransform().TransformPosition(*Output.Contact[Side]));
		}
	}
}
