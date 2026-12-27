#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindTarget.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "Enemies/MindHexes.h"
#include "Horde/MindHorde.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	UMindHexes& HexesOf(FMindArena& Arena) { return *Arena.World().GetSubsystem<UMindHexes>(); }

	/** Um inimigo que só faz o que o teste mandar. */
	AMindEnemy& AddCaster(FMindArena& Arena, FName Class, const FVector& Feet)
	{
		AMindEnemy& Enemy = UMindHorde::Get(Arena.World()).Spawn(Class, Feet, MindMath::Flat(Arena.Hero->GetFeet() - Feet).GetSafeNormal());
		Enemy.Wait(99.0);
		return Enemy;
	}

	const FMindEnemyAttack& AttackOf(const AMindEnemy& Enemy, FName Id)
	{
		return *Enemy.GetData().Attacks.FindByPredicate([&](const FMindEnemyAttack& Attack) { return Attack.Id == Id; });
	}

	double Lost(const FMindArena& Arena) { return Arena.Hero->GetMaxHp() - Arena.Hero->GetHp(); }
}

/** A caveira do xamã: voa até o peito, atravessa a esquiva, morre na parede e no corte da espada. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHexOrbTest, "ProjetoMind.Feiticos.Orbe", MindGameTestFlags)
bool FMindHexOrbTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		UMindHexes& Hexes = HexesOf(Arena);
		int32 Bursts = 0;
		int32 Landed = 0;
		Hexes.OnBurst.AddLambda([&](const FVector&, bool bLanded) { ++Bursts; Landed += bLanded; });

		// parado, apanha: 5,3 m a 9,5 m/s até 75 cm do peito
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		AMindEnemy& Shaman = AddCaster(Arena, TEXT("goblin_xama"), FVector(0.0, -200.0, 0.0));
		const FMindEnemyAttack& Orb = AttackOf(Shaman, TEXT("orbe"));
		Hexes.Throw(Shaman, Orb, 11.0);
		Arena.Check(Hexes.GetOrbs().Num() == 1, TEXT("o xamã lança um orbe"));
		double Time = 0.0;
		for (; Lost(Arena) <= 0.0 && Time < 3.0; Time += 1.0 / Rate)
		{
			Arena.Step();
		}
		Arena.Near(Time, 0.483, 1.0 / Rate + 0.012, TEXT("tempo de voo"));
		Arena.Near(Lost(Arena), 11.0, 0.01, TEXT("dano do orbe"));
		Arena.Check(Bursts == 1 && Landed == 1 && Hexes.GetOrbs().IsEmpty(), TEXT("o orbe se desfaz ao acertar"));

		// a esquiva no último instante deixa o orbe passar inteiro, e ele segue em frente
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		int32 Evades = 0;
		const FDelegateHandle Watch = Arena.Hero->OnEvaded.AddLambda([&](const FVector&) { ++Evades; });
		Bursts = Landed = 0;
		Hexes.Throw(Shaman, Orb, 11.0);
		Arena.RunUntil([&] { return Hexes.GetOrbs().IsEmpty() || FVector::Dist(Hexes.GetOrbs()[0].At, Arena.Hero->GetChest()) < 200.0; }, 2.0);
		Arena.Hold(1.0, 0.0);
		Arena.Hero->Movement().StartDash();
		double Jump = 0.0;
		FVector Last = Hexes.GetOrbs().IsEmpty() ? FVector::ZeroVector : Hexes.GetOrbs()[0].At;
		Arena.RunUntil([&]
		{
			if (!Hexes.GetOrbs().IsEmpty())
			{
				Jump = FMath::Max(Jump, FVector::Dist(Last, Hexes.GetOrbs()[0].At) * Arena.Rate);
				Last = Hexes.GetOrbs()[0].At;
			}
			return Bursts > 0;
		}, 0.35);
		Arena.Check(Evades == 1 && Lost(Arena) == 0.0 && Bursts == 0, TEXT("o orbe atravessa a esquiva"), FString::Printf(TEXT("%d esquivas, vida %.0f, %d desfeitos"), Evades, Arena.Hero->GetHp(), Bursts));
		Arena.Near(Jump, 950.0, 20.0, TEXT("o orbe não para nem salta ao atravessar"));
		Arena.Hero->OnEvaded.Remove(Watch);
		Hexes.Clear();

		// um golpe no caminho o desfaz e rende pontos
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		Bursts = Landed = 0;
		Hexes.Throw(Shaman, Orb, 11.0);
		Arena.RunUntil([&] { return Hexes.GetOrbs().IsEmpty() || FVector::Dist(Hexes.GetOrbs()[0].At, Arena.Hero->GetChest()) < 330.0; }, 2.0);
		Arena.Hero->Combat().PressAttack();
		Arena.Run(0.6);
		Arena.Check(Lost(Arena) == 0.0 && Bursts == 1 && Landed == 0, TEXT("a espada corta o orbe"), FString::Printf(TEXT("vida %.0f"), Arena.Hero->GetHp()));
		Arena.Check(Arena.Hero->Combat().GetPoints() >= 2.0, TEXT("cortar o orbe rende pontos"), FString::SanitizeFloat(Arena.Hero->Combat().GetPoints()));

		// atrás de uma parede, não chega; congelado pelo especial, não anda
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		Arena.AddBox(FVector(0.0, 150.0, 0.0), FVector(400.0, 40.0, 500.0), TEXT("Praca"));
		Hexes.Throw(Shaman, Orb, 11.0);
		UMindStage::Get(Arena.World()).EnemyTime = 0.0;
		const FVector Frozen = Hexes.GetOrbs()[0].At;
		Arena.Step();
		Arena.Check(Hexes.GetOrbs()[0].At == Frozen, TEXT("congelado com os inimigos"));
		UMindStage::Get(Arena.World()).EnemyTime = 1.0;
		Arena.Run(1.0);
		Arena.Check(Lost(Arena) == 0.0 && Hexes.GetOrbs().IsEmpty(), TEXT("a pedra segura o orbe"));
	}
	return true;
}

/** A praga brota onde o jogador vai estar; o anel do chefe corre pelo chão, e pular escapa dele. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHexGroundTest, "ProjetoMind.Feiticos.Chao", MindGameTestFlags)
bool FMindHexGroundTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		UMindHexes& Hexes = HexesOf(Arena);
		double Time = 0.0;
		double Erupted = -1.0;
		Hexes.OnErupted.AddLambda([&](const FVector&, double) { Erupted = Time; });

		Arena.Reset(FVector(0.0, 400.0, 0.0));
		AMindEnemy& Shaman = AddCaster(Arena, TEXT("goblin_xama"), FVector(0.0, -400.0, 0.0));
		const FMindEnemyAttack& Plague = AttackOf(Shaman, TEXT("praga"));
		Hexes.Throw(Shaman, Plague, 15.0);
		for (Time = 1.0 / Rate; Erupted < 0.0 && Time < 3.0; Time += 1.0 / Rate)
		{
			Arena.Step();
		}
		Arena.Near(Erupted, 1.15, 1.0 / Rate + 0.001, TEXT("tempo até a praga brotar"));
		Arena.Near(Lost(Arena), 15.0, 0.01, TEXT("quem fica no círculo apanha"));
		Arena.Check(Arena.Hero->IsStunned(), TEXT("a praga derruba"));

		// correndo, o alvo é onde o herói estará; quem muda de rumo escapa
		Arena.Reset(FVector(0.0, 400.0, 0.0));
		Arena.Hero->Movement().bWishRun = true;
		Arena.Hold(0.0, 1.0);
		Arena.Run(1.0);
		const FVector Expected = Arena.Hero->GetFeet() + MindMath::Flat(Arena.Hero->GetVelocity()) * 0.35;
		Hexes.Throw(Shaman, Plague, 15.0);
		Arena.Near(FVector::Dist2D(Hexes.GetPlagues()[0].At, Expected), 0.0, 1.0, TEXT("a praga mira adiante de quem corre"));
		Arena.Near(Hexes.GetPlagues()[0].At.Z, 0.0, 0.5, TEXT("a praga fica no chão"));
		Arena.Hold(0.0, -1.0);
		Arena.Run(1.3);
		Arena.Check(Lost(Arena) == 0.0 && Hexes.GetPlagues().IsEmpty(), TEXT("quem sai do círculo escapa"));

		// o anel de choque: parado, apanha uma vez; pulando na hora, não
		AMindEnemy& Chief = AddCaster(Arena, TEXT("ork_chefe"), FVector(0.0, -300.0, 0.0));
		for (const bool bJump : { false, true })
		{
			Arena.Reset(FVector(0.0, 400.0, 0.0));
			Hexes.Shake(Chief, FVector(0.0, -200.0, 0.0), 18.0);
			Arena.Run(0.22);
			if (bJump)
			{
				Arena.Hero->Movement().PressJump();
			}
			Arena.Run(0.6);
			Arena.Near(Lost(Arena), bJump ? 0.0 : 18.0, 0.01, bJump ? TEXT("pular escapa do anel de choque") : TEXT("dano do anel de choque"));
			Arena.Check(Hexes.GetRings().IsEmpty(), TEXT("o anel some a 9 m"));
		}
		Arena.Reset(FVector(0.0, 900.0, 0.0));
		Hexes.Shake(Chief, FVector(0.0, -200.0, 0.0), 18.0);
		Arena.Run(1.0);
		Arena.Check(Lost(Arena) == 0.0, TEXT("a mais de 9 m, o anel não chega"));
	}
	return true;
}

#endif
