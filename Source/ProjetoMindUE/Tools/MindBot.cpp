#include "Tools/MindBot.h"

#include "Algo/AnyOf.h"
#include "Algo/Count.h"
#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Combat/MindMage.h"
#include "Core/MindMath.h"
#include "Data/MindEnemyData.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Horde/MindHorde.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	constexpr double ThinkTime = 0.05;
	constexpr double LookPitch = -5.7;
	/** Trecho do aviso em que ainda dá para esquivar. */
	constexpr double DodgeFrom = 0.80;
	constexpr double DodgeTo = 0.97;
	/** Por decisão, com a habilidade pronta. */
	constexpr double SkillChance = 0.35;
	/** O mesmo contra um só inimigo leve: guarda para quando valer mais. */
	constexpr double LoneChance = 0.3;
	constexpr double SpecialRange = 900.0;
	constexpr double GunRange = 1600.0;
	constexpr double CrowdRange = 500.0;
	/** Abaixo disto o corpo é pesado: não é lançado por inteiro. */
	constexpr double HeavyWeight = 0.5;

	/** De onde se luta com cada arma. */
	struct FStance
	{
		/** A distância que procura, e quanto pode passar dela antes de andar. */
		double Want = 0.0;
		double Slack = 40.0;
		/** Mais perto que isto, recua. */
		double Near = 0.0;
		/** Alcance dos golpes. */
		double Reach = 0.0;

		static FStance Of(const UMindWeaponData& Weapon, const AMindEnemy& Foe)
		{
			if (Weapon.Id == MindFocus::Staff || Weapon.Id == MindFocus::Ring)
			{
				return { .Want = 700.0, .Slack = 500.0, .Near = 400.0, .Reach = 1500.0 };
			}
			if (Weapon.Id == MindFocus::Glove)
			{
				return { .Want = 260.0, .Reach = 340.0 };
			}
			return { .Want = Weapon.AttackRange * 0.7, .Reach = Weapon.AttackRange + Foe.GetData().Radius };
		}
	};
}

bool MindRobot::IsPlaying()
{
	return Algo::AnyOf(TArray<const TCHAR*>{ TEXT("-MindEnsaio="), TEXT("-MindEquilibrio="), TEXT("-MindAcaso=") }, [](const TCHAR* Option) { return FCString::Stristr(FCommandLine::Get(), Option) != nullptr; });
}

bool MindRobot::IsPerson()
{
	return !IsPlaying() && !GIsAutomationTesting;
}

void MindRobot::Press(const UWorld& World, const FKey& Key, EInputEvent Event)
{
	UGameViewportClient& View = *World.GetGameViewport();
	View.InputKey(FInputKeyEventArgs(View.Viewport, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), Key, Event, FPlatformTime::Cycles64()));
}

void FMindBot::Advance(AMindHero& Hero, double Delta)
{
	Clock -= Delta;
	if (Clock <= UE_KINDA_SMALL_NUMBER)
	{
		Clock += ThinkTime;
		Think(Hero);
	}
	Walk(Hero);
}

void FMindBot::Walk(AMindHero& Hero) const
{
	Hero.Movement().WishDir = FRotator(0.0, Hero.View.Yaw, 0.0).RotateVector(FVector(Way.X, Way.Y, 0.0));
	Hero.Movement().bWishRun = bRun;
}

void FMindBot::Think(AMindHero& Hero)
{
	Way = FVector2D::ZeroVector;
	bRun = false;
	UMindCombat& Combat = Hero.Combat();
	const UMindHorde& Horde = UMindHorde::Get(*Hero.GetWorld());
	const auto Gap = [&](const AMindEnemy& Enemy) { return FVector::Dist(Enemy.GetFeet(), Hero.GetFeet()); };
	const AMindEnemy* Nearest = nullptr;
	for (const AMindEnemy* Enemy : Horde.Living)
	{
		Nearest = Enemy->GetTarget().bAlive && (!Nearest || Gap(*Enemy) < Gap(*Nearest)) ? Enemy : Nearest;
	}
	if (!Nearest || !Hero.IsAlive())
	{
		Hero.Combat().bTrigger = false;
		return;
	}
	const FVector To = MindMath::Flat(Nearest->GetFeet() - Hero.GetFeet());
	const double Distance = To.Size();
	Hero.View = FRotator(LookPitch, To.Rotation().Yaw, 0.0);

	// alguém perto terminando o golpe
	for (const AMindEnemy* Enemy : Horde.Living)
	{
		const FMindEnemyAttack* Attack = Enemy->GetAttack();
		if (!Attack || Attack->Projectile != EMindProjectile::None || Attack->Summon > 0)
		{
			continue;
		}
		const double Reach = FMath::Max(Attack->Reach, Attack->Area + Attack->AreaAt) + Attack->Lunge * 0.6 + 60.0;
		if (Gap(*Enemy) < Reach && Enemy->GetWindupShare() > DodgeFrom && Enemy->GetWindupShare() < DodgeTo && FMath::FRand() < Reflex * 0.5)
		{
			Way.Y = FMath::RandBool() ? 1.0 : -1.0;
			Walk(Hero);
			Hero.PressDash();
			return;
		}
	}

	if (Combat.IsSpecialFull() && ((Horde.Living.Num() >= 3 && Distance < SpecialRange) || Horde.GetBoss()))
	{
		Combat.PressSkill(EMindSkill::Special);
	}
	const FStance Stance = FStance::Of(Hero.GetWeapon(), *Nearest);
	Way.X = Distance > Stance.Want + Stance.Slack ? 1.0 : Distance < Stance.Near ? -1.0 : 0.0;
	bRun = Distance > Stance.Want + 600.0;

	const bool bInReach = Distance < Stance.Reach;
	if (Distance < Stance.Reach + 200.0 && Combat.GetBusyTime() <= ThinkTime)
	{
		const int64 Crowd = Algo::CountIf(Horde.Living, [&](const AMindEnemy* Enemy) { return FVector::Dist(Enemy->GetFeet(), Nearest->GetFeet()) < CrowdRange; });
		for (int32 Index = 0; Index < UMindCombat::SkillCount; ++Index)
		{
			const EMindSkill Skill = static_cast<EMindSkill>(Index);
			if (Combat.GetCooldown(Skill) <= 0.0 && FMath::FRand() < SkillChance && (Crowd >= 2 || Nearest->GetData().Weight < HeavyWeight || FMath::FRand() < LoneChance))
			{
				Combat.PressSkill(Skill);
				return;
			}
		}
	}
	Hero.Combat().bTrigger = !bInReach && Distance < GunRange && !Combat.IsBusy();
	if (bInReach)
	{
		Combat.PressAttack();
	}
}
