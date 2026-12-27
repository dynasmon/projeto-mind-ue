#include "Enemies/MindHexes.h"

#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "Player/MindHero.h"

namespace
{
	/** Persegue de leve no começo; depois segue reto. */
	constexpr double HomingTime = 1.1;
	constexpr double HomingRate = 1.9;
	constexpr double OrbReach = 75.0;
	/** De onde o orbe sai: à frente do xamã e pouco acima da cabeça dele. */
	constexpr double HandAhead = 70.0;
	constexpr double HandHeight = 1.02;

	/** A praga mira onde o jogador estará daqui a este tempo. */
	constexpr double PlagueLead = 0.35;
	constexpr double PlagueSlack = 20.0;
	constexpr double PlagueHeight = 220.0;
	constexpr double PlaguePush = 400.0;

	constexpr double RingStart = 100.0;
	constexpr double RingSpeed = 1300.0;
	constexpr double RingInside = 50.0;
	constexpr double RingOutside = 30.0;
	/** Pés acima disto: o anel passa por baixo. */
	constexpr double RingHeight = 45.0;
	constexpr double RingPush = 450.0;

	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
}

void UMindHexes::Throw(AMindEnemy& From, const FMindEnemyAttack& Attack, double Damage)
{
	const FMindHexRules& Rules = MindData::Rules().Hexes;
	Hero = From.GetHero();
	if (Attack.Projectile == EMindProjectile::Plague)
	{
		const FVector Ahead = Hero->GetFeet() + MindMath::Flat(Hero->GetVelocity()) * PlagueLead;
		FHitResult Floor;
		const bool bFound = GetWorld()->LineTraceSingleByObjectType(Floor, Ahead + FVector(0.0, 0.0, 100.0), Ahead - FVector(0.0, 0.0, 1500.0), Scenery);
		Plagues.Add({ ++Count, bFound ? Floor.ImpactPoint : Ahead, Attack.Area, Rules.PlagueDelay, Damage, &From });
		OnCast.Broadcast(From.GetTarget().GetCenter());
		return;
	}
	const FVector Hand = From.GetFeet() + From.GetActorForwardVector() * HandAhead + FVector(0.0, 0.0, From.GetData().Tall * HandHeight);
	Orbs.Add({ ++Count, Hand, (Hero->GetChest() - Hand).GetSafeNormal() * Rules.OrbSpeed, Rules.OrbLife, Damage, Attack.Push, &From });
	OnCast.Broadcast(Hand);
}

void UMindHexes::Shake(AMindEnemy& From, const FVector& At, double Damage)
{
	Hero = From.GetHero();
	Rings.Add({ At, RingStart, Damage, false, &From });
	OnShaken.Broadcast(At);
}

int32 UMindHexes::Cut(const FVector& Center, double Reach)
{
	int32 Fallen = 0;
	for (int32 Index = Orbs.Num() - 1; Index >= 0; --Index)
	{
		if (FVector::Dist(Orbs[Index].At, Center) < Reach)
		{
			Burst(Index, false);
			++Fallen;
		}
	}
	return Fallen;
}

void UMindHexes::Clear()
{
	Orbs.Reset();
	Plagues.Reset();
	Rings.Reset();
}

void UMindHexes::Burst(int32 Index, bool bLanded)
{
	const FVector At = Orbs[Index].At;
	Orbs.RemoveAt(Index);
	OnBurst.Broadcast(At, bLanded);
}

void UMindHexes::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Delta = DeltaTime * UMindStage::Get(*GetWorld()).EnemyTime;
	if (Delta <= 0.0 || !Hero.IsValid())
	{
		return;
	}
	AdvanceOrbs(Delta);
	AdvancePlagues(Delta);
	AdvanceRings(Delta);
}

// um golpe pode acabar com a partida no meio da lista: depois de cada um, o índice é conferido de novo

void UMindHexes::AdvanceOrbs(double Delta)
{
	const FMindHexRules& Rules = MindData::Rules().Hexes;
	for (int32 Index = Orbs.Num() - 1; Index >= 0; --Index)
	{
		FMindHexOrb& Orb = Orbs[Index];
		Orb.Left -= Delta;
		const FVector Chest = Hero->GetChest();
		if (Orb.Left > Rules.OrbLife - HomingTime)
		{
			Orb.Velocity = MindMath::Approach(Orb.Velocity, (Chest - Orb.At).GetSafeNormal() * Rules.OrbSpeed, HomingRate, Delta).GetSafeNormal() * Rules.OrbSpeed;
		}
		const FVector Next = Orb.At + Orb.Velocity * Delta;
		if (FMath::PointDistToSegment(Chest, Orb.At, Next) < OrbReach)
		{
			const bool bLanded = Hero->TakeHit(Orb.Damage, EMindHitKind::Normal, Orb.At - Orb.Velocity * 0.1, Orb.Push, Orb.From.Get());
			if (!Orbs.IsValidIndex(Index))
			{
				return;
			}
			if (bLanded || !Hero->IsDodging())
			{
				Burst(Index, bLanded);
				continue;
			}
			// atravessou a esquiva
			Orbs[Index].At = Next;
			continue;
		}
		FHitResult Wall;
		if (Orb.Left <= 0.0 || GetWorld()->LineTraceSingleByObjectType(Wall, Orb.At, Next, Scenery))
		{
			Burst(Index, false);
			continue;
		}
		Orb.At = Next;
	}
}

void UMindHexes::AdvancePlagues(double Delta)
{
	for (int32 Index = Plagues.Num() - 1; Index >= 0; --Index)
	{
		if ((Plagues[Index].Left -= Delta) > 0.0)
		{
			continue;
		}
		const FMindPlague Plague = Plagues[Index];
		Plagues.RemoveAt(Index);
		OnErupted.Broadcast(Plague.At, Plague.Radius);
		const FVector Offset = Hero->GetFeet() - Plague.At;
		if (Offset.Size2D() < Plague.Radius + PlagueSlack && FMath::Abs(Offset.Z) < PlagueHeight)
		{
			Hero->TakeHit(Plague.Damage, EMindHitKind::Heavy, Plague.At, PlaguePush, Plague.From.Get());
		}
		if (Index > Plagues.Num())
		{
			return;
		}
	}
}

void UMindHexes::AdvanceRings(double Delta)
{
	for (int32 Index = Rings.Num() - 1; Index >= 0; --Index)
	{
		FMindGroundRing& Ring = Rings[Index];
		const double Before = Ring.Radius;
		Ring.Radius += RingSpeed * Delta;
		const FVector Offset = Hero->GetFeet() - Ring.At;
		const double Distance = Offset.Size2D();
		const bool bOver = Ring.Radius > RingReach;
		if (!Ring.bStruck && Distance > Before - RingInside && Distance < Ring.Radius + RingOutside && Offset.Z < RingHeight)
		{
			Ring.bStruck = true;
			Hero->TakeHit(Ring.Damage, EMindHitKind::Normal, Ring.At, RingPush, Ring.From.Get());
			if (!Rings.IsValidIndex(Index))
			{
				return;
			}
		}
		if (bOver)
		{
			Rings.RemoveAt(Index);
		}
	}
}

TStatId UMindHexes::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindHexes, STATGROUP_Tickables);
}
