#include "Core/MindScore.h"

#include "Algo/Count.h"
#include "Algo/BinarySearch.h"
#include "Combat/MindCombat.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"

namespace
{
	/** Quanto rende um golpe conforme quantas vezes ele aparece entre os últimos. */
	constexpr double Variety[] = { 1.35, 0.9, 0.6, 0.4, 0.28 };
	constexpr int32 Memory = 7;
	constexpr double HoldAfterHit = 1.6;
	constexpr double HoldAfterEvade = 1.2;
}

void UMindScore::AddHit(const FMindHit& Hit)
{
	Damage += Hit.Damage;
	Kills += Hit.bKilled;
	const int32 Repeats = FMath::Min(static_cast<int32>(Algo::Count(Recent, Hit.Attack)), static_cast<int32>(UE_ARRAY_COUNT(Variety)) - 1);
	Recent.Add(Hit.Attack);
	if (Recent.Num() > Memory)
	{
		Recent.RemoveAt(0);
	}
	double Gain = (0.11 + Hit.Damage * 0.0042) * Variety[Repeats];
	Gain *= Hit.bAirborne ? 1.3 : 1.0;
	Gain *= Hit.Kind == EMindHitKind::Gun ? 0.55 : Hit.Kind == EMindHitKind::Tick ? 0.30 : 1.0;
	const int32 Before = GetRank();
	Style = FMath::Min(static_cast<double>(Highest), Style + Gain * (1.0 - 0.075 * Style));
	Hold = HoldAfterHit;
	if (const int32 Rank = GetRank(); Rank > Before)
	{
		BestRank = FMath::Max(BestRank, Rank);
		OnRankUp.Broadcast(Rank);
	}
}

void UMindScore::Drop(double Amount)
{
	const int32 Before = GetRank();
	Style = FMath::Max(0.0, Style - Amount);
	if (GetRank() < Before)
	{
		Recent.Reset();
	}
}

void UMindScore::Break(double Taken)
{
	Hurt += FMath::RoundToInt32(Taken);
	Drop(0.45 + Taken * 0.035);
}

void UMindScore::RewardEvade()
{
	++Evades;
	Style = FMath::Min(static_cast<double>(Highest), Style + 0.35);
	Hold = FMath::Max(Hold, HoldAfterEvade);
}

void UMindScore::Reset()
{
	Style = Time = Hold = 0.0;
	BestRank = Kills = Damage = Hurt = Evades = 0;
	Recent.Reset();
}

int32 UMindScore::GetIntensity(int32 Combo) const
{
	return FMath::Max(GetRank(), static_cast<int32>(Algo::UpperBound(MindData::Rules().Style.HitsFor, Combo)) - 1);
}

int32 UMindScore::GetGrade(bool bVictory, int32 BestCombo, double MaxHp, double Par) const
{
	double Value = 0.4 + BestRank * 0.36 + FMath::Min(BestCombo / 150.0, 1.0) * 1.3 + FMath::Min(Evades * 0.04, 0.4);
	Value += 1.6 * FMath::Clamp(1.0 - Hurt / (MaxHp * 1.2), -1.0, 1.0);
	Value += bVictory ? 1.0 + 0.8 * FMath::Clamp((1.6 * Par - Time) / (0.6 * Par), 0.0, 1.0) : 0.0;
	return FMath::Clamp(FMath::RoundToInt32(Value), 1, Highest);
}

void UMindScore::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += bRunning ? DeltaTime : 0.0;
	if (Hold > 0.0)
	{
		Hold -= DeltaTime;
	}
	else if (Style > 0.0)
	{
		// quanto maior a classificação, mais depressa cai
		Drop(DeltaTime * (0.16 + 0.055 * Style));
	}
}

TStatId UMindScore::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindScore, STATGROUP_Tickables);
}
