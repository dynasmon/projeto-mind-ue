#include "Horde/MindHorde.h"

#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindHexes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Horde/MindPortal.h"
#include "Player/MindHero.h"

namespace
{
	const FName Rogue = TEXT("goblin_ladino");
	const FName Lancer = TEXT("goblin_lanceiro");
	const FName Shaman = TEXT("goblin_xama");
	const FName Brute = TEXT("ork_bruto");
	const FName Berserker = TEXT("ork_berserker");
	const FName Warlord = TEXT("ork_chefe");

	/** Do começo da onda até o primeiro sair: o tempo de o portão se abrir vem depois. */
	constexpr double FirstSpawn = 0.9;
	/** Sem portão pronto, tenta de novo daqui a pouco. */
	constexpr double RetrySpawn = 0.2;
	/** Entre um e outro, conforme o porte. */
	constexpr double LightGap = 0.55;
	constexpr double HeavyGap = 1.15;
	constexpr int32 LightCost = 2;
	constexpr double DoorSide = 55.0;
	constexpr double DoorAhead = 10.0;
	constexpr double RescueAhead = 150.0;
	/** A partir desta onda, um a mais ataca de perto ao mesmo tempo. */
	constexpr int32 CrowdedWave = 4;
	/** Quantos o rugido pode pôr na fila acima do limite de vivos. */
	constexpr int32 SummonSlack = 4;

	// --- essência ---
	constexpr double EssenceReach = 55.0;
	constexpr double EssenceLife = 4.0;

	/** Corpos prontos antes da primeira luta. */
	int32 ReadyBodies(FName Id) { return Id == Warlord ? 1 : 2; }
}

AMindHero* UMindHorde::GetHero() const
{
	const TActorIterator<AMindHero> First(GetWorld());
	return First ? *First : nullptr;
}

const FMindDifficulty& UMindHorde::GetRank() const
{
	return MindData::Rules().Horde.Ranks[Level];
}

// --- partida ------------------------------------------------------------------------------------

void UMindHorde::Start(int32 InLevel, int32 Seed)
{
	Stop();
	const FMindHordeRules& Rules = MindData::Rules().Horde;
	Level = FMath::Clamp(InLevel, 0, Rules.Ranks.Num() - 1);
	Wave = Cleared = 0;
	Random.Initialize(Seed != 0 ? Seed : FMath::Rand());
	RaiseGates();
	for (AMindPortal* Gate : Gates)
	{
		Gate->SetColor(GetRank().Color);
	}
	if (!bWatchesHero)
	{
		bWatchesHero = true;
		GetHero()->OnDied.AddUObject(this, &UMindHorde::HandleHeroDied);
	}
	Next = Compose(1, Level, Random);
	Phase = EMindPhase::Breath;
	Wait = Rules.FirstBreath;
}

void UMindHorde::Stop()
{
	Phase = EMindPhase::Off;
	Queue.Reset();
	Next.Reset();
	Boss = nullptr;
	for (AMindEnemy* Body : Bodies)
	{
		if (Body->GetState() != EMindEnemyState::Off)
		{
			Body->Dismiss();
		}
	}
	Living.Reset();
	Essences.Reset();
	GetWorld()->GetSubsystem<UMindHexes>()->Clear();
	Turns[0] = Turns[1] = 0;
	CloseGates(true);
}

void UMindHorde::HandleHeroDied()
{
	if (!IsActive())
	{
		return;
	}
	Phase = EMindPhase::Over;
	Queue.Reset();
	CloseGates(false);
	OnDefeat.Broadcast();
}

void UMindHorde::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double EnemyTime = UMindStage::Get(*GetWorld()).EnemyTime;
	for (AMindEnemy* Body : Bodies)
	{
		// corpo, passos e animação param juntos
		Body->CustomTimeDilation = EnemyTime;
	}
	AdvanceEssences(DeltaTime);
	if (Phase == EMindPhase::Breath)
	{
		MakeAhead();
		Wait -= DeltaTime;
		if (Wait <= 0.0)
		{
			BeginWave();
		}
	}
	else if (Phase == EMindPhase::Fight)
	{
		SpawnClock -= DeltaTime * EnemyTime;
		if (SpawnClock <= 0.0 && !Queue.IsEmpty() && Living.Num() < GetRank().Alive)
		{
			SpawnNext();
		}
		if (Queue.IsEmpty() && Living.IsEmpty())
		{
			FinishWave();
		}
	}
}

void UMindHorde::BeginWave()
{
	++Wave;
	Phase = EMindPhase::Fight;
	Queue = MoveTemp(Next);
	SpawnClock = FirstSpawn;
	OpenGates();
	OnWaveStarted.Broadcast(Wave, GetRank().Waves);
}

void UMindHorde::FinishWave()
{
	const FMindDifficulty& Rank = GetRank();
	AMindHero& Hero = *GetHero();
	CloseGates(false);
	Cleared = Wave;
	OnWaveCleared.Broadcast(Wave, Rank.Waves);
	Hero.Heal(Hero.GetMaxHp() * Rank.Heal);
	if (Wave >= Rank.Waves)
	{
		Phase = EMindPhase::Over;
		// um feitiço ainda no ar não tira a vitória de quem já venceu
		Hero.Invulnerable = UE_BIG_NUMBER;
		OnVictory.Broadcast();
		return;
	}
	Next = Compose(Wave + 1, Level, Random);
	Phase = EMindPhase::Breath;
	Wait = MindData::Rules().Horde.Breath;
}

// --- composição ---------------------------------------------------------------------------------

TArray<FName> UMindHorde::Compose(int32 Wave, int32 Level, FRandomStream& Random)
{
	struct FChoice
	{
		FName Id;
		double Cost;
		/** Onda de estreia. */
		int32 From;
		double Weight;
	};
	const FChoice Menu[] = {
		{ Rogue, 1.0, 1, 3.0 },
		{ Lancer, 1.5, Level >= 2 ? 1 : 2, 2.2 },
		{ Brute, 4.0, Level >= 1 ? 2 : 3, 1.5 },
		{ Shaman, 2.0, Level >= 2 ? 2 : 3, 1.3 },
		{ Berserker, 4.0, Level >= 2 ? 3 : 4, 1.2 },
	};
	const FMindDifficulty& Rank = MindData::Rules().Horde.Ranks[Level];
	const bool bLast = Wave >= Rank.Waves;
	double Budget = (5.5 + 3.6 * (Wave - 1)) * Rank.Count * (bLast ? 0.62 : 1.0);
	TArray<FName> Result;
	if (bLast && Level >= 3)
	{
		// guarda de honra do chefe
		Result = { Berserker, Berserker };
	}
	// cada classe nova aparece com certeza na onda em que estreia
	for (const FChoice& Choice : Menu)
	{
		if (Choice.From == Wave && Budget >= Choice.Cost)
		{
			Result.Add(Choice.Id);
			Budget -= Choice.Cost;
		}
	}
	while (Budget >= 1.0)
	{
		const FChoice* Pick = &Menu[0];
		double Total = 0.0;
		for (const FChoice& Choice : Menu)
		{
			if (Choice.From <= Wave && Choice.Cost <= Budget)
			{
				Total += Choice.Weight;
				Pick = Random.FRand() * Total <= Choice.Weight ? &Choice : Pick;
			}
		}
		Result.Add(Pick->Id);
		Budget -= Pick->Cost;
	}
	// embaralha: os pesados não saem todos juntos
	for (int32 Index = Result.Num() - 1; Index > 0; --Index)
	{
		Result.Swap(Index, Random.RandRange(0, Index));
	}
	if (bLast)
	{
		Result.Insert(Warlord, FMath::Min(2, Result.Num()));
	}
	return Result;
}

// --- portões ------------------------------------------------------------------------------------

void UMindHorde::RaiseGates()
{
	if (!Gates.IsEmpty())
	{
		return;
	}
	for (const FMindGate& Place : MindData::Rules().Horde.Gates)
	{
		AMindPortal* Gate = GetWorld()->SpawnActor<AMindPortal>(Place.Position, Place.Facing.Rotation());
		Gates.Add(Gate);
		OnRaised.Broadcast(*Gate);
	}
}

/** Quantos portões abrem cresce com a onda: a pressão vem de mais lados. */
void UMindHorde::OpenGates()
{
	const int32 Count = FMath::Clamp(1 + Wave / 2 + (Level >= 2 ? 1 : 0), 1, Gates.Num());
	GateIndex = Random.RandRange(0, Gates.Num() - 1);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// dois portões: um de frente para o outro
		Gates[(GateIndex + Index * (Count == 2 ? 2 : 1)) % Gates.Num()]->Open();
	}
}

void UMindHorde::CloseGates(bool bNow)
{
	for (AMindPortal* Gate : Gates)
	{
		Gate->Close(bNow);
	}
}

void UMindHorde::SpawnNext()
{
	const TArray<TObjectPtr<AMindPortal>> Ready = Gates.FilterByPredicate([](const AMindPortal* Gate) { return Gate->IsReady(); });
	if (Ready.IsEmpty())
	{
		SpawnClock = RetrySpawn;
		return;
	}
	const FName Id = Queue[0];
	Queue.RemoveAt(0);
	AMindPortal& Gate = *Ready[++GateIndex % Ready.Num()];
	const FVector Ahead = Gate.GetActorForwardVector();
	const FVector Feet = Gate.GetActorLocation() + Gate.GetActorRightVector() * Random.FRandRange(-DoorSide, DoorSide) + Ahead * DoorAhead;
	AMindEnemy& Enemy = Spawn(Id, Feet, Ahead);
	Gate.Cross(Enemy.GetData().Tall);
	SpawnClock += (Enemy.GetData().Cost <= LightCost ? LightGap : HeavyGap) / FMath::Clamp(static_cast<double>(GetRank().Count), 0.8, 1.8);
	if (Id == Warlord)
	{
		Boss = &Enemy;
		OnBossArrived.Broadcast(Enemy);
	}
}

// --- em campo -----------------------------------------------------------------------------------

AMindEnemy& UMindHorde::Make(const UMindEnemyData& Data)
{
	const FTransform Place(GetHero()->GetFeet() + FVector(0.0, 0.0, Data.Tall / 2.0));
	AMindEnemy& Enemy = *GetWorld()->SpawnActorDeferred<AMindEnemy>(AMindEnemy::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Enemy.Setup(Data);
	Enemy.FinishSpawning(Place);
	Enemy.OnDied.AddUObject(this, &UMindHorde::HandleDied);
	Bodies.Add(&Enemy);
	OnJoined.Broadcast(Enemy);
	return Enemy;
}

void UMindHorde::MakeAhead()
{
	TMap<FName, int32> Wanted;
	for (const FName Id : Next)
	{
		++Wanted.FindOrAdd(Id);
	}
	for (const auto& [Id, Count] : Wanted)
	{
		const UMindEnemyData& Data = MindData::Enemy(Id);
		int32 Ready = 0;
		for (const AMindEnemy* Body : Bodies)
		{
			Ready += &Body->GetData() == &Data;
		}
		if (Ready < FMath::Min(Count, GetRank().Alive))
		{
			Make(Data);
			return;
		}
	}
}

AMindEnemy& UMindHorde::Spawn(FName Id, const FVector& Feet, const FVector& Direction)
{
	const UMindEnemyData& Data = MindData::Enemy(Id);
	const TObjectPtr<AMindEnemy>* Resting = Bodies.FindByPredicate([&](const AMindEnemy* Body) { return &Body->GetData() == &Data && Body->GetState() == EMindEnemyState::Off; });
	AMindEnemy& Enemy = Resting ? **Resting : Make(Data);
	Living.Add(&Enemy);
	Enemy.Appear(Feet, Direction, GetRank());
	return Enemy;
}

void UMindHorde::HandleDied(AMindEnemy& Fallen)
{
	Living.RemoveSingleSwap(&Fallen);
	Boss = Boss == &Fallen ? nullptr : Boss.Get();
	const FVector Leap(FMath::FRandRange(-250.0, 250.0), FMath::FRandRange(-250.0, 250.0), FMath::FRandRange(350.0, 550.0));
	Essences.Add({ ++EssenceCount, Fallen.GetTarget().GetCenter(), Leap, 0.0, static_cast<double>(Fallen.GetData().Essence * GetRank().Essence) });
}

void UMindHorde::AdvanceEssences(double Delta)
{
	AMindHero* Hero = Essences.IsEmpty() ? nullptr : GetHero();
	for (int32 Index = Essences.Num() - 1; Index >= 0; --Index)
	{
		FMindEssence& Essence = Essences[Index];
		Essence.Age += Delta;
		const FVector To = Hero->GetChest() - Essence.At;
		// sobe solta e cada vez mais se volta para o peito
		Essence.Velocity = MindMath::Approach(Essence.Velocity, To.GetSafeNormal() * (400.0 + 1300.0 * Essence.Age), 1.2 + 4.5 * Essence.Age, Delta);
		Essence.At += Essence.Velocity * Delta;
		if (To.Size() < EssenceReach || Essence.Age > EssenceLife)
		{
			const double Amount = Essence.Amount;
			Essences.RemoveAtSwap(Index);
			if (Hero->IsAlive())
			{
				Hero->Heal(Amount);
				OnEssence.Broadcast(Amount);
			}
		}
	}
}

// --- chamados pelos inimigos --------------------------------------------------------------------

bool UMindHorde::TakeTurn(bool bRanged)
{
	const FMindAttackQueue& Limit = GetRank().Queue;
	if (Turns[bRanged] >= (bRanged ? Limit.Ranged : Limit.Melee + (Wave >= CrowdedWave ? 1 : 0)))
	{
		return false;
	}
	++Turns[bRanged];
	return true;
}

void UMindHorde::GiveTurn(bool bRanged)
{
	Turns[bRanged] = FMath::Max(0, Turns[bRanged] - 1);
}

void UMindHorde::Summon(int32 Count)
{
	for (int32 Left = Count; Left > 0 && Phase == EMindPhase::Fight && GetLeft() < GetRank().Alive + SummonSlack; --Left)
	{
		Queue.Insert(Random.FRand() < 0.5f ? Rogue : Lancer, 0);
	}
}

void UMindHorde::Rescue(AMindEnemy& Lost)
{
	const TArray<TObjectPtr<AMindPortal>> Open = Gates.FilterByPredicate([](const AMindPortal* Gate) { return Gate->IsOpen(); });
	if (Open.IsEmpty())
	{
		Living.RemoveSingleSwap(&Lost);
		Lost.Dismiss();
		return;
	}
	const AMindPortal& Gate = *Open[Random.RandRange(0, Open.Num() - 1)];
	Lost.PlaceAt(Gate.GetActorLocation() + Gate.GetActorForwardVector() * RescueAhead, Gate.GetActorRotation().Yaw);
}

// --- carregamento -------------------------------------------------------------------------------

void UMindHorde::Prepare()
{
	RaiseGates();
	for (const FName Id : MindData::Rules().Horde.Classes)
	{
		for (int32 Left = ReadyBodies(Id); Left > 0; --Left)
		{
			Make(MindData::Enemy(Id));
		}
	}
}

void UMindHorde::Parade(const FVector& Feet, double Yaw)
{
	const FVector Ahead = FRotator(0.0, Yaw, 0.0).Vector();
	const FVector Side = FRotator(0.0, Yaw + 90.0, 0.0).Vector();
	const TArray<FName>& Classes = MindData::Rules().Horde.Classes;
	for (int32 Index = 0; Index < Classes.Num(); ++Index)
	{
		const UMindEnemyData& Data = MindData::Enemy(Classes[Index]);
		AMindEnemy& Enemy = **Bodies.FindByPredicate([&](const AMindEnemy* Body) { return &Body->GetData() == &Data; });
		Enemy.PlaceAt(Feet + Ahead * (380.0 + 90.0 * Index) + Side * (Index - (Classes.Num() - 1) / 2.0) * 120.0, Yaw + 180.0);
		Enemy.SetActorHiddenInGame(false);
	}
	Gates[0]->Preview(FTransform(FRotator(0.0, Yaw + 180.0, 0.0), Feet + Ahead * 1100.0));
}

void UMindHorde::EndParade()
{
	for (AMindEnemy* Body : Bodies)
	{
		Body->SetActorHiddenInGame(true);
	}
	const FMindGate& Home = MindData::Rules().Horde.Gates[0];
	Gates[0]->SetActorTransform(FTransform(Home.Facing.Rotation(), Home.Position));
	Gates[0]->Close(true);
}

TStatId UMindHorde::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindHorde, STATGROUP_Tickables);
}
