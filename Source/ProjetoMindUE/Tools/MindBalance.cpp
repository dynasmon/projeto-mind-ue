#include "Tools/MindBalance.h"

#include "Combat/MindCombat.h"
#include "Combat/MindEclipse.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Core/MindHitStop.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindScore.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Horde/MindHorde.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/MindHero.h"
#include "ProjetoMindUE.h"

namespace
{
	/** Desiste depois de nove minutos de jogo. */
	constexpr double Limit = 540.0;
	const TCHAR* Option = TEXT("-MindEquilibrio=");
}

bool UMindBalance::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FCString::Stristr(FCommandLine::Get(), Option) != nullptr;
}

void UMindBalance::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	FString Text;
	FParse::Value(FCommandLine::Get(), Option, Text, false);
	TArray<FString> Parts, Weapons, Levels;
	Text.ParseIntoArray(Parts, TEXT(":"));
	const auto Part = [&](int32 Index, const TCHAR* Default) { return Parts.IsValidIndex(Index) ? Parts[Index] : FString(Default); };
	Part(0, TEXT("sword_1m,sword_2m,sword_heavy,staff,ring,glove")).ParseIntoArray(Weapons, TEXT(","));
	Part(1, TEXT("1")).ParseIntoArray(Levels, TEXT(","));
	const int32 Runs = FCString::Atoi(*Part(2, TEXT("1")));
	Bot.Reflex = FCString::Atod(*Part(3, TEXT("0.6")));
	// cada partida tem o seu sorteio: começar de outra dá partidas novas
	const int32 First = FCString::Atoi(*Part(4, TEXT("0")));
	bImmortal = FParse::Param(FCommandLine::Get(), TEXT("MindImortal"));
	for (const FString& Level : Levels)
	{
		for (const FString& Weapon : Weapons)
		{
			for (int32 Run = First; Run < First + Runs; ++Run)
			{
				Matches.Add({ *Weapon, FCString::Atoi(*Level), Run });
			}
		}
	}
}

void UMindBalance::Begin()
{
	UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	AMindHero& Hero = *Horde.GetHero();
	if (Current == INDEX_NONE)
	{
		GetWorld()->GetFirstPlayerController()->SetActorTickEnabled(false);
		GetWorld()->GetSubsystem<UMindHitStop>()->bEnabled = false;
		Horde.OnWaveCleared.AddWeakLambda(this, [this](int32 Wave, int32) { Waves += FString::Printf(TEXT(" %d:%.0fs"), Wave, Time); });
		Hero.Combat().OnHit.AddWeakLambda(this, [this](const FMindHit& Hit) { Shares.FindOrAdd(Hit.Attack) += Hit.Damage; });
		Hero.OnHurt.AddWeakLambda(this, [this](const FMindHurt& Hurt)
		{
			const AMindEnemy* By = Cast<AMindEnemy>(Hurt.By);
			const FString Who = By ? By->GetData().Id.ToString() + TEXT("/") + (By->GetAttack() ? By->GetAttack()->Id.ToString() : TEXT("magia")) : TEXT("?");
			Wounds.FindOrAdd(*Who) += Hurt.Damage;
		});
		Hero.Requiem().OnBeat.AddWeakLambda(this, [this](EMindRequiemBeat Beat, const FVector&, const FVector&) { Specials += Beat == EMindRequiemBeat::Started; });
		Hero.Eclipse().OnBeat.AddWeakLambda(this, [this](EMindEclipseBeat Beat, int32) { Specials += Beat == EMindEclipseBeat::Started; });
	}
	const FMatch& Match = Matches[++Current];
	const int32 Seed = 1000 + Match.Run * 77;
	FMath::RandInit(Seed);
	Time = 0.0;
	Specials = Most = 0;
	Frames = Close = Busy = 0;
	Gaps = 0.0;
	Waves.Reset();
	Shares.Reset();
	Wounds.Reset();
	UMindMatch::Get(*GetWorld()).Fight(Match.Level, Seed);
	Hero.Equip(Match.Weapon);
}

void UMindBalance::Tell() const
{
	const UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	const UMindScore& Score = UMindScore::Get(*GetWorld());
	const UMindMatch& Match = UMindMatch::Get(*GetWorld());
	const AMindHero& Hero = *Horde.GetHero();
	const TCHAR* End = Horde.IsActive() ? TEXT("tempo ") : Hero.IsAlive() ? TEXT("VENCEU") : TEXT("caiu  ");
	UE_LOGF(LogMind, Display, "Equilíbrio: %-12ls %-11ls %ls  onda %d/%d  %4.0fs  vida %3.0f/%.0f  abates %3d  dano %5d (%3.0f/s)  sofrido %4d  combo %3d  especiais %d  nota %ls  em campo %d %ls",
		*Matches[Current].Weapon.ToString(), *Horde.GetRank().Name.ToString(), End, Horde.GetWave(), Horde.GetRank().Waves, Time, Hero.GetHp(), Hero.GetMaxHp(), Score.Kills, Score.Damage, Score.Damage / FMath::Max(Time, 1.0),
		Score.Hurt, Hero.Combat().GetBestCombo(), Specials, *MindData::Rules().Style.Ranks[Match.GetGrade()], Most, *Waves);
	const auto List = [](const TMap<FName, int32>& Damages, int32 Total)
	{
		TArray<TPair<FName, int32>> Sorted = Damages.Array();
		Sorted.Sort([](const TPair<FName, int32>& A, const TPair<FName, int32>& B) { return A.Value > B.Value; });
		FString Text;
		for (const auto& [Name, Damage] : Sorted)
		{
			Text += FString::Printf(TEXT(" %s %.0f%%"), *Name.ToString(), 100.0 * Damage / FMath::Max(Total, 1));
		}
		return Text;
	};
	const double Share = 100.0 / FMath::Max(Frames, 1);
	UE_LOGF(LogMind, Display, "  de onde veio o dano:%ls", *List(Shares, Score.Damage));
	UE_LOGF(LogMind, Display, "  quem feriu:%ls", *List(Wounds, Score.Hurt));
	UE_LOGF(LogMind, Display, "  o mais próximo a %.1f m em média, a menos de 2,5 m em %.0f%% do tempo; atacando em %.0f%%", Gaps / 100.0 / FMath::Max(Frames, 1), Close * Share, Busy * Share);
}

void UMindBalance::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	AMindHero* Hero = Horde.GetHero();
	if (!Hero || !GetWorld()->GetSubsystem<UMindLoading>()->IsOver() || Current >= Matches.Num())
	{
		return;
	}
	if (Current == INDEX_NONE)
	{
		Begin();
	}
	Time += DeltaTime;
	Most = FMath::Max(Most, Horde.Living.Num());
	double Nearest = UE_BIG_NUMBER;
	for (const AMindEnemy* Enemy : Horde.Living)
	{
		Nearest = Enemy->GetTarget().bAlive ? FMath::Min(Nearest, FVector::Dist2D(Enemy->GetFeet(), Hero->GetFeet())) : Nearest;
	}
	if (Nearest < UE_BIG_NUMBER)
	{
		++Frames;
		Gaps += Nearest;
		Close += Nearest < 250.0;
		Busy += Hero->Combat().IsBusy();
	}
	if (bImmortal)
	{
		Hero->Heal(1.0e6);
	}
	if (Horde.IsActive() && Time < Limit)
	{
		Bot.Advance(*Hero, DeltaTime);
		return;
	}
	Tell();
	if (Current + 1 < Matches.Num())
	{
		Begin();
		return;
	}
	Current = Matches.Num();
	FPlatformMisc::RequestExit(false);
}

TStatId UMindBalance::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindBalance, STATGROUP_Tickables);
}
