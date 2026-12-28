#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Count.h"
#include "Combat/MindTarget.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindScore.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindHexes.h"
#include "EngineUtils.h"
#include "Horde/MindHorde.h"
#include "Horde/MindPortal.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	const FName Chief = TEXT("ork_chefe");

	void Kill(AMindEnemy& Enemy)
	{
		Enemy.GetTarget().Strike({ 99999, EMindHitKind::Heavy, 300.0, Enemy.GetTarget().GetCenter(), FVector(0.0, -1.0, 0.0) });
	}

	void KillAll(UMindHorde& Horde, bool bEvenEmerging = false)
	{
		for (AMindEnemy* Enemy : TArray<TObjectPtr<AMindEnemy>>(Horde.Living))
		{
			if (bEvenEmerging || Enemy->GetState() != EMindEnemyState::Emerge)
			{
				Kill(*Enemy);
			}
		}
	}
}

/** O que cada dificuldade põe em cada onda. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHordeComposeTest, "ProjetoMind.Hordas.Composicao", MindGameTestFlags)
bool FMindHordeComposeTest::RunTest(const FString&)
{
	const TMap<FName, double> Costs = { { TEXT("goblin_ladino"), 1.0 }, { TEXT("goblin_lanceiro"), 1.5 }, { TEXT("goblin_xama"), 2.0 }, { TEXT("ork_bruto"), 4.0 }, { TEXT("ork_berserker"), 4.0 }, { Chief, 9.0 } };
	const TArray<FMindDifficulty>& Ranks = MindData::Rules().Horde.Ranks;
	constexpr int32 Samples = 40;
	double LastTotal = 0.0;
	for (int32 Level = 0; Level < Ranks.Num(); ++Level)
	{
		const FMindDifficulty& Rank = Ranks[Level];
		const FString Name = Rank.Name.ToString();
		TSet<FName> Seen;
		int32 Bodies = 0;
		double LastMean = 0.0;
		TArray<FString> Means;
		for (int32 Wave = 1; Wave <= Rank.Waves; ++Wave)
		{
			double Sum = 0.0;
			for (int32 Sample = 0; Sample < Samples; ++Sample)
			{
				FRandomStream Random(Sample * 977 + Wave);
				const TArray<FName> List = UMindHorde::Compose(Wave, Level, Random);
				for (const FName Id : List)
				{
					Sum += Costs[Id];
					Seen.Add(Id);
				}
				Bodies += List.Num();
				TestEqual(Name + TEXT(": o chefe aparece só na última onda"), static_cast<int32>(Algo::Count(List, Chief)), Wave == Rank.Waves ? 1 : 0);
				if (Wave == 1)
				{
					TestFalse(Name + TEXT(": a primeira onda só tem goblins"), List.ContainsByPredicate([](FName Id) { return Id.ToString().StartsWith(TEXT("ork")); }));
				}
				if (Wave == Rank.Waves)
				{
					TestTrue(Name + TEXT(": o chefe não é o primeiro a sair"), List.Find(Chief) == FMath::Min(2, List.Num() - 1));
				}
			}
			const double Mean = Sum / Samples;
			Means.Add(FString::Printf(TEXT("%.1f"), Mean));
			TestTrue(Name + TEXT(": cada onda pesa mais que a anterior"), Wave == 1 || Wave == Rank.Waves || Mean > LastMean);
			LastMean = Mean;
		}
		for (const FName Id : MindData::Rules().Horde.Classes)
		{
			TestTrue(FString::Printf(TEXT("%s: aparece %s"), *Name, *Id.ToString()), Seen.Contains(Id));
		}
		const double Total = double(Bodies) / Samples;
		TestTrue(Name + TEXT(": mais inimigos que na dificuldade anterior"), Total > LastTotal);
		LastTotal = Total;
		AddInfo(FString::Printf(TEXT("%s: %.1f inimigos por partida; peso médio de cada onda, valores: %s"), *Name, Total, *FString::Join(Means, TEXT(", "))));
		if (Level > 0)
		{
			const FMindDifficulty& Easier = Ranks[Level - 1];
			TestTrue(Name + TEXT(": tudo sobe com a dificuldade"), Rank.Waves > Easier.Waves && Rank.Count > Easier.Count && Rank.Alive > Easier.Alive && Rank.Hp > Easier.Hp && Rank.Damage > Easier.Damage && Rank.Speed > Easier.Speed);
		}
	}
	return true;
}

/** As quatro dificuldades, da primeira onda à vitória. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHordeMatchTest, "ProjetoMind.Hordas.Partida", MindGameTestFlags)
bool FMindHordeMatchTest::RunTest(const FString&)
{
	for (int32 Level = 0; Level < MindData::Rules().Horde.Ranks.Num(); ++Level)
	{
		const FMindDifficulty& Rank = MindData::Rules().Horde.Ranks[Level];
		FMindArena Arena(*this, 30.0, false);
		UMindHorde& Horde = UMindHorde::Get(Arena.World());
		TArray<int32> Started;
		TArray<int32> Cleared;
		TArray<double> Breaths;
		int32 Bosses = 0;
		int32 Won = 0;
		int32 Most = 0;
		int32 MostGates = 0;
		int32 Essences = 0;
		int32 Bodies = 0;
		double Time = 0.0;
		double ClearedAt = 0.0;
		Horde.OnJoined.AddLambda([&](AMindEnemy&) { ++Bodies; });
		Horde.OnEssence.AddLambda([&](double) { ++Essences; });
		Horde.OnWaveStarted.AddLambda([&](int32 Wave, int32) { Started.Add(Wave); Breaths.Add(Time - ClearedAt); });
		Horde.OnWaveCleared.AddLambda([&](int32 Wave, int32) { Cleared.Add(Wave); ClearedAt = Time; });
		Horde.OnBossArrived.AddLambda([&](AMindEnemy&) { ++Bosses; });
		Horde.OnVictory.AddLambda([&] { ++Won; });
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		Horde.Start(Level, 1000 + Level);
		const double Frame = 1.0 / Arena.Rate;
		double Blow = 0.0;
		for (; Won == 0 && Time < 170.0; Time += Frame)
		{
			Arena.Hero->Invulnerable = 10.0;
			Arena.Step();
			Most = FMath::Max(Most, Horde.Living.Num());
			MostGates = FMath::Max(MostGates, Horde.GetGates().FilterByPredicate([](const AMindPortal* Gate) { return Gate->IsOpen(); }).Num());
			if ((Blow += Frame) > 0.4)
			{
				Blow = 0.0;
				KillAll(Horde);
			}
		}
		const FString Name = Rank.Name.ToString();
		TArray<int32> All;
		for (int32 Wave = 1; Wave <= Rank.Waves; ++Wave)
		{
			All.Add(Wave);
		}
		Arena.Check(Won == 1 && Started == All && Cleared == All, Name + TEXT(": todas as ondas chegam até a vitória"), FString::Printf(TEXT("%d começadas, %d vencidas de %d"), Started.Num(), Cleared.Num(), Rank.Waves));
		Arena.Check(Bosses == 1, Name + TEXT(": o chefe entra uma vez"), FString::FromInt(Bosses));
		Arena.Check(Most <= Rank.Alive, Name + TEXT(": nunca mais inimigos do que a dificuldade permite"), FString::FromInt(Most));
		Arena.Check(MostGates >= (Level >= 2 ? 4 : 3), Name + TEXT(": a pressão vem de vários portões"), FString::FromInt(MostGates));
		Arena.Near(Breaths[0], 3.2, 2.0 * Frame, Name + TEXT(": respiro antes da primeira onda"));
		Arena.Near(Breaths.Last(), 7.0, 2.0 * Frame, Name + TEXT(": respiro entre as ondas"));
		Arena.Check(Essences > 0, Name + TEXT(": a essência de quem cai volta para o herói"));
		Arena.Run(2.0);
		Arena.Check(!Horde.GetGates().ContainsByPredicate([](const AMindPortal* Gate) { return Gate->IsOpen() || !Gate->IsHidden(); }), Name + TEXT(": os portões se fecham"));
		AddInfo(FString::Printf(TEXT("%s: %.0f s com os inimigos caindo na chegada, até %d juntos, %d corpos criados"), *Name, Time, Most, Bodies));
	}
	return true;
}

/** Perder, recomeçar e vencer: nada da partida anterior passa para a próxima. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHordeRestartTest, "ProjetoMind.Hordas.Recomeco", MindGameTestFlags)
bool FMindHordeRestartTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 144.0 })
	{
		FMindArena Arena(*this, Rate, false);
		UMindHorde& Horde = UMindHorde::Get(Arena.World());
		UMindMatch& Match = UMindMatch::Get(Arena.World());
		UMindScore& Score = UMindScore::Get(Arena.World());
		AMindHero& Hero = *Arena.Hero;
		Hero.SetActorRotation(FRotator(0.0, -90.0, 0.0));
		Match.Setup(Hero);
		const FVector Start = Hero.GetFeet();
		TArray<EMindScene> Scenes;
		Match.OnScene.AddLambda([&](EMindScene Scene) { Scenes.Add(Scene); });
		int32 Defeats = 0;
		int32 Victories = 0;
		Horde.OnDefeat.AddLambda([&] { ++Defeats; });
		Horde.OnVictory.AddLambda([&] { ++Victories; });

		Match.Fight(1, 77);
		Arena.Check(Match.GetScene() == EMindScene::Fight && Hero.bControlEnabled && Horde.IsActive() && Score.bRunning, TEXT("a luta começa"));
		Arena.RunUntil([&] { return Horde.Living.Num() >= 3; }, 12.0);
		Arena.Check(Horde.Living.Num() >= 3, TEXT("os inimigos saem dos portões"));

		// suja tudo o que uma partida nova tem de achar limpo
		Kill(*Horde.Living[0]);
		UMindHexes& Hexes = *Arena.World().GetSubsystem<UMindHexes>();
		Hexes.Shake(*Horde.Living[0], FVector(0.0, 3000.0, 0.0), 1.0);
		Hero.Combat().PressSkill(EMindSkill::Spin);
		Hero.Combat().AddPoints(40.0);
		Hero.Movement().bWishCrouch = true;
		Arena.Run(0.3);
		Arena.Check(Hero.Combat().GetCooldown(EMindSkill::Spin) > 0.0, TEXT("a habilidade entra em recarga"));
		Hero.Invulnerable = 0.0;
		Arena.Run(1.0 / Rate);
		Hero.TakeHit(9999.0, EMindHitKind::Heavy, Hero.GetFeet() - FVector(0.0, 100.0, 0.0), 500.0);
		Arena.Check(!Hero.IsAlive() && Defeats == 1 && Horde.GetPhase() == EMindPhase::Over && !Score.bRunning, TEXT("sem vida, a partida acaba"));
		Arena.Run(1.0);
		Arena.Check(Match.GetScene() == EMindScene::Fight, TEXT("a cena da queda ainda dura"));

		// recomeçar antes de o resultado aparecer: o aviso atrasado não invade a partida nova
		Hero.Movement().bWishCrouch = false;
		Match.FightAgain();
		Arena.Check(Hero.IsAlive() && Hero.GetHp() == Hero.GetMaxHp() && Hero.bControlEnabled && Match.GetScene() == EMindScene::Fight, TEXT("lutar de novo devolve a vida e o controle"));
		Arena.Check(FVector::Dist(Hero.GetFeet(), Start) < 1.0, TEXT("o herói volta ao começo"));
		Arena.Check(Hero.Combat().GetCooldown(EMindSkill::Spin) == 0.0 && Hero.Combat().GetPoints() == 0.0 && Hero.Combat().GetBestCombo() == 0, TEXT("recargas, pontos e combo zerados"));
		Arena.Check(Horde.Living.IsEmpty() && Horde.GetWave() == 0 && Hexes.GetRings().IsEmpty() && Horde.GetEssences().IsEmpty(), TEXT("ninguém e nada da luta anterior em campo"));
		int32 Seen = 0;
		for (const AMindEnemy* Body : TActorRange<AMindEnemy>(&Arena.World()))
		{
			Seen += !Body->IsHidden();
		}
		Arena.Check(Seen == 0, TEXT("nenhum corpo caído continua na praça"), FString::FromInt(Seen));
		Arena.Check(Score.Kills == 0 && Score.Hurt == 0 && Score.Time == 0.0, TEXT("as contas recomeçam"));
		Arena.Hold(1.0);
		Arena.Run(0.4);
		Arena.Check(Hero.GetVelocity().Size2D() > 200.0, TEXT("o herói não volta agachado"), FString::SanitizeFloat(Hero.GetVelocity().Size2D()));
		Arena.Hold(0.0);
		Arena.Run(1.8);
		Arena.Check(Match.GetScene() == EMindScene::Fight && Horde.IsActive(), TEXT("o resultado da partida anterior não aparece"));

		// vence, e um feitiço que já vinha não tira a vitória
		Scenes.Reset();
		Hero.Invulnerable = UE_BIG_NUMBER;
		double Left = 400.0;
		while (Victories == 0 && (Left -= 1.0 / Rate) > 0.0)
		{
			if (Horde.GetLeft() == 1 && Horde.Living.Num() == 1 && Horde.GetWave() == Horde.GetRank().Waves)
			{
				// na última baixa há um anel de choque a caminho
				Hexes.Shake(*Horde.Living[0], Hero.GetFeet() + FVector(0.0, 300.0, 0.0), 9999.0);
				Hero.Invulnerable = 0.0;
			}
			KillAll(Horde, true);
			Arena.Step();
		}
		Arena.Check(Victories == 1 && Defeats == 1, TEXT("vence"));
		Arena.Run(1.0);
		Arena.Check(Hero.IsAlive() && Defeats == 1, TEXT("um feitiço no ar não derruba quem já venceu"));
		Arena.Run(1.8);
		Arena.Check(Match.GetScene() == EMindScene::Result && Match.HasWon() && Scenes == TArray<EMindScene>{ EMindScene::Result }, TEXT("o resultado aparece uma vez"));
		Arena.Check(Match.GetGrade() >= 3, TEXT("vencer rende nota"), FString::FromInt(Match.GetGrade()));
		Match.Practice();
		Arena.Check(Match.GetScene() == EMindScene::Practice && Hero.bControlEnabled && !Horde.IsActive(), TEXT("volta ao treino"));

		// no treino, quem cai se levanta no começo
		Hero.PlaceAt(FVector(500.0, 500.0, 0.0), 0.0);
		Hero.Invulnerable = 0.0;
		Hero.TakeHit(9999.0, EMindHitKind::Heavy, FVector::ZeroVector, 0.0);
		Hero.TakeHit(9999.0, EMindHitKind::Heavy, FVector::ZeroVector, 0.0);
		Arena.Run(0.1);
		Hero.TakeHit(9999.0, EMindHitKind::Heavy, FVector::ZeroVector, 0.0);
		Arena.Run(4.6);
		Arena.Check(Hero.IsAlive() && FVector::Dist2D(Hero.GetFeet(), Start) < 5.0, TEXT("no treino, volta de pé ao começo"));
		Hero.PlaceAt(FVector(300.0, 0.0, -5000.0), 0.0);
		Arena.Run(0.1);
		Arena.Check((Hero.GetFeet() - Start).Size() < 5.0, TEXT("quem cai do mapa volta ao começo"), Hero.GetFeet().ToString());
	}
	return true;
}

/** Quem escapa do mapa volta por um portão aberto, e nunca por um fechado; quem chama reforço respeita o limite. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHordeRescueTest, "ProjetoMind.Hordas.Resgate", MindGameTestFlags)
bool FMindHordeRescueTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 144.0 })
	{
		FMindArena Arena(*this, Rate, false);
		UMindHorde& Horde = UMindHorde::Get(Arena.World());
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		Arena.Hero->Invulnerable = UE_BIG_NUMBER;
		Horde.Start(1, 5);
		Arena.RunUntil([&] { return Horde.Living.Num() >= 2; }, 12.0);
		for (int32 Try = 0; Try < 6; ++Try)
		{
			AMindEnemy& Lost = *Horde.Living[Try % Horde.Living.Num()];
			Lost.PlaceAt(FVector(0.0, 0.0, -900.0), 0.0);
			Arena.Run(2.0 / Rate);
			const AMindPortal* Nearest = nullptr;
			for (const AMindPortal* Gate : Horde.GetGates())
			{
				Nearest = !Nearest || FVector::Dist2D(Gate->GetActorLocation(), Lost.GetFeet()) < FVector::Dist2D(Nearest->GetActorLocation(), Lost.GetFeet()) ? Gate : Nearest;
			}
			Arena.Check(Lost.GetFeet().Z > -100.0 && FVector::Dist2D(Nearest->GetActorLocation(), Lost.GetFeet()) < 250.0, TEXT("volta por um portão"), Lost.GetFeet().ToString());
			Arena.Check(Nearest->IsOpen(), TEXT("o portão por onde volta está aberto"));
		}

		// reforços: só na luta e até um pouco acima do limite de vivos
		const int32 Before = Horde.GetLeft();
		Horde.Summon(3);
		Arena.Check(Horde.GetLeft() == FMath::Min(Before + 3, FMath::Max(Before, Horde.GetRank().Alive + 4)), TEXT("o rugido chama três"), FString::Printf(TEXT("%d para %d"), Before, Horde.GetLeft()));
		for (int32 Try = 0; Try < 20; ++Try)
		{
			Horde.Summon(3);
		}
		Arena.Check(Horde.GetLeft() <= Horde.GetRank().Alive + 4, TEXT("mas não sem fim"), FString::FromInt(Horde.GetLeft()));
	}
	return true;
}

/** A vez de atacar em cada dificuldade: quantos avançam juntos, e se os corpos se amontoam. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHordeCrowdTest, "ProjetoMind.Hordas.Multidao", MindGameTestFlags)
bool FMindHordeCrowdTest::RunTest(const FString&)
{
	for (const int32 Level : { 0, 3 })
	{
		FMindArena Arena(*this, 60.0, false);
		UMindHorde& Horde = UMindHorde::Get(Arena.World());
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		Horde.Start(Level, 9);
		const FMindDifficulty& Rank = Horde.GetRank();
		// todos em campo de uma vez, no meio da praça
		const FName Classes[] = { TEXT("goblin_ladino"), TEXT("goblin_lanceiro"), TEXT("ork_bruto"), TEXT("goblin_ladino"), TEXT("ork_berserker"), TEXT("goblin_xama") };
		for (int32 Index = 0; Index < Rank.Alive; ++Index)
		{
			const FVector Feet = FRotator(0.0, Index * 360.0 / Rank.Alive, 0.0).RotateVector(FVector(Index % 2 ? 900.0 : 650.0, 0.0, 0.0)) + FVector(0.0, 400.0, 0.0);
			Horde.Spawn(Classes[Index % UE_ARRAY_COUNT(Classes)], Feet, (Arena.Hero->GetFeet() - Feet).GetSafeNormal2D());
		}
		int32 MostNear = 0;
		int32 MostFar = 0;
		int32 Struck = 0;
		int32 Frames = 0;
		int32 Crowded = 0;
		double Worst = 0.0;
		for (AMindEnemy* Enemy : Horde.Living)
		{
			Enemy->OnStruck.AddLambda([&](AMindEnemy&, const FMindEnemyAttack&, const FVector&, bool) { ++Struck; });
		}
		Arena.Run(2.0);
		for (int32 Left = 60 * 12; Left > 0; --Left)
		{
			Arena.Hero->Invulnerable = 1.0;
			Arena.Step();
			int32 Near = 0;
			int32 Far = 0;
			double Deepest = 0.0;
			for (int32 A = 0; A < Horde.Living.Num(); ++A)
			{
				const AMindEnemy& One = *Horde.Living[A];
				const bool bAttacks = One.GetState() == EMindEnemyState::Attack;
				Near += bAttacks && !One.GetAttack()->bRanged;
				Far += bAttacks && One.GetAttack()->bRanged;
				for (int32 B = A + 1; B < Horde.Living.Num(); ++B)
				{
					const AMindEnemy& Two = *Horde.Living[B];
					const double Touch = One.GetData().Radius + Two.GetData().Radius;
					const double Overlap = One.GetTarget().Height > 0.0 || Two.GetTarget().Height > 0.0 ? 0.0 : 1.0 - FVector::Dist2D(One.GetFeet(), Two.GetFeet()) / Touch;
					Deepest = FMath::Max(Deepest, Overlap);
				}
			}
			++Frames;
			Crowded += Deepest > 0.4;
			Worst = FMath::Max(Worst, Deepest);
			MostNear = FMath::Max(MostNear, Near);
			MostFar = FMath::Max(MostFar, Far);
		}
		const FString Name = Rank.Name.ToString();
		Arena.Check(MostNear <= Rank.Queue.Melee && MostNear >= FMath::Min(Rank.Queue.Melee, 3), Name + TEXT(": atacam juntos quantos a dificuldade deixa"), FString::FromInt(MostNear));
		Arena.Check(MostFar <= Rank.Queue.Ranged, Name + TEXT(": idem para os que atacam de longe"), FString::FromInt(MostFar));
		Arena.Check(Struck >= 5, Name + TEXT(": a fila anda"), FString::FromInt(Struck));
		// basta um par no meio de todos para o quadro contar, como na medição do original
		const double Share = 100.0 * Crowded / Frames;
		Arena.Check(Share < 2.0, Name + TEXT(": os corpos não se amontoam"), FString::Printf(TEXT("%.1f%% do tempo com algum par mais de 40%% sobreposto"), Share));
		AddInfo(FString::Printf(TEXT("%s, %d inimigos: valores: algum par mais de 40%% sobreposto em %.1f%% do tempo, pior %.0f%%; até %d de perto e %d de longe ao mesmo tempo"), *Name, Rank.Alive, Share, 100.0 * Worst, MostNear, MostFar));
	}
	return true;
}

/** A nota da partida vai de D a SSS. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHordeGradeTest, "ProjetoMind.Hordas.Nota", MindGameTestFlags)
bool FMindHordeGradeTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0);
	UMindScore& Score = UMindScore::Get(Arena.World());
	const double Par = MindData::Rules().Horde.Ranks[1].Par;
	const double MaxHp = Arena.Hero->GetMaxHp();
	Score.Reset();
	Score.BestRank = 7;
	TestEqual(TEXT("vencer depressa, com combo alto e sem apanhar"), Score.GetGrade(true, 90, MaxHp, Par), 7);
	Score.Reset();
	Score.Hurt = 400;
	TestEqual(TEXT("perder apanhando"), Score.GetGrade(false, 0, MaxHp, Par), 1);
	Score.Reset();
	Score.BestRank = 5;
	Score.Hurt = 130;
	Score.Time = 190.0;
	const int32 Middle = Score.GetGrade(true, 40, MaxHp, Par);
	TestTrue(FString::Printf(TEXT("vencer apanhando e devagar rende nota mediana (%d)"), Middle), Middle >= 3 && Middle <= 5);
	return true;
}

#endif
