#include "Combat/MindGuns.h"

#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"

namespace
{
	constexpr int32 BarrageShots = 6;
	constexpr double BarrageGap = 0.085;
	/** Por quanto tempo os braços ficam erguidos. */
	constexpr double ShotPose = 0.55;
	constexpr double BarragePose = 0.85;
	/** Mais perto da câmera que isto, os braços cruzariam: miram à frente. */
	constexpr double MinAim = 300.0;
	constexpr double NearAim = 600.0;
	/** Entre um tiro e outro os canos acompanham o centro da tela, a esta distância. */
	constexpr double FarAim = 1400.0;
	/** Um tiro segura no ar quem já está nele. */
	constexpr double ShotLift = 250.0;
	const FName Pistol = TEXT("pistol");
	const FName Barrage = TEXT("barrage");
}

AMindHero& UMindGuns::Hero() const
{
	return *CastChecked<AMindHero>(GetOwner());
}

void UMindGuns::StartBarrage()
{
	BarrageLeft = BarrageShots;
	BarrageTimer = 0.0;
	Pose = BarragePose;
}

void UMindGuns::Lower()
{
	Pose = 0.0;
	BarrageLeft = 0;
}

void UMindGuns::Advance(double Delta)
{
	// o relógio pode passar de zero: a sobra é descontada do próximo tiro, e a cadência é a mesma em qualquer taxa de quadros
	Cooldown = Cooldown > 0.0 ? Cooldown - Delta : 0.0;
	Pose = FMath::Max(0.0, Pose - Delta);
	const UMindCombat& Combat = Hero().Combat();
	// com o gatilho preso, a espada termina de descer antes de as pistolas voltarem
	if (Combat.bTrigger && BarrageLeft <= 0 && Hero().bControlEnabled && !Hero().IsStunned() && Cooldown <= 0.0 && !Combat.IsSwinging())
	{
		Fire(Pistol);
	}
	BarrageTimer -= Delta;
	while (BarrageLeft > 0 && BarrageTimer <= 0.0)
	{
		--BarrageLeft;
		BarrageTimer += BarrageGap;
		Cooldown = 0.0;
		Fire(Barrage);
	}
	UpdatePose(Delta);
}

void UMindGuns::Fire(FName Attack)
{
	AMindHero& Owner = Hero();
	if (!Owner.HasPistols() || Owner.Movement().IsLatched())
	{
		return;
	}
	const FMindWarriorRules& Rules = MindData::Rules().Warrior;
	Cooldown += Rules.PistolCooldown;
	Pose = FMath::Max(Pose, ShotPose);
	if (!Owner.Movement().IsDashing())
	{
		Owner.Face(Owner.View.Yaw);
	}
	const int32 Side = NextSide;
	NextSide = 1 - NextSide;
	const FMindAim Aim = Owner.Combat().AimRay(Rules.PistolRange, Rules.PistolAssist);
	AimPoint = FVector::Dist(Aim.Origin, Aim.Point) > MinAim ? Aim.Point : Aim.Origin + Aim.Direction * NearAim;
	Recoil[Side] = 1.0;
	if (UMindHeroAnim* Animator = Owner.Anim())
	{
		Animator->PlayRecoil(Side);
	}
	OnShot.Broadcast(Side, Owner.GetMuzzle(Side), Aim);
	if (Aim.Target)
	{
		Owner.Combat().Apply(*Aim.Target, { Rules.PistolDamage, EMindHitKind::Gun, Aim.Target->Height > 20.0 ? ShotLift : 0.0, Aim.Point, Aim.Direction }, Attack);
	}
}

void UMindGuns::UpdatePose(double Delta)
{
	const bool bAiming = IsAiming();
	if (bAiming && BarrageLeft <= 0 && Pose > 0.1)
	{
		FVector Origin, Direction;
		Hero().GetAim(Origin, Direction);
		AimPoint = MindMath::Approach(AimPoint, Origin + Direction * FarAim, 10.0, Delta);
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Weight[Side] = MindMath::MoveToward(Weight[Side], bAiming ? 1.0 : 0.0, Delta * (bAiming ? 16.0 : 6.0));
		Recoil[Side] = MindMath::Approach(Recoil[Side], 0.0, 20.0, Delta);
	}
}
