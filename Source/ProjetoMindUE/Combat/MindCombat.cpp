#include "Combat/MindCombat.h"

#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Fx/MindBladeTrail.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"

namespace
{
	constexpr double DashWindowTime = 0.42;
	/** Parada, a espada volta às costas depois deste tempo. */
	constexpr double SheatheTime = 2.5;
	/** O golpe só alcança quem está até esta altura do herói. */
	constexpr double MaxHeightGap = 340.0;
	/** A menos disto o alvo é atingido mesmo fora do arco. */
	constexpr double PointBlank = 80.0;
	/** A mira ajuda alvos a até 40 graus da câmera, um pouco além do alcance. */
	constexpr double AssistCos = 0.77;
	constexpr double AssistReach = 160.0;
	/** Folga entre o herói e o alvo no fim do avanço. */
	constexpr double LungeGap = 75.0;
	const FName SkillIds[] = { TEXT("s1"), TEXT("s2") };
}

AMindHero& UMindCombat::Hero() const
{
	return *CastChecked<AMindHero>(GetOwner());
}

// --- pedidos ------------------------------------------------------------------------------------

void UMindCombat::PressAttack()
{
	if (!Hero().bControlEnabled || Hero().IsStunned() || Hero().Movement().IsLatched())
	{
		return;
	}
	if (DashWindow > 0.0)
	{
		Starter();
	}
	else if (AttackTimer > MindData::Rules().Warrior.QueueThreshold)
	{
		bQueued = true;
	}
	else
	{
		ComboSlash();
	}
}

void UMindCombat::PressSkill(EMindSkill Skill)
{
	if (!Hero().bControlEnabled || Hero().IsStunned())
	{
		return;
	}
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	const TOptional<FMindAttack>& Attack = Skill == EMindSkill::Launcher ? Weapon.Launcher : Weapon.Spin;
	double& Cooldown = Cooldowns[static_cast<int32>(Skill)];
	if (Cooldown > 0.0 || Hero().Movement().IsLatched() || !Attack.IsSet())
	{
		OnSkillDenied.Broadcast(Skill);
		return;
	}
	Cooldown = MindData::Rules().Warrior.Skills[SkillIds[static_cast<int32>(Skill)]];
	Hero().Movement().EndDash();
	Begin(Attack.GetValue(), Skill != EMindSkill::Spin);
}

void UMindCombat::DrawWeapon(bool bOut)
{
	Sheathe = bOut ? SheatheTime : Sheathe;
	if (bOut != bWeaponOut)
	{
		bWeaponOut = bOut;
		OnWeaponDrawn.Broadcast(bOut);
	}
}

void UMindCombat::Interrupt()
{
	Pending = nullptr;
	AttackTimer = 0.0;
	bQueued = false;
	ComboStep = 0;
}

void UMindCombat::Halt()
{
	Interrupt();
	DashWindow = 0.0;
	for (double& Cooldown : Cooldowns)
	{
		Cooldown = 0.0;
	}
}

void UMindCombat::ClearCombo()
{
	ComboTimer = 0.0;
	if (Combo > 0)
	{
		Combo = 0;
		OnComboChanged.Broadcast(0);
	}
}

void UMindCombat::HandleDash()
{
	Flush();
	AttackTimer = 0.0;
	bQueued = false;
	DashWindow = DashWindowTime;
}

// --- a cada quadro ------------------------------------------------------------------------------

void UMindCombat::CountDown(double Delta)
{
	// o relógio do golpe pode passar de zero: a sobra é descontada do próximo da fila
	AttackTimer = AttackTimer > 0.0 ? AttackTimer - Delta : 0.0;
	DashWindow = FMath::Max(0.0, DashWindow - Delta);
}

void UMindCombat::Advance(double Delta)
{
	for (double& Cooldown : Cooldowns)
	{
		Cooldown = FMath::Max(0.0, Cooldown - Delta);
	}
	if (ComboTimer > 0.0)
	{
		ComboTimer -= Delta;
		if (ComboTimer <= 0.0)
		{
			ClearCombo();
		}
	}
	if (ComboReset > 0.0)
	{
		ComboReset -= Delta;
		ComboStep = ComboReset <= 0.0 ? 0 : ComboStep;
	}
	if (Pending)
	{
		PendingTime -= Delta;
		if (PendingTime <= 0.0)
		{
			Flush();
		}
	}
	if (bQueued && AttackTimer <= 0.0)
	{
		bQueued = false;
		if (DashWindow > 0.0)
		{
			Starter();
		}
		else
		{
			const double Over = AttackTimer;
			ComboSlash();
			AttackTimer += Over;
			PendingTime += Over;
		}
	}
	const UMindHeroAnim* Animator = Hero().Anim();
	if (bWeaponOut && !IsBusy() && !(Animator && Animator->IsAttacking()))
	{
		Sheathe -= Delta;
		if (Sheathe <= 0.0)
		{
			DrawWeapon(false);
		}
	}
}

float UMindCombat::GetAirGravityScale() const
{
	if (Hero().GetVelocity().Z > 0.0 || !IsBusy())
	{
		return 1.0f;
	}
	return FMath::Lerp(0.30f, 1.0f, FMath::Clamp((Hero().Movement().AirHits - 4) / 4.0f, 0.0f, 1.0f));
}

// --- golpes -------------------------------------------------------------------------------------

void UMindCombat::Begin(const FMindAttack& Attack, bool bTurn)
{
	Flush();
	AMindHero& Owner = Hero();
	const UMindWeaponData& Weapon = Owner.GetWeapon();
	DrawWeapon(true);
	if (bTurn)
	{
		Owner.Face(GetAssistedYaw(Weapon.AttackRange + Attack.RangeBonus + AssistReach));
	}
	if (Attack.Lunge > 0.0f)
	{
		Owner.Movement().Lunge(Owner.GetActorForwardVector(), GetLungeDistance(Attack));
	}
	const double Duration = Attack.Duration * Weapon.SpeedMult;
	AttackTimer = Duration;
	Pending = &Attack;
	PendingTime = Duration * Attack.HitFraction;
	LastAttack = Attack.Id;
	Owner.Movement().AirHold();
	if (UMindHeroAnim* Animator = Owner.Anim())
	{
		Animator->PlayAttack(Attack, PendingTime, Duration);
	}
	Owner.Trail->Begin(Attack.Color, Attack.TrailWidth, Weapon.BladeFrom, Owner.GetBladeReach(), PendingTime);
	OnAttackStarted.Broadcast(Attack);
}

void UMindCombat::ComboSlash()
{
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	Begin(Weapon.Combo[ComboStep % Weapon.Combo.Num()]);
	ComboStep = (ComboStep + 1) % Weapon.Combo.Num();
	ComboReset = MindData::Rules().Warrior.ComboReset + Weapon.ComboGrace;
}

void UMindCombat::Starter()
{
	DashWindow = 0.0;
	Hero().Movement().EndDash();
	Begin(Hero().GetWeapon().Starter.GetValue());
	ComboStep = 1;
	ComboReset = MindData::Rules().Warrior.ComboReset;
	Hero().OnAfterimage.Broadcast();
}

void UMindCombat::Flush()
{
	if (!Pending)
	{
		return;
	}
	const FMindAttack& Attack = *Pending;
	Pending = nullptr;
	OnAttackImpact.Broadcast(Attack);
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	Melee((Attack.bUseDashRange ? Weapon.DashRange : Weapon.AttackRange) + Attack.RangeBonus, Attack.ArcCos, FMath::RoundToInt32(Attack.Damage * Weapon.DamageMult), Attack.Kind, Attack.Lift);
}

int32 UMindCombat::Melee(double Reach, double ArcCos, int32 Damage, EMindHitKind Kind, double Lift)
{
	const FVector Feet = Hero().GetFeet();
	const FVector Forward = Hero().GetActorForwardVector();
	int32 Count = 0;
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = Target->GetFeet() - Feet;
		const double Distance = To.Size2D();
		if (Distance > Reach + Target->Shape.Radius || FMath::Abs(To.Z + Target->Height) > MaxHeightGap)
		{
			continue;
		}
		const FVector Direction = To.GetSafeNormal2D();
		if (ArcCos <= -0.99 || Distance < PointBlank || FVector::DotProduct(Direction, Forward) >= ArcCos)
		{
			Apply(*Target, { Damage, Kind, Lift, Target->GetHitPoint(Hero().GetChest()), Direction });
			++Count;
		}
	}
	return Count;
}

void UMindCombat::Apply(UMindTarget& Target, const FMindBlow& Blow)
{
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	const bool bAirborne = Target.Height > 20.0;
	Target.Strike(Blow);
	BestCombo = FMath::Max(BestCombo, ++Combo);
	ComboTimer = MindData::Rules().Combat.ComboWindow;
	OnComboChanged.Broadcast(Combo);

	FMindHit Hit;
	Hit.Target = &Target;
	Hit.Damage = Blow.Damage;
	Hit.Kind = Blow.Kind;
	Hit.Point = Blow.Point;
	Hit.Direction = Blow.Direction;
	Hit.Attack = LastAttack;
	Hit.bKilled = !Target.bAlive;
	Hit.bAirborne = bAirborne;
	Hit.Hitstop = Blow.IsLight() ? 0.0 : Blow.IsStrong() ? FMath::Max(Weapon.Hitstop, 0.036f) : Weapon.Hitstop;
	Hit.Shake = Blow.IsLight() ? 0.04 : Blow.IsStrong() ? FMath::Max(Weapon.Shake, 0.18f) : Weapon.Shake;
	OnHit.Broadcast(Hit);
}

double UMindCombat::GetAssistedYaw(double Reach) const
{
	const double Aim = Hero().View.Yaw;
	if (!MindData::Rules().Settings.Defaults.bGameAimAssist)
	{
		return Aim;
	}
	double Best = -UE_BIG_NUMBER;
	double Yaw = Aim;
	for (const UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = Target->GetFeet() - Hero().GetFeet();
		const double Distance = To.Size2D();
		const double Cosine = FMath::Cos(FMath::DegreesToRadians(MindMath::Turn(Aim, MindMath::YawOf(To))));
		if (Distance > Reach + Target->Shape.Radius || Distance < 5.0 || Cosine < AssistCos)
		{
			continue;
		}
		// cada metro de distância vale 0,03 de alinhamento
		if (const double Score = Cosine - Distance * 0.0003; Score > Best)
		{
			Best = Score;
			Yaw = MindMath::YawOf(To);
		}
	}
	return Yaw;
}

double UMindCombat::GetLungeDistance(const FMindAttack& Attack) const
{
	double Distance = Attack.Lunge;
	for (const UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = MindMath::Flat(Target->GetFeet() - Hero().GetFeet());
		if (Target->Height <= 100.0 && FVector::DotProduct(To.GetSafeNormal(), Hero().GetActorForwardVector()) > 0.8)
		{
			Distance = FMath::Min(Distance, FMath::Max(0.0, To.Size() - Target->Shape.Radius - LungeGap));
		}
	}
	return Distance;
}
