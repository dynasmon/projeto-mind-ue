#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/MindWeight.h"
#include "Combat/MindDummy.h"
#include "Combat/MindTarget.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/MindWeaponData.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"

namespace
{
	const TCHAR* SwordIds[] = { TEXT("sword_1m"), TEXT("sword_2m"), TEXT("sword_heavy") };
	const TCHAR* AllIds[] = { TEXT("sword_1m"), TEXT("sword_2m"), TEXT("sword_heavy"), TEXT("staff"), TEXT("ring"), TEXT("glove") };

	/** Tudo o que uma arma faz com um clipe de golpe. */
	TArray<const FMindAttack*> GetAttacks(const UMindWeaponData& Weapon)
	{
		TArray<const FMindAttack*> Attacks;
		for (const TArray<FMindAttack>* List : { &Weapon.Combo, &Weapon.Skills })
		{
			for (const FMindAttack& Attack : *List)
			{
				Attacks.Add(&Attack);
			}
		}
		for (const TOptional<FMindAttack>* Attack : { &Weapon.Starter, &Weapon.Launcher, &Weapon.Spin, &Weapon.Wave })
		{
			if (Attack->IsSet())
			{
				Attacks.Add(&Attack->GetValue());
			}
		}
		return Attacks;
	}

	/** Os ossos que o peso mexe, e os que ele não pode mexer. */
	struct FBody
	{
		explicit FBody(const AMindHero& Hero)
			: Pelvis(Read(Hero, TEXT("pelvis")).GetTranslation())
			, Feet{ Read(Hero, TEXT("foot_l")).GetTranslation(), Read(Hero, TEXT("foot_r")).GetTranslation() }
			, Chest(Read(Hero, TEXT("spine_03")).GetRotation())
			, Blade(Read(Hero, TEXT("weapon_r")).GetRotation())
		{
		}

		static FTransform Read(const AMindHero& Hero, FName Bone) { return Hero.GetMesh()->GetSocketTransform(Bone, RTS_Component); }

		FVector Pelvis;
		FVector Feet[2];
		FQuat Chest;
		FQuat Blade;
	};

	/** O mesmo pedido, com e sem peso, quadro a quadro. */
	TArray<FBody> Film(FMindArena& Arena, bool bWeight, double Seconds, TFunctionRef<void(UMindHeroAnim&)> Ask)
	{
		UMindHeroAnim& Anim = *Arena.Hero->Anim();
		Anim.bWeight = bWeight;
		Arena.Reset();
		Arena.Run(1.5);
		Ask(Anim);
		TArray<FBody> Frames;
		for (int32 Left = FMath::RoundToInt32(Seconds * Arena.Rate); Left > 0; --Left)
		{
			Arena.Step();
			Frames.Emplace(*Arena.Hero);
		}
		return Frames;
	}
}

/** O peso muda o jeito do golpe, nunca a hora: em qualquer arma o clipe chega ao impacto junto com o dano. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWeightTimingTest, "ProjetoMind.Peso.Hora", MindGameTestFlags)
bool FMindWeightTimingTest::RunTest(const FString&)
{
	double Last = 0.0;
	for (int32 Step = 1; Step <= 100; ++Step)
	{
		const double Now = MindWeight::Windup(Step / 100.0);
		TestTrue(TEXT("a preparação só anda para a frente, atrás do relógio até o fim"), Now > Last && Now <= Step / 100.0 + UE_DOUBLE_KINDA_SMALL_NUMBER);
		TestTrue(TEXT("sem saltos"), Now - Last < 0.03);
		Last = Now;
	}
	TestEqual(TEXT("começa junto com o relógio"), MindWeight::Windup(0.0), 0.0);
	TestEqual(TEXT("termina junto com o relógio"), MindWeight::Windup(1.0), 1.0, 1e-9);

	for (const double Rate : MindTestRates)
	{
		const double Frame = 1.0 / Rate;
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		UMindHeroAnim& Anim = *Hero.Anim();
		int32 Tried = 0;
		for (const TCHAR* Id : AllIds)
		{
			Hero.Equip(Id);
			for (const FMindAttack* Attack : GetAttacks(Hero.GetWeapon()))
			{
				Arena.Reset();
				const double Duration = Attack->Duration * Hero.GetWeapon().SpeedMult;
				const double Delay = Duration * Attack->HitFraction;
				Anim.PlayAttack(*Attack, Delay, Duration);
				double Time = 0.0;
				double Behind = 0.0;
				while (Anim.GetClipTime() < Attack->ClipHit - 0.004 && Time < 2.0)
				{
					Arena.Step();
					Time += Frame;
					if (Time < Delay)
					{
						Behind = FMath::Max(Behind, Time / Delay - (Anim.GetClipTime() - Attack->ClipFrom) / (Attack->ClipHit - Attack->ClipFrom));
					}
				}
				const FString Name = FString::Printf(TEXT("%s, %s"), Id, *Attack->Id.ToString());
				// o primeiro quadro que passa da hora, nem antes nem depois; os 4 ms de folga são do clipe, que pode andar mais devagar que o relógio
				Arena.Near(Time, Delay + Frame / 2.0, Frame / 2.0 + 0.005 * FMath::Max(1.0, Delay / (Attack->ClipHit - Attack->ClipFrom)), Name + TEXT(": a hora em que a lâmina chega"));
				Arena.Check(Behind > 0.10 || Delay * Rate < 3.0 || Attack->BodySpin != 0.0f, Name + TEXT(": arranca devagar"), FString::SanitizeFloat(Behind));
				++Tried;
			}
		}
		Arena.Check(Tried == 47, TEXT("todos os golpes das seis armas"), FString::FromInt(Tried));
	}
	return true;
}

/** O dano e a lâmina no mesmo instante, com o combate de verdade. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWeightHitTest, "ProjetoMind.Peso.Acerto", MindGameTestFlags)
bool FMindWeightHitTest::RunTest(const FString&)
{
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		AMindHero& Hero = *Arena.Hero;
		Arena.AddDummy(FVector(0.0, -230.0, 0.0), 100000);
		for (const TCHAR* Id : SwordIds)
		{
			Hero.Equip(Id);
			Arena.Reset();
			Arena.Run(1.5);
			int32 HitAt = 0;
			int32 BladeAt = 0;
			for (int32 Step = 1; Step < Rate && (!HitAt || !BladeAt); ++Step)
			{
				if (Step == 1)
				{
					Hero.Combat().PressAttack();
				}
				Arena.Step();
				HitAt = !HitAt && !Arena.Hits.IsEmpty() ? Step : HitAt;
				BladeAt = !BladeAt && Hero.Anim()->GetClipTime() >= Hero.GetWeapon().Combo[0].ClipHit - 0.004 && Hero.Anim()->IsAttacking() ? Step : BladeAt;
			}
			Arena.Check(HitAt > 0 && BladeAt > 0 && FMath::Abs(HitAt - BladeAt) <= 1, FString::Printf(TEXT("a lâmina e o dano chegam juntos: %s"), Id), FString::Printf(TEXT("dano no quadro %d, lâmina no %d"), HitAt, BladeAt));
		}
	}
	return true;
}

/** Num pouso as pernas cedem e os pés ficam; num golpe pesado o tronco e a lâmina passam do ponto e assentam. Igual em qualquer taxa. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWeightBodyTest, "ProjetoMind.Peso.Corpo", MindGameTestFlags)
bool FMindWeightBodyTest::RunTest(const FString&)
{
	TArray<double> Dips, Leans, Drags;
	for (const double Rate : MindTestRates)
	{
		FMindArena Arena(*this, Rate);
		Arena.Hero->Equip(TEXT("sword_heavy"));
		const auto Angle = [](const FQuat& A, const FQuat& B) { return FMath::RadiansToDegrees(A.AngularDistance(B)); };

		const auto Land = [](UMindHeroAnim& Anim) { Anim.PlayLanding(1500.0); };
		const TArray<FBody> Light = Film(Arena, false, 1.4, Land);
		const TArray<FBody> Heavy = Film(Arena, true, 1.4, Land);
		double Dip = 0.0;
		double Slip = 0.0;
		for (int32 Index = 0; Index < Light.Num(); ++Index)
		{
			Dip = FMath::Max(Dip, Light[Index].Pelvis.Z - Heavy[Index].Pelvis.Z);
			Slip = FMath::Max3(Slip, FVector::Dist(Light[Index].Feet[0], Heavy[Index].Feet[0]), FVector::Dist(Light[Index].Feet[1], Heavy[Index].Feet[1]));
		}
		Arena.Check(Dip > 6.0 && Dip < 16.0, TEXT("o quadril cede no pouso"), FString::Printf(TEXT("%.1f cm"), Dip));
		Arena.Check(Slip < 1.5, TEXT("os pés não saem do lugar"), FString::Printf(TEXT("%.2f cm"), Slip));
		Arena.Check(FVector::Dist(Light.Last().Pelvis, Heavy.Last().Pelvis) < 0.5, TEXT("o quadril volta"), FString::Printf(TEXT("%.2f cm"), FVector::Dist(Light.Last().Pelvis, Heavy.Last().Pelvis)));
		Dips.Add(Dip);

		const auto Strike = [&](UMindHeroAnim& Anim)
		{
			const FMindAttack& Attack = Arena.Hero->GetWeapon().Combo[2];
			const double Duration = Attack.Duration * Arena.Hero->GetWeapon().SpeedMult;
			Anim.PlayAttack(Attack, Duration * Attack.HitFraction, Duration);
		};
		const TArray<FBody> Before = Film(Arena, false, 1.6, Strike);
		const TArray<FBody> After = Film(Arena, true, 1.6, Strike);
		double LeanBy = 0.0;
		double DragBy = 0.0;
		for (int32 Index = 0; Index < Before.Num(); ++Index)
		{
			LeanBy = FMath::Max(LeanBy, Angle(Before[Index].Chest, After[Index].Chest));
			DragBy = FMath::Max(DragBy, Angle(Before[Index].Blade, After[Index].Blade));
		}
		Arena.Check(LeanBy > 5.0 && LeanBy < 30.0, TEXT("o tronco leva o golpe adiante"), FString::Printf(TEXT("%.1f graus"), LeanBy));
		Arena.Check(Angle(Before.Last().Chest, After.Last().Chest) < 0.6 && Angle(Before.Last().Blade, After.Last().Blade) < 1.0, TEXT("e assenta no fim"),
			FString::Printf(TEXT("tronco %.2f, lâmina %.2f graus"), Angle(Before.Last().Chest, After.Last().Chest), Angle(Before.Last().Blade, After.Last().Blade)));
		Leans.Add(LeanBy);
		Drags.Add(DragBy);
		Arena.Hero->Anim()->bWeight = true;
	}
	const auto Tell = [](const TArray<double>& Values) { return FString::JoinBy(Values, TEXT(", "), [](double Value) { return FString::Printf(TEXT("%.1f"), Value); }); };
	AddInfo(FString::Printf(TEXT("valores a 30, 60, 144 e 240 quadros por segundo: quadril %s cm; tronco %s graus; lâmina %s graus"), *Tell(Dips), *Tell(Leans), *Tell(Drags)));
	TestTrue(TEXT("o pouso cede o mesmo tanto em qualquer taxa de quadros"), FMath::Max(Dips) - FMath::Min(Dips) < 1.6);
	return true;
}

#endif
