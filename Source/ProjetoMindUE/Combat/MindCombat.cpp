#include "Combat/MindCombat.h"

#include "Combat/MindEclipse.h"
#include "Combat/MindGuns.h"
#include "Combat/MindMage.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Core/MindScore.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindHexes.h"
#include "Engine/World.h"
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
	/** O mago só se vira para uma magia que cai além disto; de perto, vale a ajuda de mira, pelo menos até este raio. */
	constexpr double CastFar = 60.0;
	constexpr double CastNear = 300.0;
	/** Dano em volta de um ponto: até esta altura dele, com esta parte do corpo dentro do raio. */
	constexpr double BlastHeight = 360.0;
	constexpr double BlastBody = 0.75;
	/** Folga entre o herói e o alvo no fim do avanço. */
	constexpr double LungeGap = 75.0;
	/** Raio da onda, e altura em que ela voa a partir dos pés. */
	constexpr double WaveReach = 170.0;
	constexpr double WaveHeight = 115.0;
	/** Pontos por orbe desfeito e por esquiva no último instante. */
	constexpr double HexPoints = 2.0;
}

FName UMindCombat::GetSkillId(EMindSkill Skill)
{
	return MindData::Rules().Combat.Slots[static_cast<int32>(Skill)];
}

AMindHero& UMindCombat::Hero() const
{
	return *CastChecked<AMindHero>(GetOwner());
}

bool UMindCombat::IsInSpecial() const
{
	return Hero().Requiem().IsActive() || Hero().Eclipse().IsActive();
}

bool UMindCombat::IsAiming() const
{
	return Hero().Guns().IsAiming() || Hero().Mage().IsChanneling();
}

double UMindCombat::GetCooldownTime(EMindSkill Skill) const
{
	return Hero().IsMage() ? Hero().GetWeapon().Skills[static_cast<int32>(Skill)].Cooldown : MindData::Rules().Warrior.Skills[GetSkillId(Skill)];
}

double UMindCombat::GetComboReset() const
{
	return Hero().IsMage() ? MindData::Rules().Mage.ComboReset : MindData::Rules().Warrior.ComboReset;
}

double UMindCombat::GetStarterShare() const
{
	return DashWindow / DashWindowTime;
}

double UMindCombat::GetComboShare() const
{
	return Combo > 0 ? FMath::Clamp(ComboTimer / MindData::Rules().Combat.ComboWindow, 0.0, 1.0) : 0.0;
}

bool UMindCombat::IsSpecialFull() const
{
	return Points >= MindData::Rules().Combat.SpecialCost;
}

// --- pedidos ------------------------------------------------------------------------------------

void UMindCombat::PressAttack()
{
	if (!Hero().bControlEnabled || Hero().IsStunned() || Hero().Movement().IsLatched() || IsInSpecial())
	{
		return;
	}
	if (DashWindow > 0.0)
	{
		Starter();
	}
	else if (AttackTimer > (Hero().IsMage() ? MindData::Rules().Mage.QueueThreshold : MindData::Rules().Warrior.QueueThreshold))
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
	if (!Hero().bControlEnabled || Hero().IsStunned() || IsInSpecial())
	{
		return;
	}
	if (Skill == EMindSkill::Special)
	{
		UseSpecial();
		return;
	}
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	if (Hero().IsMage())
	{
		if (Spend(Skill))
		{
			Hero().Movement().EndDash();
			Begin(Weapon.Skills[static_cast<int32>(Skill)]);
		}
		return;
	}
	if (Skill == EMindSkill::Barrage)
	{
		if (!Hero().HasPistols())
		{
			OnSkillDenied.Broadcast(Skill);
		}
		else if (Spend(Skill))
		{
			Flush();
			Hero().Guns().StartBarrage();
		}
		return;
	}
	const TOptional<FMindAttack>& Attack = Skill == EMindSkill::Launcher ? Weapon.Launcher : Skill == EMindSkill::Spin ? Weapon.Spin : Weapon.Wave;
	if (Spend(Skill))
	{
		Hero().Movement().EndDash();
		Begin(Attack.GetValue(), Skill != EMindSkill::Spin);
	}
}

bool UMindCombat::Spend(EMindSkill Skill)
{
	double& Cooldown = Cooldowns[static_cast<int32>(Skill)];
	if (Cooldown > 0.0 || Hero().Movement().IsLatched())
	{
		OnSkillDenied.Broadcast(Skill);
		return false;
	}
	Cooldown = GetCooldownTime(Skill);
	OnSkillUsed.Broadcast(Skill);
	return true;
}

void UMindCombat::UseSpecial()
{
	if (!IsSpecialFull() || Hero().Movement().IsLatched())
	{
		OnSkillDenied.Broadcast(EMindSkill::Special);
		return;
	}
	Points = 0.0;
	Hero().Movement().EndDash();
	Interrupt();
	if (Hero().IsMage())
	{
		Hero().Eclipse().Start();
	}
	else
	{
		Hero().Requiem().Start();
	}
}

void UMindCombat::AddPoints(double Amount)
{
	// o próprio especial não se recarrega
	if (IsInSpecial() || IsSpecialFull())
	{
		return;
	}
	Points = FMath::Min(Points + Amount, static_cast<double>(MindData::Rules().Combat.SpecialCost));
	if (IsSpecialFull())
	{
		OnSpecialReady.Broadcast();
	}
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

void UMindCombat::Forget()
{
	Pending = nullptr;
	bQueued = false;
	ComboStep = 0;
}

void UMindCombat::LowerArms()
{
	Hero().Guns().Lower();
	Hero().Mage().StopChannel();
}

void UMindCombat::HandleWeaponChanged()
{
	Forget();
	if (Hero().IsMage())
	{
		// o foco seguinte começa guardado
		Hero().Mage().StopChannel();
		DrawWeapon(false);
	}
}

void UMindCombat::Interrupt()
{
	Forget();
	AttackTimer = 0.0;
	LowerArms();
}

void UMindCombat::Leave()
{
	Hero().Requiem().Abort();
	Hero().Eclipse().Abort();
	Interrupt();
	Hero().Mage().Halt();
	Waves.Reset();
	DashWindow = 0.0;
	for (double& Cooldown : Cooldowns)
	{
		Cooldown = 0.0;
	}
	DrawWeapon(false);
}

void UMindCombat::Halt()
{
	Leave();
	ClearCombo();
	BestCombo = 0;
	Points = 0.0;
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
	LowerArms();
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
	AdvanceWaves(Delta);
	// as magias em curso continuam durante o especial (CORRECOES.md, nº 16)
	Hero().Mage().Advance(Delta);
	if (Hero().Requiem().IsActive())
	{
		Hero().Requiem().Advance(Delta);
		return;
	}
	if (Hero().Eclipse().IsActive())
	{
		Hero().Eclipse().Advance(Delta);
		return;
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
	Hero().Guns().Advance(Delta);
	Hero().Mage().AdvanceChannel(Delta);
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
	if (Hero().GetVelocity().Z > 0.0)
	{
		return 1.0f;
	}
	if (IsBusy())
	{
		return FMath::Lerp(0.30f, 1.0f, FMath::Clamp((Hero().Movement().AirHits - 4) / 4.0f, 0.0f, 1.0f));
	}
	return IsAiming() ? 0.55f : 1.0f;
}

// --- golpes -------------------------------------------------------------------------------------

void UMindCombat::Begin(const FMindAttack& Attack, bool bTurn)
{
	Flush();
	AMindHero& Owner = Hero();
	const UMindWeaponData& Weapon = Owner.GetWeapon();
	LowerArms();
	DrawWeapon(true);
	if (Owner.IsMage())
	{
		Owner.Mage().Aim(Attack);
	}
	if (bTurn)
	{
		Owner.Face(GetAttackYaw(Attack));
	}
	if (Attack.Lunge > 0.0f)
	{
		Owner.Movement().Lunge(Owner.GetActorForwardVector(), GetLungeDistance(Attack));
	}
	const double Duration = Attack.Duration * Weapon.SpeedMult;
	AttackTimer = Duration;
	Pending = &Attack;
	PendingTime = Duration * Attack.HitFraction;
	Owner.Movement().AirHold();
	if (UMindHeroAnim* Animator = Owner.Anim())
	{
		Animator->PlayAttack(Attack, PendingTime, Duration);
	}
	if (!Owner.IsMage())
	{
		Owner.Trail->Begin(Attack.Color, Attack.TrailWidth, Weapon.BladeFrom, Owner.GetBladeReach(), PendingTime);
	}
	OnAttackStarted.Broadcast(Attack);
}

double UMindCombat::GetAttackYaw(const FMindAttack& Attack) const
{
	const bool bAround = Attack.ArcCos <= -0.9f;
	if (!Hero().IsMage())
	{
		return bAround ? Hero().View.Yaw : GetAssistedYaw(Hero().GetWeapon().AttackRange + Attack.RangeBonus + AssistReach);
	}
	if (bAround)
	{
		return Hero().GetActorRotation().Yaw;
	}
	// de frente para onde a magia vai cair
	const FVector To = Hero().Mage().GetGoal() - Hero().GetFeet();
	return Attack.Reach > 0.0f && To.Size2D() > CastFar ? MindMath::YawOf(To) : GetAssistedYaw(FMath::Max<double>(Attack.Radius, CastNear) + AssistReach);
}

void UMindCombat::ComboSlash()
{
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	Begin(Weapon.Combo[ComboStep % Weapon.Combo.Num()]);
	ComboStep = (ComboStep + 1) % Weapon.Combo.Num();
	ComboReset = GetComboReset() + Weapon.ComboGrace;
}

void UMindCombat::Starter()
{
	DashWindow = 0.0;
	Hero().Movement().EndDash();
	Begin(Hero().GetWeapon().Starter.GetValue());
	ComboStep = 1;
	ComboReset = GetComboReset();
	if (!Hero().IsMage())
	{
		Hero().OnAfterimage.Broadcast();
	}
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
	if (Hero().IsMage())
	{
		Hero().Mage().Release(Attack);
	}
	else if (Weapon.Wave.IsSet() && &Attack == &Weapon.Wave.GetValue())
	{
		Waves.Add({ ++WaveCount, Hero().GetFeet() + FVector(0.0, 0.0, WaveHeight), Hero().GetActorForwardVector(), &Attack });
	}
	else
	{
		const double Reach = (Attack.bUseDashRange ? Weapon.DashRange : Weapon.AttackRange) + Attack.RangeBonus;
		Melee(Reach, Attack.ArcCos, { Weapon.GetDamage(Attack), Attack.Kind, Attack.Lift }, Attack.Id);
	}
}

TArray<UMindTarget*> UMindCombat::Melee(double Reach, double ArcCos, const FMindBlow& Blow, FName Attack)
{
	const FVector Feet = Hero().GetFeet();
	const FVector Forward = Hero().GetActorForwardVector();
	TArray<UMindTarget*> Struck;
	CutHexes(Hero().GetChest() + Forward * Reach * 0.5, Reach * 0.65);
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
			Apply(*Target, { Blow.Damage, Blow.Kind, Blow.Lift, Target->GetHitPoint(Hero().GetChest()), Direction }, Attack);
			Struck.Add(Target);
		}
	}
	return Struck;
}

TArray<UMindTarget*> UMindCombat::Blast(const FVector& At, double Radius, const FMindBlow& Blow, FName Attack, const TArray<TWeakObjectPtr<UMindTarget>>& Skip, bool bOutward)
{
	const FVector Middle = At + FVector(0.0, 0.0, 100.0);
	TArray<UMindTarget*> Struck;
	CutHexes(Middle, Radius);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = Target->GetFeet() - At;
		if (Skip.Contains(Target) || To.Size2D() > Radius + Target->Shape.Radius * BlastBody || FMath::Abs(To.Z + Target->Height) > BlastHeight)
		{
			continue;
		}
		const FVector Direction = bOutward && To.Size2D() > 15.0 ? To.GetSafeNormal2D() : Hero().GetActorForwardVector();
		Apply(*Target, { Blow.Damage, Blow.Kind, Blow.Lift, Target->GetHitPoint(Middle), Direction }, Attack);
		Struck.Add(Target);
	}
	return Struck;
}

void UMindCombat::AdvanceWaves(double Delta)
{
	for (int32 Index = Waves.Num() - 1; Index >= 0; --Index)
	{
		const FVector From = Waves[Index].At;
		const FVector Step = Waves[Index].Direction * FMindWave::Speed * FMath::Min(Delta, FMindWave::Life - Waves[Index].Age);
		Waves[Index].Age += Delta;
		Waves[Index].At += Step;
		for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
		{
			// o caminho inteiro do quadro conta: a onda é mais rápida que um corpo por quadro
			const FVector Body = Target->GetFeet() + FVector(0.0, 0.0, WaveHeight + Target->Height);
			if (Waves[Index].Struck.Contains(Target) || FMath::PointDistToSegment(Body, From, From + Step) > WaveReach + Target->Shape.Radius)
			{
				continue;
			}
			Waves[Index].Struck.Add(Target);
			// dano fixo: a onda não escala com a arma
			const FMindAttack& Attack = *Waves[Index].Attack;
			Apply(*Target, { Attack.Damage, Attack.Kind, Attack.Lift, Target->GetHitPoint(Waves[Index].At), Waves[Index].Direction }, Attack.Id);
			if (!Waves.IsValidIndex(Index))
			{
				// o acerto terminou a partida e recolheu tudo
				return;
			}
		}
		if (Waves[Index].Age >= FMindWave::Life)
		{
			Waves.RemoveAt(Index);
		}
	}
}

void UMindCombat::CutHexes(const FVector& At, double Reach)
{
	if (UMindHexes* Hexes = GetWorld()->GetSubsystem<UMindHexes>())
	{
		AddPoints(HexPoints * Hexes->Cut(At, Reach));
	}
}

void UMindCombat::Apply(UMindTarget& Target, const FMindBlow& Blow, FName Attack)
{
	if (!Target.bAlive)
	{
		return;
	}
	const FMindCombatRules& Rules = MindData::Rules().Combat;
	const UMindWeaponData& Weapon = Hero().GetWeapon();
	UMindScore& Score = UMindScore::Get(*GetWorld());
	FMindHit Hit;
	Hit.bAirborne = Target.Height > 20.0;
	Target.Strike(Blow);
	BestCombo = FMath::Max(BestCombo, ++Combo);
	ComboTimer = Rules.ComboWindow;
	OnComboChanged.Broadcast(Combo);
	AddPoints(Blow.Damage * Rules.PointsPerDamage * (1.0 + 0.10 * Score.GetRank()));
	Hero().Mage().HandleHit(Blow.Damage);

	Hit.Target = &Target;
	Hit.Damage = Blow.Damage;
	Hit.Kind = Blow.Kind;
	Hit.Point = Blow.Point;
	Hit.Direction = Blow.Direction;
	Hit.Attack = Attack;
	Hit.bKilled = !Target.bAlive;
	Hit.Hitstop = Blow.IsLight() ? 0.0 : Blow.IsStrong() ? FMath::Max(Weapon.Hitstop, 0.036f) : Weapon.Hitstop;
	Hit.Shake = Blow.IsLight() ? 0.04 : Blow.IsStrong() ? FMath::Max(Weapon.Shake, 0.18f) : Weapon.Shake;
	OnHit.Broadcast(Hit);
	Score.AddHit(Hit);
}

// --- mira ---------------------------------------------------------------------------------------

double UMindCombat::GetAssistedYaw(double Reach) const
{
	const double Aim = Hero().View.Yaw;
	if (!MindOptions::Get().bGameAimAssist)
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

FMindAim UMindCombat::AimRay(double Range, double Assist) const
{
	FMindAim Aim;
	Hero().GetAim(Aim.Origin, Aim.Direction);
	// quem está entre a câmera e o herói não é alvo: a arma aponta para a frente
	const double Nearest = FVector::DotProduct(Hero().GetChest() - Aim.Origin, Aim.Direction);
	double Best = Range;
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = Target->GetCenter() - Aim.Origin;
		const double Along = FVector::DotProduct(To, Aim.Direction);
		if (Along >= Nearest && Along <= Best && To.SizeSquared() - Along * Along <= FMath::Square(Target->Shape.Radius + Assist))
		{
			Best = Along;
			Aim.Target = Target;
		}
	}
	Aim.Point = Aim.Target ? Aim.Target->GetSurfacePoint(Aim.Origin, Aim.Direction) : Aim.Origin + Aim.Direction * Range;
	Aim.Normal = -Aim.Direction;
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByObjectType(Wall, Aim.Origin, Aim.Point, FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		Aim.Point = Wall.ImpactPoint;
		Aim.Normal = Wall.ImpactNormal;
		Aim.Target = nullptr;
		Aim.bScenery = true;
	}
	return Aim;
}
