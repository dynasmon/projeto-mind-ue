#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Core/MindMatch.h"
#include "Core/MindOptions.h"
#include "Core/MindScore.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Engine/Texture2D.h"
#include "Horde/MindHorde.h"
#include "Misc/ScopeExit.h"
#include "Player/MindHero.h"
#include "UI/MindArsenal.h"
#include "UI/MindDeck.h"
#include "UI/MindInk.h"
#include "UI/MindMenu.h"
#include "UI/MindMenuView.h"

namespace
{
	/** Um menu que só anota o que foi escolhido e o que tocou. */
	struct FTracked
	{
		FMindMenu Menu;
		TArray<TPair<EMindChoice, int32>> Chosen;
		TArray<FName> Sounds;

		FTracked()
		{
			Menu.OnChosen = [this](EMindChoice Choice, int32 Value) { Chosen.Add({ Choice, Value }); };
			Menu.OnSound = [this](FName Sound) { Sounds.Add(Sound); };
		}

		TArray<EMindChoice> GetChoices() const
		{
			TArray<EMindChoice> Out;
			for (const FMindMenuItem& Item : Menu.GetItems())
			{
				Out.Add(Item.Choice);
			}
			return Out;
		}

		bool Last(EMindChoice Choice, int32 Value) const { return Chosen.Num() && Chosen.Last() == TPair<EMindChoice, int32>(Choice, Value); }
	};
}

/** Setas, confirmar, voltar e mouse em cada tela. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindMenuTest, "ProjetoMind.Tela.Menus", MindGameTestFlags)
bool FMindMenuTest::RunTest(const FString&)
{
	using enum EMindChoice;
	{
		FTracked Pause;
		Pause.Menu.Open(EMindMenu::Pause, true);
		TestTrue(TEXT("a pausa tem cinco opções"), Pause.GetChoices() == TArray<EMindChoice>{ Resume, Options, Again, Main, Quit });
		TestEqual(TEXT("na luta, recomeçar"), Pause.Menu.GetItems()[2].Label, FString(TEXT("Recomeçar")));
		TestTrue(TEXT("a primeira vem marcada"), Pause.Menu.GetMarked().Choice == Resume);
		Pause.Menu.Move(0, -1);
		TestTrue(TEXT("para cima da primeira é a última"), Pause.Menu.GetMarked().Choice == Quit);
		Pause.Menu.Move(0, 1);
		Pause.Menu.Move(0, 1);
		Pause.Menu.Move(0, 1);
		Pause.Menu.Accept();
		TestTrue(TEXT("confirma a marcada"), Pause.Last(Again, 0));
		Pause.Menu.Back();
		TestTrue(TEXT("voltar da pausa é continuar"), Pause.Last(Resume, 0));
		TestTrue(TEXT("cada passo tem som"), Pause.Sounds == TArray<FName>{ TEXT("ui_move"), TEXT("ui_move"), TEXT("ui_move"), TEXT("ui_move"), TEXT("ui_accept"), TEXT("ui_back") });
		Pause.Menu.Open(EMindMenu::Pause, false);
		TestEqual(TEXT("no treino, reiniciar o treino"), Pause.Menu.GetItems()[2].Label, FString(TEXT("Reiniciar treino")));
	}
	{
		FTracked First;
		First.Menu.Open(EMindMenu::Main);
		TestTrue(TEXT("a primeira tela abre em jogar"), First.GetChoices() == TArray<EMindChoice>{ Gates, Practice, Options, Credits, Quit } && First.Menu.GetMarked().Choice == Gates);
		First.Menu.Back();
		TestTrue(TEXT("e não há para onde voltar"), First.Menu.GetKind() == EMindMenu::Main && First.Chosen.IsEmpty());
		First.Menu.Move(0, 1);
		First.Menu.Accept();
		TestTrue(TEXT("o treino começa com o som da partida"), First.Last(Practice, 0) && First.Sounds.Last() == TEXT("ui_start"));
	}
	{
		// a escolha do portão sozinha
		FTracked Gate;
		Gate.Menu.OpenGates(1);
		TestEqual(TEXT("abre no último portão lutado"), Gate.Menu.GetGate(), 1);
		Gate.Menu.Move(-1, 0);
		Gate.Menu.Move(-1, 0);
		TestEqual(TEXT("dá a volta nos quatro"), Gate.Menu.GetGate(), 3);
		Gate.Menu.Move(0, 1);
		TestTrue(TEXT("abaixo dos portões fica a classe"), Gate.Menu.GetMarked().Choice == Class);
		TestEqual(TEXT("o portão continua escolhido"), Gate.Menu.GetGate(), 3);
		Gate.Menu.Move(1, 0);
		TestTrue(TEXT("para o lado, a outra classe"), Gate.Last(Class, 1));
		Gate.Menu.Move(0, 1);
		TestTrue(TEXT("depois dela, a arma"), Gate.Menu.GetMarked().Choice == Weapon);
		Gate.Menu.Move(-1, 0);
		TestTrue(TEXT("para a esquerda, a arma anterior"), Gate.Last(Weapon, -1));
		Gate.Menu.Accept();
		TestTrue(TEXT("confirmar passa para a próxima"), Gate.Last(Weapon, 1));
		Gate.Menu.Move(0, 1);
		TestTrue(TEXT("e por último voltar"), Gate.Menu.GetMarked().Choice == Back);
		Gate.Menu.Move(0, 1);
		TestTrue(TEXT("de onde se desce para o mesmo portão"), Gate.Menu.GetMarked().Choice == Fight && Gate.Menu.GetMarked().Value == 3);
		Gate.Menu.Accept();
		TestTrue(TEXT("confirmar um portão começa a luta nele"), Gate.Last(Fight, 3) && Gate.Sounds.Last() == TEXT("ui_start"));
		Gate.Menu.Back();
		TestTrue(TEXT("sem tela embaixo, voltar devolve o jogo"), Gate.Last(Resume, 0));
	}
	for (const EMindMenu Under : { EMindMenu::Main, EMindMenu::Result })
	{
		// por cima de outra tela
		FTracked Over;
		Over.Menu.Open(Under, true);
		while (Over.Menu.GetMarked().Choice != Gates)
		{
			Over.Menu.Move(0, 1);
		}
		const TArray<EMindChoice> Before = Over.GetChoices();
		Over.Menu.OpenGates(2);
		TestTrue(TEXT("a escolha cobre a tela de baixo"), Over.Menu.GetKind() == EMindMenu::Gates && Over.Menu.GetGate() == 2);
		const int32 Told = Over.Chosen.Num();
		Over.Menu.Back();
		TestTrue(TEXT("voltar mostra de novo a de baixo, com a mesma opção marcada"), Over.Menu.GetKind() == Under && Over.GetChoices() == Before && Over.Menu.GetMarked().Choice == Gates);
		TestTrue(TEXT("e só avisa que voltou"), Over.Chosen.Num() == Told + 1 && Over.Last(Back, 0));
	}
	{
		FTracked Result;
		Result.Menu.Open(EMindMenu::Result);
		TestTrue(TEXT("o resultado abre em lutar de novo"), Result.GetChoices() == TArray<EMindChoice>{ Again, Gates, Main } && Result.Menu.GetMarked().Choice == Again);
		Result.Menu.Back();
		TestTrue(TEXT("e não se fecha com voltar"), Result.Menu.GetKind() == EMindMenu::Result && Result.Chosen.IsEmpty());
		Result.Menu.Close();
		TestFalse(TEXT("fechado"), Result.Menu.IsOpen());
	}
	{
		FTracked Mouse;
		Mouse.Menu.OpenGates(0);
		for (int32 I = 0; I < Mouse.Menu.GetItems().Num(); ++I)
		{
			Mouse.Menu.GetItems()[I].Area = FBox2D(FVector2D(I * 100.0, 0.0), FVector2D(I * 100.0 + 80.0, 50.0));
		}
		Mouse.Menu.Point(FVector2D(240.0, 20.0));
		TestEqual(TEXT("o mouse marca onde está"), Mouse.Menu.GetGate(), 2);
		Mouse.Menu.Point(FVector2D(190.0, 20.0));
		TestFalse(TEXT("entre as opções o clique não pega em nada"), Mouse.Menu.Click(FVector2D(190.0, 20.0)));
		TestTrue(TEXT("e nada muda"), Mouse.Menu.GetGate() == 2 && Mouse.Chosen.IsEmpty());
		Mouse.Menu.Click(FVector2D(420.0, 20.0));
		TestTrue(TEXT("clicar na classe troca de classe"), Mouse.Last(Class, -1));
		Mouse.Menu.Click(FVector2D(510.0, 20.0));
		TestTrue(TEXT("na metade esquerda da arma, a anterior"), Mouse.Last(Weapon, -1));
		Mouse.Menu.Click(FVector2D(570.0, 20.0));
		TestTrue(TEXT("na direita, a próxima"), Mouse.Last(Weapon, 1));
		Mouse.Menu.Click(FVector2D(110.0, 20.0));
		TestTrue(TEXT("clicar num portão começa a luta"), Mouse.Last(Fight, 1));
	}
	return true;
}

/** test_estados: as roupas trocam. Cada escolha do arsenal muda o herói na hora, fica guardada e vale na próxima vez. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindArsenalTest, "ProjetoMind.Tela.Arsenal", MindGameTestFlags)
bool FMindArsenalTest::RunTest(const FString&)
{
	MindOptions::Forget();
	ON_SCOPE_EXIT { MindOptions::Forget(); };
	const auto Seen = [](const AMindHero& Hero)
	{
		TArray<FString> Names;
		for (const USkeletalMeshComponent* Part : Hero.Wardrobe)
		{
			if (Part->IsVisible())
			{
				Names.Add(Part->GetName());
			}
		}
		Names.Sort();
		return FString::Join(Names, TEXT(" "));
	};
	FString Chosen;
	{
		FMindArena Arena(*this, 60.0);
		AMindHero& Hero = *Arena.Hero;
		const FString First = Seen(Hero);
		int32 Rows = 0;
		for (const FMindMenuItem& Item : MindArsenal::Make(Hero, 1))
		{
			if (!Item.Row)
			{
				continue;
			}
			++Rows;
			const FString Start = Seen(Hero);
			TSet<FString> Outfits;
			for (int32 Left = Item.Row->Names.Num(); Left > 0; --Left)
			{
				const FString Before = MindOptions::Write();
				Outfits.Add(Seen(Hero));
				Arena.Check(Hero.Parts.Num() > 6, Item.Label + TEXT(": o corpo continua inteiro"), Seen(Hero));
				Item.Row->Nudge(1);
				TestNotEqual(Item.Label + TEXT(": a escolha fica guardada"), MindOptions::Write(), Before);
			}
			TestEqual(Item.Label + TEXT(": cada opção mostra outra coisa"), Outfits.Num(), Item.Row->Names.Num());
			TestEqual(Item.Label + TEXT(": e dá a volta"), Seen(Hero), Start);
			Item.Row->Nudge(-1);
		}
		TestEqual(TEXT("cabelo, peito, pernas, pés e mãos"), Rows, 5);
		Chosen = Seen(Hero);
		TestNotEqual(TEXT("a última de cada"), Chosen, First);

		const UMindCatalog& Pictures = MindData::Catalog(TEXT("Ui"));
		for (const EMindHeroClass Class : { EMindHeroClass::Warrior, EMindHeroClass::Mage })
		{
			Hero.SetHeroClass(Class);
			const TArray<FMindMenuItem> Items = MindArsenal::Make(Hero, 0);
			TestEqual(TEXT("duas classes, três armas, as pistolas do Guerreiro e voltar"), Items.Num(), Class == EMindHeroClass::Warrior ? 7 : 6);
			for (const FMindMenuItem& Item : Items)
			{
				const TOptional<FMindArsenalNote> Note = MindArsenal::Describe(Hero, Item);
				TestEqual(Item.Label + TEXT(": tem ficha"), Note.IsSet(), Item.Choice != EMindChoice::Back);
				if (!Note)
				{
					continue;
				}
				TestFalse(Item.Label + TEXT(": com texto"), Note->Title.IsEmpty() || Note->Text.IsEmpty());
				TestTrue(Item.Label + TEXT(": quatro barras de 0 a 1"), Note->Bars.Num() == 4 && !Note->Bars.ContainsByPredicate([](double Bar) { return Bar < 0.0 || Bar > 1.0; }));
				for (int32 I = 0; Note->Spells && I < 4; ++I)
				{
					TestFalse(Item.Label + TEXT(": nome da habilidade"), MindArsenal::GetSkillName(*Note->Spells, I).IsEmpty());
					TestNotNull(*(Item.Label + TEXT(": ícone ") + MindArsenal::GetSkillIcon(*Note->Spells, I).ToString()), Pictures.Find<UTexture2D>(MindArsenal::GetSkillIcon(*Note->Spells, I)));
				}
				TestEqual(Item.Label + TEXT(": só a arma na mão vem marcada"), Item.bFirst, Item.Choice == EMindChoice::Equip && Hero.GetArsenal()[Item.Value] == Hero.GetWeapon().Id);
			}
		}
	}
	// outra sessão, com as mesmas opções
	FMindArena Again(*this, 60.0);
	TestEqual(TEXT("o herói nasce com a roupa escolhida"), Seen(*Again.Hero), Chosen);
	return true;
}

/** O resultado conta a partida que acabou, e os avisos dela não passam para a próxima. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindResultTest, "ProjetoMind.Tela.Resultado", MindGameTestFlags)
bool FMindResultTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0, false);
	AMindHero& Hero = *Arena.Hero;
	UMindMatch& Match = UMindMatch::Get(Arena.World());
	UMindHorde& Horde = UMindHorde::Get(Arena.World());
	UMindScore& Score = UMindScore::Get(Arena.World());
	Match.Setup(Hero);
	const TSharedRef<FMindDeck> Deck = MakeShared<FMindDeck>(Hero);
	Deck->Listen();
	Match.Fight(1, 7);
	Arena.RunUntil([&] { return Horde.GetWave() == 1; }, 12.0);
	Arena.Check(Deck->GetSpeech() == TEXT("Horda I"), TEXT("a onda é anunciada"), Deck->GetSpeech());
	for (int32 Left = 60 * 3; Left > 0; --Left)
	{
		Deck->Advance(1.0 / 60.0);
	}
	Arena.Check(Deck->GetSpeech().IsEmpty(), TEXT("e o anúncio some"), Deck->GetSpeech());

	Score.Kills = 12;
	Score.Damage = 3456;
	Score.Evades = 3;
	Score.BestRank = 6;
	Score.Time = 125.4;
	Hero.Invulnerable = 0.0;
	Arena.Step();
	Hero.TakeHit(9999.0, EMindHitKind::Heavy, Hero.GetFeet() - FVector(0.0, 100.0, 0.0), 0.0);
	Arena.Check(Deck->GetSpeech() == TEXT("Você caiu"), TEXT("a queda é anunciada"), Deck->GetSpeech());
	const TArray<FMindTally> Tallies = FMindMenuView::ReadResult(Hero);
	const auto Read = [&](const TCHAR* Name) { return Tallies.FindByPredicate([&](const FMindTally& Tally) { return Tally.Name == Name; })->Value; };
	TestEqual(TEXT("ondas"), Read(TEXT("Hordas vencidas")), FString(TEXT("0 de 6")));
	TestEqual(TEXT("tempo"), Read(TEXT("Tempo")), FString(TEXT("2:05")));
	TestEqual(TEXT("abates"), Read(TEXT("Inimigos abatidos")), FString(TEXT("12")));
	TestEqual(TEXT("dano"), Read(TEXT("Dano causado")), FString(TEXT("3456")));
	TestEqual(TEXT("esquivas"), Read(TEXT("Esquivas no último instante")), FString(TEXT("3")));
	TestEqual(TEXT("estilo"), Read(TEXT("Melhor estilo")), FString(TEXT("SS")));
	TestEqual(TEXT("vida perdida"), Read(TEXT("Dano sofrido")), FString::FromInt(Score.Hurt));

	Match.FightAgain();
	Arena.Check(Deck->GetSpeech().IsEmpty(), TEXT("recomeçar apaga o aviso da queda"), Deck->GetSpeech());
	TestEqual(TEXT("sem estilo, um traço"), FMindMenuView::ReadResult(Hero)[5].Value, FString(TEXT("—")));

	TestEqual(TEXT("casa decimal com vírgula"), MindInk::Decimal(3.24), FString(TEXT("3,2")));
	TestEqual(TEXT("relógio"), MindInk::Clock(59.99), FString(TEXT("0:59")));
	return true;
}

#endif
