#include "Combat/MindMage.h"

#include "Algo/Sort.h"
#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	const FVector Up = FVector::UpVector;
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	const FName MoonRayId = TEXT("luar");
	const FName NeedleId = TEXT("agulha");

	// --- mira ---
	/** A câmera fica atrás do herói: a linha dela precisa ir além do alcance. */
	constexpr double SightBeyond = 500.0;
	/** A mira procura pelo menos até aqui, mesmo em magia sem alcance próprio. */
	constexpr double LeastReach = 600.0;
	/** Ninguém na linha da mira: vale o alvo mais alinhado com a câmera, acima deste cosseno... */
	constexpr double LooseCos = 0.86;
	/** ...e, sem ninguém, o chão a esta distância. */
	constexpr double OpenReach = 700.0;
	/** Altura do peito de alguém no ponto escolhido. */
	constexpr double AimHeight = 110.0;
	/** Um alvo já no ar é segurado por agulhas, luar e arco, cada um com a sua força. */
	constexpr double Airborne = 20.0;
	constexpr double NeedleHold = 220.0;
	constexpr double RayHold = 120.0;
	constexpr double ArcHold = 140.0;

	// --- cajado ---
	constexpr double BladeSpeed = 2100.0;
	constexpr double ColumnGap = 0.13;
	constexpr double ColumnStep = 250.0;
	constexpr double OrbitTime = 5.0;
	constexpr double OrbitOpen = 0.4;
	constexpr double OrbitTurn = 4.6;
	constexpr double OrbitRest = 0.42;
	constexpr double MoonReach = 75.0;
	constexpr double GlassFrom = 0.18;
	constexpr double GlassGap = 0.105;
	constexpr double GlassReach = 145.0;
	constexpr double GlassSeeks = 0.55;
	constexpr double SunSpeed = 1700.0;
	constexpr double SunFlight = 2.0;
	constexpr double SunHeight = 160.0;
	constexpr double SunTime = 1.5;
	constexpr double SunPull = 900.0;
	constexpr double SunTick = 0.26;
	constexpr double SunTickShare = 0.13;

	// --- anel ---
	constexpr double NeedleSpeed = 2700.0;
	constexpr double NeedleTurn = 7.0;
	constexpr double NeedleReach = 22.0;
	constexpr double NeedleSpread = 0.13;
	constexpr double ThornsRise = 0.30;
	constexpr double ThornsTime = 0.42;
	constexpr double ImpaleDelay = 0.10;
	constexpr double WaltzOut = 0.34;
	constexpr double WaltzBack = 0.40;
	constexpr double WaltzReach = 80.0;
	constexpr double WaltzHeal = 2.0;
	constexpr double ChainHold = 2.4;
	constexpr double ChainTime = 2.45;
	constexpr double ChainTick = 0.4;
	constexpr double LanceSpeed = 3200.0;
	constexpr double LanceHalf = 140.0;
	constexpr double LanceReach = 75.0;

	// --- manopla ---
	constexpr double LeapReach = 500.0;
	constexpr double StepShield = 0.45;
	constexpr double StepDelay = 0.42;
	constexpr double StepBurst = 170.0;
	constexpr int32 StepBursts = 3;
	constexpr double CageTime = 3.2;
	constexpr double CageTick = 0.38;
	constexpr double HandPull = 800.0;
	constexpr double HandCrush = 0.62;
	constexpr double HandTime = 1.35;

	// --- canalizar ---
	constexpr double FirstPulse = 0.10;
	/** Mais perto da câmera que isto, os braços cruzariam: miram à frente. */
	constexpr double MinAim = 300.0;
	constexpr double NearAim = 600.0;
	/** O raio de luar perde força a cada um que atravessa, e para abaixo deste resto. */
	constexpr double RayShare = 0.75;
	constexpr double RayLeast = 0.35;
	constexpr double ArcCos = 0.72;

	/** O original conta estes intervalos em passos inteiros de 1/60 s: o dano por segundo é o mesmo em qualquer taxa de quadros. */
	double Steps(double Seconds) { return FMath::CeilToDouble(Seconds * 60.0 - 0.01) / 60.0; }

	double FlatDistance(const UMindTarget& Target, const FVector& At) { return FVector::Dist2D(Target.GetFeet(), At); }
}

AMindHero& UMindMage::Hero() const
{
	return *CastChecked<AMindHero>(GetOwner());
}

double UMindMage::GetAbsorb() const
{
	return Live.ContainsByPredicate([](const TSharedRef<FMindSpell>& Spell) { return Spell->Advance == &UMindMage::TurnMoons; }) ? MindData::Rules().Mage.MoonGuard : 0.0;
}

double UMindMage::GetWeight(int32 Side) const
{
	return Hero().GetWeapon().Id == (Side == 0 ? MindFocus::Ring : MindFocus::Glove) ? ArmWeight : 0.0;
}

double UMindMage::GetRecoil(int32 Side) const
{
	return bChanneling && Side == 0 && Hero().GetWeapon().Id == MindFocus::Ring ? 0.30 * FMath::Abs(FMath::Sin(HoldTime * 26.0)) : 0.0;
}

FVector UMindMage::GetMoon(const FMindSpell& Spell, int32 Index) const
{
	const double Turn = Spell.Age * OrbitTurn + UE_DOUBLE_TWO_PI * Index / Spell.Attack->Count;
	const double Radius = Spell.Attack->Radius * (1.0 - FMath::Cube(1.0 - FMath::Min(Spell.Age / OrbitOpen, 1.0)));
	return Hero().GetFeet() + FVector(FMath::Cos(Turn) * Radius, FMath::Sin(Turn) * Radius, 105.0 + 28.0 * FMath::Sin(Spell.Age * 3.1 + Index * 2.1));
}

double UMindMage::GetWaltzRadius(const FMindSpell& Spell)
{
	const double Share = Spell.Age < WaltzOut ? FMath::Sin(Spell.Age / WaltzOut * UE_DOUBLE_HALF_PI) : FMath::Cos(FMath::Min(1.0, (Spell.Age - WaltzOut) / WaltzBack) * UE_DOUBLE_HALF_PI);
	return Spell.Attack->Radius * Share;
}

// --- mira ---------------------------------------------------------------------------------------

FVector UMindMage::FindGround(const FVector& At) const
{
	FHitResult Floor;
	return GetWorld()->LineTraceSingleByObjectType(Floor, At + Up * 250.0, At - Up * 4000.0, Scenery) ? Floor.ImpactPoint : At;
}

FVector UMindMage::GetFlight(const FMindSpell& Spell, const FVector& From) const
{
	const UMindTarget* Target = Spell.Prey.Get();
	const FVector To = (Target && Target->bAlive ? Target->GetCenter() : Spell.Goal + Up * AimHeight) - From;
	return To.Size() < 120.0 ? Hero().GetActorForwardVector() : To.GetSafeNormal();
}

void UMindMage::Aim(const FMindAttack& Attack)
{
	const FVector Feet = Hero().GetFeet();
	const FVector Ahead = FRotator(0.0, Hero().View.Yaw, 0.0).Vector();
	const double Far = FMath::Max<double>(Attack.Reach, LeastReach);
	const FMindAim Sight = Hero().Combat().AimRay(Far + SightBeyond, MindData::Rules().Mage.AimAssist);
	UMindTarget* Target = Sight.Target;
	if (!Target)
	{
		double Best = LooseCos;
		for (UMindTarget* Other : UMindTargets::Alive(*GetWorld()))
		{
			const FVector To = MindMath::Flat(Other->GetFeet() - Feet);
			const double Cosine = FVector::DotProduct(To.GetSafeNormal(), Ahead);
			if (To.Size() <= Far + Other->Shape.Radius && Cosine > Best)
			{
				Best = Cosine;
				Target = Other;
			}
		}
	}
	const FVector At = Target ? Target->GetFeet() : Sight.bScenery ? Sight.Point : Feet + Ahead * FMath::Min(Far, OpenReach);
	Goal = FindGround(Feet + MindMath::Flat(At - Feet).GetClampedToMaxSize(Far));
	Prey = Target;
}

// --- lançamento ---------------------------------------------------------------------------------

TSharedRef<FMindSpell> UMindMage::Make(const FMindAttack& Attack)
{
	const TSharedRef<FMindSpell> Spell = MakeShared<FMindSpell>();
	Spell->Id = ++SpellCount;
	Spell->Attack = &Attack;
	Spell->Damage = Hero().GetWeapon().GetDamage(Attack);
	Spell->From = Spell->At = Spell->Before = Hero().GetFocusPoint();
	Spell->Feet = Hero().GetFeet();
	Spell->Direction = Hero().GetActorForwardVector();
	Spell->Goal = Goal;
	Spell->Prey = Prey;
	return Spell;
}

void UMindMage::Release(const FMindAttack& Attack)
{
	struct FRule
	{
		void (UMindMage::*Cast)(FMindSpell&) = nullptr;
		bool (UMindMage::*Advance)(FMindSpell&, double) = nullptr;
	};
	static const TMap<FName, FRule> Rules = {
		// cajado: lua
		{ TEXT("lua"), { &UMindMage::CastMoonBlade, &UMindMage::FlyMoonBlade } },
		{ TEXT("plenilunio"), { &UMindMage::StrikeGoal } },
		{ TEXT("minguante"), { &UMindMage::StrikeAround } },
		{ TEXT("colunas"), { nullptr, &UMindMage::RaiseColumns } },
		{ TEXT("orbita"), { nullptr, &UMindMage::TurnMoons } },
		{ TEXT("vitrais"), { nullptr, &UMindMage::RainGlass } },
		{ TEXT("eclipse"), { nullptr, &UMindMage::PullToSun } },
		// anel: sangue
		{ TEXT("agulhas"), { &UMindMage::CastNeedles } },
		{ TEXT("chicote"), { &UMindMage::StrikeAhead } },
		{ TEXT("espinhal"), { nullptr, &UMindMage::GrowThorns } },
		{ TEXT("rosa"), { &UMindMage::StrikeAround } },
		{ TEXT("empalar"), { nullptr, &UMindMage::Impale } },
		{ TEXT("valsa"), { nullptr, &UMindMage::TurnWaltz } },
		{ TEXT("correntes"), { &UMindMage::CastChains, &UMindMage::DrainChained } },
		{ TEXT("lanca"), { &UMindMage::CastLance, &UMindMage::FlyLance } },
		// manopla: tempestade
		{ TEXT("garra"), { &UMindMage::CastClaw } },
		{ TEXT("palma"), { &UMindMage::StrikeAhead } },
		{ TEXT("trovao"), { &UMindMage::StrikeAround } },
		{ TEXT("investida"), { &UMindMage::StrikeAhead } },
		{ TEXT("raio"), { &UMindMage::StrikeGoal } },
		{ TEXT("passo"), { &UMindMage::CastThunderStep, &UMindMage::BurstTrail } },
		{ TEXT("gaiola"), { &UMindMage::CastCage, &UMindMage::ShockCaged } },
		{ TEXT("abismo"), { nullptr, &UMindMage::CloseHand } },
	};
	const TSharedRef<FMindSpell> Spell = Make(Attack);
	const FRule& Rule = Rules.FindChecked(Attack.Spell);
	OnBeat.Broadcast(EMindSpellBeat::Cast, Attack, Spell->From, Spell->Goal);
	if (Rule.Advance)
	{
		Spell->Advance = Rule.Advance;
		Live.Add(Spell);
	}
	if (Rule.Cast)
	{
		(this->*Rule.Cast)(*Spell);
	}
}

void UMindMage::Advance(double Delta)
{
	const FMindMageRules& Rules = MindData::Rules().Mage;
	Steal = FMath::Min<double>(Rules.LifestealCap, Steal + Rules.LifestealCap * Delta);
	ArmWeight = MindMath::MoveToward(ArmWeight, bChanneling ? 1.0 : 0.0, Delta * (bChanneling ? 11.0 : 6.0));
	// sobre uma cópia: um acerto pode lançar outra magia ou encerrar a partida, que recolhe todas
	const TArray<TSharedRef<FMindSpell>> Now = Live;
	for (const TSharedRef<FMindSpell>& Spell : Now)
	{
		if (!Live.Contains(Spell))
		{
			continue;
		}
		Spell->Age += Delta;
		if ((this->*Spell->Advance)(*Spell, Delta))
		{
			Live.Remove(Spell);
		}
	}
}

void UMindMage::Halt()
{
	StopChannel();
	Live.Reset();
	Prey.Reset();
	Steal = MindData::Rules().Mage.LifestealCap;
}

void UMindMage::HandleHit(int32 Damage)
{
	if (Hero().GetWeapon().Id == MindFocus::Ring && !Hero().Combat().IsInSpecial())
	{
		const double Life = FMath::Min<double>(Damage * MindData::Rules().Mage.Lifesteal, Steal);
		Steal -= Life;
		Hero().Heal(Life);
	}
}

// --- o que as magias repetem --------------------------------------------------------------------

void UMindMage::Strike(const FMindSpell& Spell, UMindTarget& Target, const FVector& From, const FVector& Direction)
{
	const FMindAttack& Attack = *Spell.Attack;
	Hero().Combat().Apply(Target, { Spell.Damage, Attack.Kind, Attack.Lift, Target.GetHitPoint(From), Direction }, Attack.Id);
}

TArray<UMindTarget*> UMindMage::Burst(const FMindSpell& Spell, const FVector& At, double Radius, bool bOutward)
{
	const FMindAttack& Attack = *Spell.Attack;
	return Hero().Combat().Blast(At, Radius, { Spell.Damage, Attack.Kind, Attack.Lift }, Attack.Id, Spell.Struck, bOutward);
}

bool UMindMage::Fly(FMindSpell& Spell, double Speed, double Reach, double Delta)
{
	const double Step = FMath::Min(Speed * Delta, Reach - Spell.Gone);
	Spell.Gone += Step;
	Spell.Before = Spell.At;
	Spell.At += Spell.Direction * Step;
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByObjectType(Wall, Spell.Before - Spell.Direction * 30.0, Spell.At + Spell.Direction * 35.0, Scenery))
	{
		Spell.At = Spell.Before + Spell.Direction * FMath::Clamp(FVector::DotProduct(Wall.ImpactPoint - Spell.Before, Spell.Direction) - 5.0, 0.0, Step);
		return true;
	}
	return Spell.Gone >= Reach;
}

void UMindMage::Leap(const FMindAttack& Attack, TArray<UMindTarget*> Struck, int32 Count, int32 Damage)
{
	for (int32 Jump = 0; Jump < Count; ++Jump)
	{
		const UMindTarget& Last = *Struck.Last();
		UMindTarget* Next = nullptr;
		double Best = LeapReach;
		for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
		{
			const double Distance = FVector::Dist(Target->GetFeet(), Last.GetFeet()) - Target->Shape.Radius;
			if (Distance < Best && !Struck.Contains(Target))
			{
				Best = Distance;
				Next = Target;
			}
		}
		if (!Next)
		{
			return;
		}
		OnBeat.Broadcast(EMindSpellBeat::Leap, Attack, Last.GetCenter(), Next->GetCenter());
		Hero().Combat().Apply(*Next, { Damage, EMindHitKind::Tick, 0.0, Next->GetHitPoint(Last.GetCenter()), (Next->GetFeet() - Last.GetFeet()).GetSafeNormal() }, Attack.Id);
		Struck.Add(Next);
	}
}

void UMindMage::StrikeGoal(FMindSpell& Spell)
{
	Burst(Spell, Spell.Goal, Spell.Attack->Radius);
}

void UMindMage::StrikeAround(FMindSpell& Spell)
{
	Burst(Spell, Spell.Feet, Spell.Attack->Radius);
}

void UMindMage::StrikeAhead(FMindSpell& Spell)
{
	const FMindAttack& Attack = *Spell.Attack;
	Hero().Combat().Melee(Attack.Radius, Attack.ArcCos, { Spell.Damage, Attack.Kind, Attack.Lift }, Attack.Id);
}

// --- cajado: lua --------------------------------------------------------------------------------

/** Crescente de luar: atravessa os alvos, um acerto em cada. */
void UMindMage::CastMoonBlade(FMindSpell& Spell)
{
	const FVector Chest = Hero().GetChest();
	Spell.Direction = (GetFlight(Spell, Chest) * FVector(1.0, 1.0, 0.4)).GetSafeNormal();
	Spell.At = Spell.Before = Chest + Spell.Direction * 90.0;
}

bool UMindMage::FlyMoonBlade(FMindSpell& Spell, double Delta)
{
	const bool bOver = Fly(Spell, BladeSpeed, Spell.Attack->Reach, Delta);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		if (!Spell.Struck.Contains(Target) && FMath::PointDistToSegment(Target->GetCenter(), Spell.Before, Spell.At) <= Spell.Attack->Radius + Target->Shape.Radius)
		{
			Spell.Struck.Add(Target);
			Strike(Spell, *Target, Spell.At, Spell.Direction);
		}
	}
	return bOver;
}

/** Colunas de luz em fila, afastando-se: cada uma acerta quem as anteriores não acertaram. */
bool UMindMage::RaiseColumns(FMindSpell& Spell, double Delta)
{
	const double First = FMath::Clamp(FVector::Dist(Spell.Goal, Spell.Feet) - 240.0, 220.0, 600.0);
	while (Spell.Done < Spell.Attack->Count && Spell.Age >= Spell.Done * ColumnGap)
	{
		const FVector At = FindGround(Spell.Feet + Spell.Direction * (First + ColumnStep * Spell.Done));
		++Spell.Done;
		OnBeat.Broadcast(EMindSpellBeat::Fall, *Spell.Attack, Spell.From, At);
		Spell.Struck.Append(Burst(Spell, At, Spell.Attack->Radius));
	}
	return Spell.Done >= Spell.Attack->Count;
}

/** Luas que giram em volta do mago: ferem quem chega perto e seguram parte dos golpes. */
bool UMindMage::TurnMoons(FMindSpell& Spell, double Delta)
{
	for (auto& [Target, Left] : Spell.Rest)
	{
		Left -= Delta;
	}
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		double& Left = Spell.Rest.FindOrAdd(Target);
		for (int32 Index = 0; Left <= 0.0 && Index < Spell.Attack->Count; ++Index)
		{
			const FVector Moon = GetMoon(Spell, Index);
			if (FVector::Dist(Moon, Target->GetCenter()) < MoonReach + Target->Shape.Radius)
			{
				Left = Steps(OrbitRest);
				Strike(Spell, *Target, Moon, (Target->GetFeet() - Hero().GetFeet()).GetSafeNormal());
			}
		}
	}
	return Spell.Age > OrbitTime;
}

/** Chuva de cacos de vitral sobre uma área. */
bool UMindMage::RainGlass(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	for (FMindShard& Shard : Spell.Shards)
	{
		Shard.Left -= Delta;
	}
	while (Spell.Done < Attack.Count && Spell.Age >= GlassFrom + Spell.Done * GlassGap)
	{
		const double Turn = FMath::FRandRange(0.0, UE_DOUBLE_TWO_PI);
		const double Out = FMath::Sqrt(FMath::FRand()) * Attack.Radius * 0.85;
		FVector At = FindGround(Spell.Goal + FVector(FMath::Cos(Turn) * Out, FMath::Sin(Turn) * Out, 0.0));
		// metade dos cacos procura alguém dentro da área
		if (Spell.Done % 2 == 0)
		{
			for (const UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
			{
				if (FVector::Dist(Target->GetFeet(), Spell.Goal) < Attack.Radius + 60.0 && FMath::FRand() < GlassSeeks)
				{
					At = Target->GetFeet();
					break;
				}
			}
		}
		Spell.Shards.Add({ ++SpellCount, At, FMindShard::FallTime - (Spell.Age - GlassFrom - Spell.Done * GlassGap) });
		++Spell.Done;
	}
	for (int32 Index = Spell.Shards.Num() - 1; Index >= 0; --Index)
	{
		if (Spell.Shards[Index].Left <= 0.0)
		{
			const FVector At = Spell.Shards[Index].At;
			Spell.Shards.RemoveAt(Index);
			OnBeat.Broadcast(EMindSpellBeat::Fall, Attack, Spell.From, At);
			Burst(Spell, At, GlassReach);
		}
	}
	return Spell.Done >= Attack.Count && Spell.Shards.IsEmpty();
}

/** Sol negro: voa até o alvo, puxa tudo para dentro e desaba. */
bool UMindMage::PullToSun(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	const FVector Middle = Spell.Goal + Up * SunHeight;
	if (!Spell.bTurned)
	{
		Spell.At = FMath::VInterpConstantTo(Spell.At, Middle, Delta, SunSpeed);
		if (Spell.At.Equals(Middle, 5.0))
		{
			Spell.bTurned = true;
			Spell.At = Middle;
			Spell.Age = 0.0;
			OnBeat.Broadcast(EMindSpellBeat::Hold, Attack, Middle, Spell.Goal);
		}
		return Spell.Age > SunFlight;
	}
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		if (FlatDistance(*Target, Spell.Goal) < Attack.Radius + Target->Shape.Radius)
		{
			Target->Pull(Spell.Goal, SunPull, Delta);
		}
	}
	Spell.Wait -= Delta;
	if (Spell.Wait <= 0.0)
	{
		Spell.Wait += Steps(SunTick);
		Hero().Combat().Blast(Spell.Goal, Attack.Radius * 0.72, { FMath::RoundToInt32(Spell.Damage * SunTickShare), EMindHitKind::Tick, 0.0 }, Attack.Id, {}, false);
	}
	if (Spell.Age < SunTime)
	{
		return false;
	}
	OnBeat.Broadcast(EMindSpellBeat::Burst, Attack, Middle, Spell.Goal);
	Burst(Spell, Spell.Goal, Attack.Radius * 0.80);
	return true;
}

// --- anel: sangue -------------------------------------------------------------------------------

/** Leque de agulhas que perseguem de leve. */
void UMindMage::CastNeedles(FMindSpell& Spell)
{
	const FVector Direction = GetFlight(Spell, Spell.From);
	for (int32 Index = 0; Index < Spell.Attack->Count; ++Index)
	{
		const double Spread = (Index - (Spell.Attack->Count - 1) * 0.5) * NeedleSpread;
		AddNeedle(*Spell.Attack, Spell.From, FQuat(Up, Spread).RotateVector(Direction) + Up * 0.05 * FMath::Abs(Spread));
	}
}

void UMindMage::AddNeedle(const FMindAttack& Attack, const FVector& From, const FVector& Direction)
{
	const TSharedRef<FMindSpell> Spell = Make(Attack);
	Spell->At = Spell->Before = From;
	Spell->Direction = Direction.GetSafeNormal();
	Spell->Advance = &UMindMage::FlyNeedle;
	Live.Add(Spell);
}

bool UMindMage::FlyNeedle(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	if (const UMindTarget* Chased = Spell.Prey.Get(); Chased && Chased->bAlive)
	{
		Spell.Direction = MindMath::Approach(Spell.Direction, (Chased->GetCenter() - Spell.At).GetSafeNormal(), NeedleTurn, Delta).GetSafeNormal();
	}
	const bool bOver = Fly(Spell, NeedleSpeed, Attack.Reach + 300.0, Delta);
	// crava no primeiro do caminho
	UMindTarget* First = nullptr;
	double Best = UE_BIG_NUMBER;
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector Center = Target->GetCenter();
		const double Along = FVector::DotProduct(Center - Spell.Before, Spell.Direction);
		if (Along < Best && FMath::PointDistToSegment(Center, Spell.Before, Spell.At) <= Target->Shape.Radius + NeedleReach)
		{
			Best = Along;
			First = Target;
		}
	}
	if (!First)
	{
		return bOver;
	}
	Hero().Combat().Apply(*First, { Spell.Damage, Attack.Kind, First->Height > Airborne ? NeedleHold : Attack.Lift, First->GetHitPoint(Spell.Before), Spell.Direction }, Attack.Id);
	return true;
}

/** Uma fileira de espinhos rasga o chão à frente. */
bool UMindMage::GrowThorns(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	const double Front = FMath::Min(Spell.Age / ThornsRise, 1.0) * Attack.Reach;
	const FVector Side = FVector::CrossProduct(Up, Spell.Direction);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = MindMath::Flat(Target->GetFeet() - Spell.Feet);
		const double Along = FVector::DotProduct(To, Spell.Direction);
		if (!Spell.Struck.Contains(Target) && Along >= 40.0 && Along <= Front + 120.0 + Target->Shape.Radius && FMath::Abs(FVector::DotProduct(To, Side)) <= Attack.Radius + Target->Shape.Radius)
		{
			Spell.Struck.Add(Target);
			Strike(Spell, *Target, Target->GetFeet(), Up * 0.6 + Spell.Direction * 0.6);
		}
	}
	return Spell.Age > ThornsTime;
}

/** Espinhos sob o alvo: ferem um instante depois de brotar. */
bool UMindMage::Impale(FMindSpell& Spell, double Delta)
{
	if (Spell.Age < ImpaleDelay)
	{
		return false;
	}
	Burst(Spell, Spell.Goal, Spell.Attack->Radius);
	return true;
}

/** Roda de lâminas de sangue: abre e volta, dois acertos por alvo. */
bool UMindMage::TurnWaltz(FMindSpell& Spell, double Delta)
{
	if (!Spell.bTurned && Spell.Age >= WaltzOut)
	{
		Spell.bTurned = true;
		Spell.Struck.Reset();
	}
	const double Radius = GetWaltzRadius(Spell);
	const double Before = Spell.Gone;
	Spell.Gone = Radius;
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		// tudo o que a roda varreu no quadro conta
		const double Distance = FlatDistance(*Target, Hero().GetFeet());
		const double Reach = WaltzReach + Target->Shape.Radius;
		if (Spell.Struck.Contains(Target) || Distance < FMath::Min(Before, Radius) - Reach || Distance > FMath::Max(Before, Radius) + Reach)
		{
			continue;
		}
		Spell.Struck.Add(Target);
		Strike(Spell, *Target, Hero().GetChest(), (Target->GetFeet() - Hero().GetFeet()).GetSafeNormal() * (Spell.bTurned ? -0.6 : 1.0));
		Hero().Heal(WaltzHeal);
	}
	return Spell.Age > WaltzOut + WaltzBack;
}

/** Correntes brotam do chão, prendem e drenam: as mais próximas do ponto escolhido primeiro. */
void UMindMage::CastChains(FMindSpell& Spell)
{
	auto Near = UMindTargets::Alive(*GetWorld());
	const auto Distance = [&Spell](const UMindTarget* Target) { return FVector::Dist(Target->GetFeet(), Spell.Goal) - Target->Shape.Radius; };
	Near.RemoveAll([&](const UMindTarget* Target) { return Distance(Target) > Spell.Attack->Radius; });
	Algo::SortBy(Near, Distance);
	Near.SetNum(FMath::Min(Near.Num(), Spell.Attack->Count));
	for (UMindTarget* Target : Near)
	{
		Spell.Struck.Add(Target);
		Target->Bind(ChainHold);
	}
	Spell.Wait = 0.1;
}

bool UMindMage::DrainChained(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	// quem morre preso solta a corrente
	const auto Drop = [&Spell] { Spell.Struck.RemoveAll([](const TWeakObjectPtr<UMindTarget>& Target) { return !Target.IsValid() || !Target->bAlive; }); };
	Drop();
	Spell.Wait -= Delta;
	if (Spell.Wait <= 0.0)
	{
		Spell.Wait += ChainTick;
		for (const TWeakObjectPtr<UMindTarget>& Target : TArray(Spell.Struck))
		{
			Hero().Combat().Apply(*Target, { Spell.Damage, Attack.Kind, 0.0, Target->GetCenter(), Up * 0.2 }, Attack.Id);
		}
		Drop();
	}
	return Spell.Age > ChainTime;
}

/** Lança escarlate: fura a fila inteira e explode no fim. */
void UMindMage::CastLance(FMindSpell& Spell)
{
	Spell.Direction = (GetFlight(Spell, Spell.From) * FVector(1.0, 1.0, 0.5)).GetSafeNormal();
	Spell.At = Spell.Before = Spell.From + Spell.Direction * 80.0;
}

bool UMindMage::FlyLance(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	const bool bOver = Fly(Spell, LanceSpeed, Attack.Reach, Delta);
	const double Step = FVector::Dist(Spell.Before, Spell.At);
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = Target->GetCenter() - Spell.At;
		const double Along = FVector::DotProduct(To, Spell.Direction);
		const double Reach = LanceHalf + Target->Shape.Radius;
		if (!Spell.Struck.Contains(Target) && Along <= Reach && Along >= -Step - Reach && (To - Spell.Direction * Along).Size() <= LanceReach + Target->Shape.Radius)
		{
			Spell.Struck.Add(Target);
			Strike(Spell, *Target, Spell.At, Spell.Direction);
		}
	}
	if (!bOver)
	{
		return false;
	}
	const FVector Ground = FindGround(Spell.At);
	OnBeat.Broadcast(EMindSpellBeat::Burst, Attack, Spell.At, Ground);
	Hero().Combat().Blast(Ground, Attack.Radius, { FMath::RoundToInt32(Spell.Damage * 0.5), EMindHitKind::Heavy, 400.0 }, Attack.Id);
	return true;
}

// --- manopla: tempestade ------------------------------------------------------------------------

/** Garras de raio de perto; a descarga salta para mais um. */
void UMindMage::CastClaw(FMindSpell& Spell)
{
	const FMindAttack& Attack = *Spell.Attack;
	const TArray<UMindTarget*> Struck = Hero().Combat().Melee(Attack.Radius, Attack.ArcCos, { Spell.Damage, Attack.Kind, Attack.Lift }, Attack.Id);
	if (!Struck.IsEmpty())
	{
		Leap(Attack, Struck, 1, FMath::RoundToInt32(Spell.Damage * 0.5));
	}
}

/** Passo do Trovão: some e reaparece adiante; o caminho estoura logo depois. */
void UMindMage::CastThunderStep(FMindSpell& Spell)
{
	AMindHero& Owner = Hero();
	const FVector Wish = MindMath::Flat(Owner.Movement().WishDir);
	Spell.Direction = Owner.bControlEnabled && Owner.Movement().WantsToMove() ? Wish.GetSafeNormal() : FRotator(0.0, Owner.View.Yaw, 0.0).Vector();
	Spell.Goal = Owner.Movement().FindBlink(Spell.Direction, Spell.Attack->Reach);
	OnBeat.Broadcast(EMindSpellBeat::Step, *Spell.Attack, Spell.Feet, Spell.Goal);
	Owner.Invulnerable = FMath::Max(Owner.Invulnerable, StepShield);
	Owner.StandAt(Spell.Goal);
	Owner.Face(MindMath::YawOf(Spell.Direction));
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector Feet = Target->GetFeet();
		if (FVector::Dist2D(FMath::ClosestPointOnSegment(Feet, Spell.Feet, Spell.Goal), Feet) < Spell.Attack->Radius + Target->Shape.Radius)
		{
			Strike(Spell, *Target, Spell.Feet, Spell.Direction);
		}
	}
}

bool UMindMage::BurstTrail(FMindSpell& Spell, double Delta)
{
	if (Spell.Age < StepDelay)
	{
		return false;
	}
	const FVector Middle = FMath::Lerp(Spell.Feet, Spell.Goal, 0.5);
	for (int32 Index = 0; Index < StepBursts; ++Index)
	{
		const FVector At = FMath::Lerp(Spell.Feet, Spell.Goal, (Index + 0.5) / StepBursts);
		OnBeat.Broadcast(EMindSpellBeat::Fall, *Spell.Attack, Middle, At);
		Spell.Struck.Append(Hero().Combat().Blast(At, StepBurst, { FMath::RoundToInt32(Spell.Damage * 0.65), EMindHitKind::Heavy, 320.0 }, Spell.Attack->Id, Spell.Struck));
	}
	return true;
}

/** Gaiola: uma cúpula de raios em volta do ponto onde foi armada. */
void UMindMage::CastCage(FMindSpell& Spell)
{
	Spell.Goal = FindGround(Spell.Feet);
	Spell.Wait = 0.05;
}

bool UMindMage::ShockCaged(FMindSpell& Spell, double Delta)
{
	Spell.Wait -= Delta;
	if (Spell.Wait <= 0.0)
	{
		Spell.Wait += Steps(CageTick);
		const FVector Top = Spell.Goal + Up * Spell.Attack->Radius;
		OnBeat.Broadcast(EMindSpellBeat::Fall, *Spell.Attack, Top, Spell.Goal);
		for (const UMindTarget* Target : Burst(Spell, Spell.Goal, Spell.Attack->Radius, false))
		{
			OnBeat.Broadcast(EMindSpellBeat::Leap, *Spell.Attack, Top, Target->GetCenter());
		}
	}
	return Spell.Age > CageTime;
}

/** Mão do Abismo: brota sob o alvo, junta os inimigos e se fecha. */
bool UMindMage::CloseHand(FMindSpell& Spell, double Delta)
{
	const FMindAttack& Attack = *Spell.Attack;
	if (Spell.Age < HandCrush)
	{
		for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
		{
			if (FlatDistance(*Target, Spell.Goal) < Attack.Radius + Target->Shape.Radius + 60.0)
			{
				Target->Pull(Spell.Goal, HandPull, Delta);
			}
		}
		return false;
	}
	if (!Spell.bTurned)
	{
		Spell.bTurned = true;
		OnBeat.Broadcast(EMindSpellBeat::Burst, Attack, Spell.Goal, Spell.Goal);
		Burst(Spell, Spell.Goal, Attack.Radius);
	}
	return Spell.Age > HandTime;
}

// --- canalizar ----------------------------------------------------------------------------------

void UMindMage::AdvanceChannel(double Delta)
{
	AMindHero& Owner = Hero();
	UMindCombat& Combat = Owner.Combat();
	const TOptional<FMindAttack>& Channel = Owner.GetWeapon().Channel;
	if (!Channel.IsSet() || !Combat.bTrigger || !Owner.bControlEnabled || Owner.IsStunned() || Combat.IsBusy() || Owner.Movement().IsDashing() || Owner.Movement().IsLatched())
	{
		StopChannel();
		return;
	}
	const FMindAttack& Attack = Channel.GetValue();
	Combat.DrawWeapon(true);
	if (!bChanneling)
	{
		bChanneling = true;
		HoldTime = 0.0;
		PulseWait = FirstPulse;
		OnBeat.Broadcast(EMindSpellBeat::Cast, Attack, Owner.GetFocusPoint(), Owner.GetChest());
	}
	HoldTime += Delta;
	Owner.Face(Owner.View.Yaw);
	const FMindAim Sight = Combat.AimRay(Attack.Reach + SightBeyond, MindData::Rules().Mage.AimAssist);
	AimPoint = FVector::Dist(Sight.Origin, Sight.Point) > MinAim ? Sight.Point : Sight.Origin + Sight.Direction * NearAim;
	Prey = Attack.Spell == MoonRayId || Attack.Spell == NeedleId ? Sight.Target : FindArcPrey(Attack, Sight.Target);
	PulseWait -= Delta;
	while (bChanneling && PulseWait <= 0.0)
	{
		PulseWait += Steps(Attack.Duration);
		Pulse(Attack);
	}
}

void UMindMage::StopChannel()
{
	bChanneling = false;
}

void UMindMage::Pulse(const FMindAttack& Attack)
{
	const FVector Focus = Hero().GetFocusPoint();
	OnBeat.Broadcast(EMindSpellBeat::Pulse, Attack, Focus, AimPoint);
	if (Attack.Spell == MoonRayId)
	{
		PulseMoonRay(Attack);
	}
	else if (Attack.Spell == NeedleId)
	{
		AddNeedle(Attack, Focus, AimPoint - Focus);
	}
	else
	{
		PulseArc(Attack);
	}
}

/** O raio de luar atravessa todos na linha; cada alvo seguinte recebe menos. */
void UMindMage::PulseMoonRay(const FMindAttack& Attack)
{
	const FVector From = Hero().GetChest();
	const FVector Direction = (AimPoint - From).GetSafeNormal();
	const double Far = Prey.IsValid() ? Attack.Reach : FMath::Min<double>(FVector::Dist(From, AimPoint) + 60.0, Attack.Reach);
	auto Line = UMindTargets::Alive(*GetWorld());
	const auto Along = [&](const UMindTarget* Target) { return FVector::DotProduct(Target->GetCenter() - From, Direction); };
	Line.RemoveAll([&](const UMindTarget* Target)
	{
		const double Distance = Along(Target);
		return Distance < 0.0 || Distance > Far || (Target->GetCenter() - From - Direction * Distance).Size() > Attack.Radius + Target->Shape.Radius;
	});
	Algo::SortBy(Line, Along);
	double Share = 1.0;
	for (UMindTarget* Target : Line)
	{
		if (Share < RayLeast)
		{
			break;
		}
		Hero().Combat().Apply(*Target, { FMath::Max(1, FMath::RoundToInt32(Hero().GetWeapon().GetDamage(Attack) * Share)), Attack.Kind, Target->Height > Airborne ? RayHold : 0.0, Target->GetSurfacePoint(From, Direction), Direction }, Attack.Id);
		Share *= RayShare;
	}
}

UMindTarget* UMindMage::FindArcPrey(const FMindAttack& Attack, UMindTarget* Aimed) const
{
	const FVector Feet = Hero().GetFeet();
	if (Aimed && FVector::Dist(Aimed->GetFeet(), Feet) < Attack.Reach)
	{
		return Aimed;
	}
	UMindTarget* Best = nullptr;
	double BestScore = -UE_BIG_NUMBER;
	for (UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
	{
		const FVector To = MindMath::Flat(Target->GetFeet() - Feet);
		const double Cosine = FVector::DotProduct(To.GetSafeNormal(), Hero().GetActorForwardVector());
		// cada metro de distância vale 0,05 de alinhamento
		const double Score = Cosine - To.Size() * 0.0005;
		if (To.Size() <= Attack.Reach + Target->Shape.Radius && Cosine >= ArcCos && Score > BestScore)
		{
			BestScore = Score;
			Best = Target;
		}
	}
	return Best;
}

/** O arco elétrico pega um alvo e salta para os vizinhos dele. */
void UMindMage::PulseArc(const FMindAttack& Attack)
{
	if (UMindTarget* Target = Prey.Get())
	{
		const int32 Damage = Hero().GetWeapon().GetDamage(Attack);
		Hero().Combat().Apply(*Target, { Damage, Attack.Kind, Target->Height > Airborne ? ArcHold : 0.0, Target->GetHitPoint(Hero().GetChest()), Hero().GetActorForwardVector() }, Attack.Id);
		Leap(Attack, { Target }, Attack.Count, FMath::RoundToInt32(Damage * 0.6));
	}
}
