#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindDummy.h"
#include "Combat/MindTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindHitStop.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "Fx/MindBladeTrail.h"
#include "GameFramework/WorldSettings.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"

namespace
{
	int32 Damage(const FMindArena& Arena, int32 Base)
	{
		FMindAttack Attack;
		Attack.Damage = Base;
		return Arena.Hero->GetWeapon().GetDamage(Attack);
	}

	FString Kinds(const FMindArena& Arena)
	{
		return FString::JoinBy(Arena.Hits, TEXT(", "), [](const FMindHit& Hit) { return FString::Printf(TEXT("%s %d"), *UEnum::GetDisplayValueAsText(Hit.Kind).ToString(), Hit.Damage); });
	}
}

/** test_combo */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindComboTest, "ProjetoMind.Espada.Combo", MindGameTestFlags)
bool FMindComboTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		UMindTarget& Target = Arena.AddDummy(FVector(0.0, -280.0, 0.0), 1000).GetTarget();
		const UMindWeaponData& Sword = Hero.GetWeapon();
		Arena.Check(Sword.Id == TEXT("sword_2m"), TEXT("começa com a espada de 2 m"));

		// o golpe acerta no tempo dele, e não antes
		const double Delay = Sword.Combo[0].Duration * Sword.SpeedMult * Sword.Combo[0].HitFraction;
		Hero.Combat().PressAttack();
		double Waited = 0.0;
		while (Arena.Hits.IsEmpty() && Waited < 0.3)
		{
			Arena.Step();
			Waited += 1.0 / Rate;
		}
		Arena.Near(Waited, Delay, 1.0 / Rate, TEXT("espera até o primeiro acerto"));
		Arena.Check(Arena.Hits.Num() == 1 && Arena.Hits[0].Damage == Damage(Arena, 22.0), TEXT("dano do golpe 1"), Kinds(Arena));

		// apertar durante o golpe guarda o próximo; o combo de três sai inteiro
		Hero.Combat().PressAttack();
		Arena.Run(0.35);
		Hero.Combat().PressAttack();
		Arena.Run(0.5);
		Arena.Check(Arena.Hits.Num() == 3, TEXT("combo de três golpes"), Kinds(Arena));
		if (Arena.Hits.Num() == 3)
		{
			Arena.Check(Arena.Hits[1].Damage == Damage(Arena, 26.0), TEXT("dano do golpe 2"), Kinds(Arena));
			Arena.Check(Arena.Hits[2].Kind == EMindHitKind::Heavy && Arena.Hits[2].Damage == Damage(Arena, 44.0), TEXT("o terceiro golpe é pesado"), Kinds(Arena));
		}
		Arena.Check(Hero.Combat().GetCombo() == 3, TEXT("contador de acertos"), FString::FromInt(Hero.Combat().GetCombo()));
		Arena.Check(Target.Hp == 1000 - Damage(Arena, 22.0) - Damage(Arena, 26.0) - Damage(Arena, 44.0), TEXT("o boneco perdeu a vida certa"), FString::FromInt(Target.Hp));

		// depois da pausa, o combo recomeça do primeiro golpe
		Arena.Run(1.2);
		Arena.Hits.Reset();
		Hero.Combat().PressAttack();
		Arena.Run(0.2);
		Arena.Check(Arena.Hits.Num() == 1 && Arena.Hits[0].Attack == Sword.Combo[0].Id, TEXT("o combo recomeça depois da pausa"), Kinds(Arena));

		// segurar o ritmo: em dois segundos sai o mesmo número de golpes em qualquer taxa de quadros
		Arena.Reset();
		Arena.Run(1.3);
		Target.Restore();
		Arena.Hits.Reset();
		for (int32 Left = FMath::RoundToInt32(2.0 * Rate); Left > 0; --Left)
		{
			Hero.Combat().PressAttack();
			Arena.Step();
		}
		Arena.Check(Arena.Hits.Num() == 9, TEXT("golpes em 2 s com o botão repetido"), FString::FromInt(Arena.Hits.Num()));
	}
	return true;
}

/** Iniciador depois da esquiva, habilidades da espada e recarga delas. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSkillsTest, "ProjetoMind.Espada.Habilidades", MindGameTestFlags)
bool FMindSkillsTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		UMindTarget& Target = Arena.AddDummy(FVector(0.0, -760.0, 0.0), 1000).GetTarget();

		// esquiva e golpe: o iniciador lança o alvo
		Hero.PressDash();
		Arena.Run(0.2);
		Hero.Combat().PressAttack();
		Arena.Run(0.2);
		Arena.Check(Arena.Hits.Num() == 1 && Arena.Hits[0].Kind == EMindHitKind::Starter, TEXT("iniciador depois da esquiva"), Kinds(Arena));
		Arena.Check(Target.Height > 5.0, TEXT("o iniciador lança o alvo"), FString::SanitizeFloat(Target.Height));
		// avança até perto do alvo sem entrar nele
		Arena.Check(FVector::Dist2D(Hero.GetFeet(), Target.GetFeet()) > 90.0, TEXT("o avanço não atravessa o alvo"), FString::SanitizeFloat(FVector::Dist2D(Hero.GetFeet(), Target.GetFeet())));

		// Ascensão
		Arena.Reset(FVector(0.0, -500.0, 0.0));
		Target.Restore();
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(0.3);
		Arena.Check(Target.Height > 40.0, TEXT("a Ascensão lança o boneco"), FString::SanitizeFloat(Target.Height));
		Arena.Near(Hero.Combat().GetCooldown(EMindSkill::Launcher), 3.2 - 0.3, 1.5 / Rate, TEXT("recarga da Ascensão"));
		int32 Denied = 0;
		Hero.Combat().OnSkillDenied.AddLambda([&](EMindSkill) { ++Denied; });
		const int32 Before = Arena.Hits.Num();
		Hero.Combat().PressSkill(EMindSkill::Launcher);
		Arena.Run(0.5);
		Arena.Check(Denied == 1 && Arena.Hits.Num() == Before, TEXT("habilidade em recarga não sai"), Kinds(Arena));

		// Ciclone: todos em volta, inclusive atrás
		for (const FVector& Place : { FVector(-3000.0, -200.0, 0.0), FVector(-3200.0, 100.0, 0.0), FVector(-2800.0, 100.0, 0.0) })
		{
			Arena.AddDummy(Place);
		}
		Arena.Reset(FVector(-3000.0, 0.0, 0.0));
		Hero.Combat().PressSkill(EMindSkill::Spin);
		Arena.Run(0.4);
		Arena.Check(Arena.Hits.Num() == 3, TEXT("o Ciclone acerta todos em volta"), Kinds(Arena));
	}
	return true;
}

/** Golpes no ar: os quatro primeiros sustentam o corpo; depois ele cai mesmo golpeando. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindAirComboTest, "ProjetoMind.Espada.NoAr", MindGameTestFlags)
bool FMindAirComboTest::RunTest(const FString&)
{
	TArray<double> Times;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Hero.PressJump();
		Arena.Run(0.35);
		double Air = 0.35;
		while (!Hero.Movement().IsMovingOnGround() && Air < 8.0)
		{
			Hero.Combat().PressAttack();
			Arena.Step();
			Air += 1.0 / Rate;
		}
		Times.Add(Air);
		Arena.Check(Air > 1.3 && Air < 3.5, TEXT("golpear sustenta, mas não para sempre"), FString::SanitizeFloat(Air));
	}
	AddInfo(FString::Printf(TEXT("tempo no ar golpeando, valores em segundos a 30, 60, 144 e 240 quadros por segundo: %s"), *FString::JoinBy(Times, TEXT(", "), [](double Value) { return FString::Printf(TEXT("%.2f"), Value); })));
	TestTrue(TEXT("o tempo no ar não muda com a taxa de quadros"), FMath::Max(Times) - FMath::Min(Times) < 0.12);
	return true;
}

/** test_mira */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindAimTest, "ProjetoMind.Espada.Mira", MindGameTestFlags)
bool FMindAimTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0);
	AMindHero& Hero = *Arena.Hero;
	const UMindTarget* Dummies[] = { &Arena.AddDummy(FVector(-90.0, -300.0, 0.0)).GetTarget(), &Arena.AddDummy(FVector(90.0, -300.0, 0.0)).GetTarget() };
	const auto Slash = [&](double Aim)
	{
		Arena.Reset(FVector::ZeroVector, Aim);
		Hero.Combat().PressAttack();
		Arena.Step();
		return Hero.GetActorRotation().Yaw;
	};
	const auto Off = [](double A, double B) { return FMath::Abs(FMath::FindDeltaAngleDegrees(A, B)); };
	const auto To = [&](int32 Index) { return MindMath::YawOf(Dummies[Index]->GetFeet()); };
	// os dois cabem no cone; vence o mais alinhado com a câmera
	Arena.Near(Off(Slash(-100.0), To(0)), 0.0, 3.0, TEXT("escolhe o boneco da esquerda"));
	Arena.Near(Off(Slash(-80.0), To(1)), 0.0, 3.0, TEXT("escolhe o boneco da direita"));
	Arena.Near(Off(Slash(90.0), 90.0), 0.0, 0.5, TEXT("sem alvo no cone, segue a câmera"));
	Arena.Reset(FVector(0.0, 3000.0, 0.0), -60.0);
	Hero.Combat().PressAttack();
	Arena.Step();
	Arena.Near(Off(Hero.GetActorRotation().Yaw, -60.0), 0.0, 0.5, TEXT("sem alvo perto, segue a câmera"));
	return true;
}

/** test_rastro: o rastro sai da ponta da lâmina que está na tela; o Ciclone varre a volta inteira num sentido só. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindTrailTest, "ProjetoMind.Espada.Rastro", MindGameTestFlags)
bool FMindTrailTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		for (const TCHAR* Id : { TEXT("sword_1m"), TEXT("sword_heavy"), TEXT("sword_2m") })
		{
			Hero.Equip(Id);
			const auto Tip = [&]
			{
				const FTransform Blade = Hero.HandWeapon->GetComponentTransform();
				return Blade.TransformPosition(FVector(0.0, 0.0, Hero.GetBladeReach()));
			};

			// andando de lado, para o rastro atrasado aparecer
			Arena.Reset();
			Arena.Hold(0.0, 1.0);
			Hero.Combat().PressAttack();
			int32 Drawn = 0;
			double Worst = 0.0;
			int32 LastCount = 0;
			for (int32 Left = FMath::RoundToInt32(0.3 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				const TArray<FVector> Edge = Hero.Trail->GetEdge();
				if (Edge.Num() > 1 && Hero.Trail->GetSampleCount() > LastCount)
				{
					++Drawn;
					// a fita passa 5 cm da ponta, vezes a largura do golpe
					Worst = FMath::Max(Worst, FVector::Dist(Edge.Last(), Tip()) - 5.0 * Hero.GetWeapon().Combo[0].TrailWidth);
				}
				LastCount = Hero.Trail->GetSampleCount();
			}
			Arena.Check(Drawn > 0 && Worst < 1.0, FString::Printf(TEXT("rastro colado na lâmina: %s"), Id), FString::Printf(TEXT("%.2f cm em %d quadros"), Worst, Drawn));

			// Ciclone
			Arena.Reset();
			Hero.Combat().PressSkill(EMindSkill::Spin);
			double Swept = 0.0;
			double Back = 0.0;
			FVector Last = FVector::ZeroVector;
			for (int32 Left = FMath::RoundToInt32(0.7 * Rate); Left > 0; --Left)
			{
				Arena.Step();
				if (!Hero.Anim()->IsAttacking() || Hero.Trail->GetSampleCount() == 0)
				{
					continue;
				}
				const FVector Arm = MindMath::Flat(Tip() - Hero.GetFeet());
				if (!Last.IsZero())
				{
					const double Turn = MindMath::Turn(MindMath::YawOf(Last), MindMath::YawOf(Arm));
					(Turn > 0.0 ? Swept : Back) += FMath::Abs(Turn);
				}
				Last = Arm;
			}
			if (Back > Swept)
			{
				Swap(Swept, Back);
			}
			Arena.Check(Swept > 320.0 && Back < 12.0, FString::Printf(TEXT("o Ciclone dá a volta num sentido só: %s"), Id), FString::Printf(TEXT("%.0f graus, %.0f de volta"), Swept, Back));
		}
	}
	return true;
}

/** test_bonecos e test_armas */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindDummyTest, "ProjetoMind.Espada.Bonecos", MindGameTestFlags)
bool FMindDummyTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		AMindDummy& Dummy = Arena.AddDummy(FVector(0.0, -250.0, 0.0), 250);
		UMindTarget& Target = Dummy.GetTarget();
		for (const TCHAR* Id : { TEXT("sword_1m"), TEXT("sword_heavy"), TEXT("sword_2m") })
		{
			Arena.Reset();
			Hero.Equip(Id);
			Target.Restore();
			Hero.Combat().PressAttack();
			Arena.Run(0.4);
			Arena.Check(Arena.Hits.Num() == 1 && Arena.Hits[0].Damage == Damage(Arena, 22.0), FString::Printf(TEXT("%s: dano do primeiro golpe"), Id), Kinds(Arena));
		}

		int32 Deaths = 0;
		Target.OnDied.AddLambda([&](UMindTarget&) { ++Deaths; });
		Target.Hp = 10;
		Arena.Reset();
		Hero.Combat().PressAttack();
		Arena.Run(0.3);
		Arena.Check(!Target.bAlive && Deaths == 1, TEXT("o boneco cai sem vida"), FString::FromInt(Target.Hp));
		Arena.Run(1.0);
		Arena.Check(Dummy.GetFall() > 0.9, TEXT("o boneco tomba"), FString::SanitizeFloat(Dummy.GetFall()));
		Arena.Run(1.7);
		Arena.Check(Target.bAlive && Target.Hp == Target.MaxHp && Dummy.GetFall() == 0.0, TEXT("reaparece de pé com a vida cheia"), FString::FromInt(Target.Hp));

		// golpe que cai reto do céu não empurra para lado nenhum: ainda assim o boneco tomba
		Target.Hp = 10;
		Target.Strike({ 50, EMindHitKind::Heavy, 0.0, Target.GetCenter(), FVector::DownVector });
		Arena.Run(1.2);
		Arena.Check(Dummy.GetFall() > 0.9, TEXT("tomba também com golpe vertical"), FString::SanitizeFloat(Dummy.GetFall()));
	}
	return true;
}

/** A pausa de impacto dura o mesmo tempo real em qualquer taxa de quadros. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindHitStopTest, "ProjetoMind.Espada.PausaDeImpacto", MindGameTestFlags)
bool FMindHitStopTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		UMindHitStop& Clock = *Arena.World().GetSubsystem<UMindHitStop>();
		for (const double Seconds : { 0.028, 0.07 })
		{
			Arena.Run(0.2);
			const double Before = Arena.World().GetTimeSeconds();
			Clock.Stop(Seconds);
			Arena.Run(0.2);
			const double Lost = 0.2 - (Arena.World().GetTimeSeconds() - Before);
			// parado, o tempo ainda anda a 5% da velocidade
			Arena.Near(Lost, Seconds * 0.95, 0.002, FString::Printf(TEXT("pausa de %.0f ms"), Seconds * 1000.0));
			Arena.Near(Arena.World().GetWorldSettings()->TimeDilation, 1.0, 1e-6, TEXT("o tempo volta ao normal"));
		}
	}
	return true;
}

#endif
