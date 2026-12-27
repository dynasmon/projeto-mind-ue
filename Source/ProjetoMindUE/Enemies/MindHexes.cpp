#include "Enemies/MindHexes.h"

#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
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
}

void UMindHexes::ThrowOrb(AMindEnemy& From, AMindHero& At, const FVector& Hand, double Damage, double Push)
{
	const FMindHexRules& Rules = MindData::Rules().Hexes;
	Hero = &At;
	Orbs.Add({ ++Count, Hand, (At.GetChest() - Hand).GetSafeNormal() * Rules.OrbSpeed, Rules.OrbLife, Damage, Push, &From });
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
		if (Orb.Left <= 0.0 || GetWorld()->LineTraceSingleByObjectType(Wall, Orb.At, Next, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			Burst(Index, false);
			continue;
		}
		Orb.At = Next;
	}
}

TStatId UMindHexes::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindHexes, STATGROUP_Tickables);
}
