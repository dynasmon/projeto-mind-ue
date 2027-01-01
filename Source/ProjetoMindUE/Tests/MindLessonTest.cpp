#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindDummy.h"
#include "Combat/MindTarget.h"
#include "Core/MindLessons.h"
#include "Core/MindMatch.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "UI/MindLessonBoard.h"

namespace
{
	/** O treino com o herói entre dois bonecos, e os pedidos que o jogador faz. */
	struct FSchool
	{
		FMindArena Arena;
		UMindLessons& Lessons;
		/** O que cai, e o que aguenta a luta inteira. */
		AMindDummy* Weak = nullptr;
		AMindDummy* Tough = nullptr;

		explicit FSchool(FAutomationTestBase& Test) : Arena(Test, 60.0), Lessons(UMindLessons::Get(Arena.World()))
		{
			UMindMatch::Get(Arena.World()).Setup(*Arena.Hero);
			Lessons.Follow(*Arena.Hero);
			Weak = &Arena.AddDummy(FVector(-60.0, -170.0, 0.0));
			Tough = &Arena.AddDummy(FVector(70.0, -190.0, 0.0), 50000);
			UMindMatch::Get(Arena.World()).Practice();
		}

		FString GetLeft() const
		{
			TArray<FString> Left;
			for (const FMindTask& Task : Lessons.GetTasks())
			{
				if (!Lessons.IsDone(Task.Id))
				{
					Left.Add(Task.Id.ToString());
				}
			}
			return FString::Join(Left, TEXT(" "));
		}

		UMindCombat& Combat() const { return Arena.Hero->Combat(); }
		void Attack(double Then) { Combat().PressAttack(); Arena.Run(Then); }
		void Skill(EMindSkill Which, double Then) { Combat().PressSkill(Which); Arena.Run(Then); }
		/** Segura o botão secundário com a mira no boneco. */
		void Shoot(double Time)
		{
			AMindHero& Hero = *Arena.Hero;
			const FRotator Before = Hero.View;
			Combat().bTrigger = true;
			for (int32 Left = FMath::RoundToInt32(Time * Arena.Rate); Left > 0; --Left)
			{
				FVector Origin, Way;
				Hero.GetAim(Origin, Way);
				Hero.View = (Tough->GetTarget().GetCenter() - Origin).Rotation();
				Arena.Step();
			}
			Combat().bTrigger = false;
			Hero.View = Before;
		}
		void Starter() { Arena.Hero->PressDash(); Arena.Run(0.2); Attack(0.9); }
	};
}

/** test_treino: as lições das duas classes se cumprem jogando, e o painel as acompanha. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLessonTest, "ProjetoMind.Treino.Licoes", MindGameTestFlags)
bool FMindLessonTest::RunTest(const FString&)
{
	FSchool School(*this);
	FMindArena& Arena = School.Arena;
	AMindHero& Hero = *Arena.Hero;
	const TSharedRef<FMindLessonBoard> Board = MakeShared<FMindLessonBoard>(Hero);
	Board->Listen();
	TestEqual(TEXT("13 lições para o Guerreiro"), School.Lessons.GetTasks().Num(), 13);
	TestEqual(TEXT("o treino começa do zero"), School.Lessons.CountDone(), 0);
	TestTrue(TEXT("o painel mostra as quatro primeiras"), Board->GetShown() == TArray<FName>{ TEXT("move"), TEXT("combo"), TEXT("dash"), TEXT("starter") });

	Hero.Equip(TEXT("sword_2m"));
	Arena.Reset(FVector(0.0, 800.0, 0.0), 90.0);
	Arena.Hero->Movement().bWishRun = true;
	Arena.Hold(1.0);
	Arena.Run(1.2);
	TestTrue(TEXT("andar é explorar"), School.Lessons.IsDone(TEXT("move")));
	Board->Advance(0.1);
	TestTrue(TEXT("a cumprida fica riscada por um instante"), Board->GetShown()[0] == TEXT("move"));
	for (int32 Step = 0; Step < 120; ++Step)
	{
		Board->Advance(1.0 / 60.0);
	}
	TestTrue(TEXT("depois dá lugar à próxima"), Board->GetShown() == TArray<FName>{ TEXT("combo"), TEXT("dash"), TEXT("starter"), TEXT("shoot") });

	Arena.Reset(FVector(0.0, 800.0, 0.0));
	Hero.PressJump();
	Arena.Run(0.3);
	Hero.PressJump();
	Arena.Run(1.3);
	Arena.Reset(FVector(0.0, 300.0, 0.0));
	School.Starter();
	Arena.Reset();
	School.Attack(0.36);
	School.Attack(0.36);
	School.Attack(0.9);
	Arena.Reset();
	School.Skill(EMindSkill::Launcher, 0.35);
	School.Shoot(0.8);
	Arena.Run(1.2);
	Arena.Reset(FVector(0.0, 300.0, 0.0));
	School.Skill(EMindSkill::Wave, 1.0);
	Arena.Reset(FVector(FMindArena::WallX - 130.0, 900.0, 0.0), 0.0);
	Arena.Hold(1.0);
	Hero.PressJump();
	Arena.Run(0.5);
	Hero.PressJump();
	Arena.Hold(0.0);
	Arena.Run(1.0);
	for (const TCHAR* Id : { TEXT("move"), TEXT("combo"), TEXT("dash"), TEXT("starter"), TEXT("shoot"), TEXT("launch"), TEXT("juggle"), TEXT("wave"), TEXT("double"), TEXT("wall") })
	{
		TestTrue(FString::Printf(TEXT("%s, com um pedido só"), Id), School.Lessons.IsDone(Id));
	}
	// luta variada até o estilo S, com um boneco destruído e a barra cheia; `Reset` esvaziaria a barra
	for (int32 Round = 0; Round < 14 && !School.GetLeft().IsEmpty(); ++Round)
	{
		Hero.PlaceAt(FVector::ZeroVector, -90.0);
		School.Skill(EMindSkill::Launcher, 0.24);
		School.Attack(0.24);
		School.Skill(EMindSkill::Spin, 0.24);
		School.Attack(0.24);
		School.Attack(0.24);
		School.Skill(EMindSkill::Wave, 0.24);
		School.Attack(0.24);
		School.Shoot(0.45);
		if (School.Combat().IsSpecialFull())
		{
			School.Skill(EMindSkill::Special, 0.1);
			Arena.RunUntil([&] { return !School.Combat().IsInSpecial(); }, 8.0);
		}
	}
	TestEqual(TEXT("as 13 do Guerreiro podem ser cumpridas"), School.GetLeft(), FString());

	// o Mago tem as suas; as comuns já feitas continuam valendo
	Hero.SetHeroClass(EMindHeroClass::Mage);
	Arena.Run(0.2);
	TestEqual(TEXT("12 lições para o Mago"), School.Lessons.GetTasks().Num(), 12);
	TestEqual(TEXT("sobram as próprias do Mago"), School.GetLeft(), FString(TEXT("m_combo m_starter m_shoot m_area m_focus")));
	Board->Advance(0.1);
	TestTrue(TEXT("o painel troca para elas"), Board->GetShown() == TArray<FName>{ TEXT("m_combo"), TEXT("m_starter"), TEXT("m_shoot"), TEXT("m_area") });
	Hero.Equip(TEXT("staff"));
	Arena.Reset(FVector(0.0, 60.0, 0.0));
	for (int32 Round = 0; Round < 5; ++Round)
	{
		School.Attack(0.42);
	}
	Arena.Run(0.6);
	TestTrue(TEXT("o combo inteiro"), School.Lessons.IsDone(TEXT("m_combo")));
	School.Starter();
	TestTrue(TEXT("a magia iniciadora"), School.Lessons.IsDone(TEXT("m_starter")));
	Arena.Reset(FVector(0.0, 60.0, 0.0));
	School.Shoot(0.8);
	for (const TCHAR* Focus : { TEXT("ring"), TEXT("glove"), TEXT("staff") })
	{
		Hero.Equip(Focus);
		Arena.Reset(FVector(0.0, 60.0, 0.0));
		School.Attack(0.7);
		for (const EMindSkill Which : { EMindSkill::Launcher, EMindSkill::Spin, EMindSkill::Barrage, EMindSkill::Wave })
		{
			School.Skill(Which, 0.7);
		}
	}
	TestEqual(TEXT("as 12 do Mago podem ser cumpridas"), School.GetLeft(), FString());
	return true;
}

/** Fora do treino nada conta, e recomeçar o treino devolve todas. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLessonScopeTest, "ProjetoMind.Treino.Recomeco", MindGameTestFlags)
bool FMindLessonScopeTest::RunTest(const FString&)
{
	FSchool School(*this);
	int32 Told = 0;
	School.Lessons.OnDone.AddLambda([&](FName) { ++Told; });
	School.Starter();
	School.Starter();
	TestEqual(TEXT("cada lição avisa uma vez só"), Told, 2);
	UMindMatch::Get(School.Arena.World()).Fight(0, 3);
	TestEqual(TEXT("a luta apaga as lições"), School.Lessons.CountDone(), 0);
	School.Starter();
	TestEqual(TEXT("e nela nada conta"), School.Lessons.CountDone(), 0);
	UMindMatch::Get(School.Arena.World()).Practice();
	TestEqual(TEXT("o treino recomeça do zero"), School.Lessons.CountDone(), 0);
	School.Starter();
	TestEqual(TEXT("e volta a contar"), School.Lessons.CountDone(), 2);
	return true;
}

#endif
