#include "Horde/MindSkirmish.h"

#include "Components/CapsuleComponent.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Player/MindHero.h"

namespace
{
	/** Pausa entre um grupo e o próximo. */
	constexpr double BreathTime = 4.0;
	const FName Raider = TEXT("goblin_ladino");
}

/** A dificuldade em que o jogo começa. */
const FMindDifficulty& UMindSkirmish::GetRank() const
{
	return MindData::Rules().Horde.Ranks[1];
}

bool UMindSkirmish::TakeTurn(bool bRanged)
{
	const FMindAttackQueue& Queue = GetRank().Queue;
	if (Turns[bRanged] >= (bRanged ? Queue.Ranged : Queue.Melee))
	{
		return false;
	}
	++Turns[bRanged];
	return true;
}

void UMindSkirmish::GiveTurn(bool bRanged)
{
	Turns[bRanged] = FMath::Max(0, Turns[bRanged] - 1);
}

AMindHero* UMindSkirmish::GetHero() const
{
	const TActorIterator<AMindHero> First(GetWorld());
	return First ? *First : nullptr;
}

AMindEnemy* UMindSkirmish::Make(const UMindEnemyData& Data, const FVector& Feet)
{
	const FTransform Place(FVector(Feet.X, Feet.Y, Feet.Z + Data.Tall / 2.0));
	AMindEnemy* Enemy = GetWorld()->SpawnActorDeferred<AMindEnemy>(AMindEnemy::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Enemy->Setup(Data);
	Enemy->FinishSpawning(Place);
	Enemy->OnDied.AddLambda([this](AMindEnemy& Fallen) { Living.RemoveSingleSwap(&Fallen); });
	Enemy->OnVanished.AddLambda([this](AMindEnemy& Gone) { Resting.AddUnique(&Gone); });
	OnJoined.Broadcast(*Enemy);
	return Enemy;
}

void UMindSkirmish::Prepare()
{
	while (Resting.Num() < GroupSize)
	{
		Resting.Add(Make(MindData::Enemy(Raider), GetHero()->GetFeet()));
	}
}

void UMindSkirmish::Parade(const FVector& Middle, double Yaw)
{
	const FVector Side = FRotator(0.0, Yaw + 90.0, 0.0).Vector();
	for (int32 Index = 0; Index < Resting.Num(); ++Index)
	{
		AMindEnemy& Enemy = *Resting[Index];
		const FVector Feet = Middle + Side * (Index - (Resting.Num() - 1) / 2.0) * 110.0;
		Enemy.SetActorLocationAndRotation(Feet + Enemy.GetActorLocation() - Enemy.GetFeet(), FRotator(0.0, Yaw + 180.0, 0.0), false, nullptr, ETeleportType::ResetPhysics);
		Enemy.SetActorHiddenInGame(false);
	}
}

void UMindSkirmish::EndParade()
{
	for (AMindEnemy* Enemy : Resting)
	{
		Enemy->SetActorHiddenInGame(true);
	}
}

AMindEnemy* UMindSkirmish::Spawn(FName Id, const FVector& Feet, const FVector& Direction)
{
	const UMindEnemyData& Data = MindData::Enemy(Id);
	AMindEnemy* Enemy = nullptr;
	for (int32 Index = 0; Index < Resting.Num() && !Enemy; ++Index)
	{
		if (&Resting[Index]->GetData() == &Data)
		{
			Enemy = Resting[Index];
			Resting.RemoveAtSwap(Index);
		}
	}
	if (!Enemy)
	{
		Enemy = Make(Data, Feet);
	}
	Living.Add(Enemy);
	Enemy->Appear(Feet, Direction, GetRank());
	return Enemy;
}

void UMindSkirmish::Toggle(int32 Count)
{
	if (bActive)
	{
		Dismiss();
		return;
	}
	GroupSize = Count;
	bActive = true;
	OnToggled.Broadcast(true);
	CallGroup();
}

void UMindSkirmish::Dismiss()
{
	if (bActive)
	{
		bActive = false;
		OnToggled.Broadcast(false);
	}
	Breath = 0.0;
	for (AMindEnemy* Enemy : TArray<TObjectPtr<AMindEnemy>>(Living))
	{
		Enemy->Dismiss();
	}
	Living.Reset();
	Turns[0] = Turns[1] = 0;
}

bool UMindSkirmish::IsPlaceGood(const FVector& Wanted, FVector& Feet) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Found;
	if (!Navigation || !Navigation->ProjectPointToNavigation(Wanted, Found, FVector(150.0, 150.0, 200.0)))
	{
		return false;
	}
	const FVector Eyes(0.0, 0.0, 120.0);
	FHitResult Hit;
	Feet = Found.Location;
	return !GetWorld()->LineTraceSingleByObjectType(Hit, GetHero()->GetFeet() + Eyes, Feet + Eyes, FCollisionObjectQueryParams(ECC_WorldStatic));
}

bool UMindSkirmish::FindPlace(double Yaw, double Distance, FVector& Feet) const
{
	// abre o leque para os dois lados e vai chegando mais perto
	for (int32 Try = 0; Try < 24; ++Try)
	{
		const double Turn = (Try % 2 ? 1.0 : -1.0) * 15.0 * ((Try + 1) / 2);
		const FVector Way = FRotator(0.0, Yaw + Turn, 0.0).Vector();
		if (IsPlaceGood(GetHero()->GetFeet() + Way * FMath::Max(400.0, Distance - 25.0 * Try), Feet))
		{
			return true;
		}
	}
	return false;
}

void UMindSkirmish::CallGroup()
{
	Breath = BreathTime;
	const AMindHero* Hero = GetHero();
	for (int32 Index = 0; Hero && Index < GroupSize; ++Index)
	{
		const double Fan = (Index - (GroupSize - 1) / 2.0) * 26.0;
		FVector Feet;
		if (FindPlace(Hero->View.Yaw + Fan, 900.0, Feet))
		{
			Spawn(Raider, Feet, MindMath::Flat(Hero->GetFeet() - Feet).GetSafeNormal());
		}
	}
}

void UMindSkirmish::Rescue(AMindEnemy& Lost)
{
	FVector Feet;
	if (FindPlace(GetHero()->View.Yaw, 900.0, Feet))
	{
		Lost.Appear(Feet, MindMath::Flat(GetHero()->GetFeet() - Feet).GetSafeNormal(), GetRank());
	}
	else
	{
		Living.RemoveSingleSwap(&Lost);
		Lost.Dismiss();
	}
}

void UMindSkirmish::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AMindHero* Hero = GetHero();
	if (!bActive || !Living.IsEmpty() || !Hero || !Hero->IsAlive())
	{
		return;
	}
	Breath -= DeltaTime;
	if (Breath <= 0.0)
	{
		CallGroup();
	}
}

TStatId UMindSkirmish::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindSkirmish, STATGROUP_Tickables);
}
