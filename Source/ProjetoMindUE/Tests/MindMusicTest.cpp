#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/MindConductor.h"
#include "Audio/MindMusic.h"
#include "Core/MindMatch.h"
#include "Core/MindOptions.h"
#include "Core/MindScore.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Player/MindHero.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

namespace
{
	struct FMoment
	{
		double Time = 0.0;
		int32 Level = 0;
	};

	struct FPerformance
	{
		/** Cada troca de arranjo e cada impacto. */
		TArray<FMoment> Changes;
		TArray<FMoment> Surges;
		/** O maior erro na soma das partes: diferente de zero, há um buraco no volume. */
		double Gap = 0.0;

		FString Describe() const
		{
			FString Text = FString::Printf(TEXT("soma %.5f;"), Gap);
			for (const FMoment& Change : Changes)
			{
				Text += FString::Printf(TEXT(" %d aos %.3f"), Change.Level, Change.Time);
			}
			Text += TEXT("; impactos");
			for (const FMoment& Surge : Surges)
			{
				Text += FString::Printf(TEXT(" %d aos %.3f"), Surge.Level, Surge.Time);
			}
			return Text;
		}
	};

	/** Simula uma luta: até cada segundo do plano, ela pede aquele nível. */
	FPerformance Conduct(FMindConductor& Conductor, TArrayView<const FMoment> Plan, double Step = 1.0 / 60.0)
	{
		FPerformance Out;
		double Time = 0.0;
		Conductor.OnSurged.BindLambda([&](int32 Level) { Out.Surges.Add({ Time, Level }); });
		for (const FMoment& Part : Plan)
		{
			for (; Time < Part.Time; Time += Step)
			{
				const int32 Before = Conductor.GetLevel();
				Conductor.Advance(Time, Part.Level, Step);
				if (Conductor.GetLevel() != Before)
				{
					Out.Changes.Add({ Time, Conductor.GetLevel() });
				}
				double Sum = 0.0;
				for (const double Share : Conductor.GetParts())
				{
					Sum += Share;
				}
				Out.Gap = FMath::Max(Out.Gap, FMath::Abs(Sum - 1.0));
			}
		}
		Conductor.OnSurged.Unbind();
		return Out;
	}

	FPerformance Conduct(FMindConductor& Conductor, std::initializer_list<FMoment> Plan, double Step = 1.0 / 60.0)
	{
		return Conduct(Conductor, TArray<FMoment>(Plan), Step);
	}

	/** Distância até a batida, ou o compasso, mais próximo. */
	double Off(double Time, double Unit)
	{
		return FMath::Abs(Time - FMath::RoundToDouble(Time / Unit) * Unit);
	}
}

/** As faixas têm de bater amostra por amostra: a mesma duração, um número exato de compassos, e todas se repetem. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindTracksTest, "ProjetoMind.Musica.Faixas", MindGameTestFlags)
bool FMindTracksTest::RunTest(const FString&)
{
	const UMindCatalog& Sounds = MindData::Catalog(TEXT("Sounds"));
	const FMindConductorRules& Rules = MindData::Rules().Conductor;
	for (int32 I = 0; I < Rules.Levels; ++I)
	{
		const USoundWave& Wave = *Sounds.Find<USoundWave>(*FString::Printf(TEXT("combo_%d"), I));
		TestEqual(Wave.GetName() + TEXT(" tem 64 compassos exatos"), static_cast<double>(Wave.Duration), 64.0 * Rules.Bar, 1.0e-4);
		TestTrue(Wave.GetName() + TEXT(" se repete, mesmo calada"), Wave.bLooping && Wave.VirtualizationMode == EVirtualizationMode::PlayWhenSilent);
		TestEqual(Wave.GetName() + TEXT(" em estéreo"), Wave.NumChannels, 2);
	}
	for (const TCHAR* Track : { TEXT("menu"), TEXT("combo") })
	{
		const USoundBase& Sound = *Sounds.Find<USoundBase>(Track);
		TestEqual(FString(Track) + TEXT(" no canal da música"), GetNameSafe(Sound.SoundClassObject), FString(TEXT("SC_Musica")));
		TestTrue(FString(Track) + TEXT(" segue mesmo calada"), Sound.VirtualizationMode == EVirtualizationMode::PlayWhenSilent);
		TestTrue(FString(Track) + TEXT(" tem volume nas regras"), MindData::Rules().Sound.Music.Contains(Track));
	}
	TestEqual(TEXT("a música cede aos golpes"), Sounds.Find<USoundSubmix>(TEXT("submix_Musica"))->SubmixEffectChain.Num(), 1);
	TestEqual(TEXT("as telas abafam a música e a praça"), Sounds.Find<USoundMix>(TEXT("porta"))->SoundClassEffects.Num(), 2);
	return true;
}

/** test_musica, a parte do maestro: sobe direto e chega na batida; desce um nível por compasso, e só depois de esfriar. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindConductorTest, "ProjetoMind.Musica.Maestro", MindGameTestFlags)
bool FMindConductorTest::RunTest(const FString&)
{
	const FMindConductorRules& Rules = MindData::Rules().Conductor;
	{
		FMindConductor Conductor;
		TestTrue(TEXT("começa pelo arranjo lento"), Conductor.GetLevel() == 0 && Conductor.GetVolume(0) == 1.0 && Conductor.GetVolume(7) == 0.0);
		const FPerformance Up = Conduct(Conductor, { { 1.13, 0 }, { 2.0, 4 } });
		TestTrue(TEXT("sobe direto para o nível da luta: ") + Up.Describe(), Conductor.GetLevel() == 4 && Up.Surges.Num() == 1);
		TestTrue(TEXT("o impacto cai na batida"), Up.Surges.Num() && Off(Up.Surges[0].Time, Rules.Beat) < 0.02);
		TestTrue(TEXT("só o arranjo novo fica soando"), Conductor.GetVolume(4) == 1.0 && Conductor.GetVolume(0) == 0.0);
		TestTrue(TEXT("nenhum buraco no volume durante a troca"), Up.Gap < 0.001);

		// o estilo oscilando na fronteira não faz a música gaguejar
		TArray<FMoment> Plan;
		for (int32 I = 0; I < 40; ++I)
		{
			Plan.Add({ 0.35 * (I + 1), I % 2 == 0 ? 3 : 4 });
		}
		const FPerformance Edge = Conduct(Conductor, Plan);
		TestTrue(TEXT("oscilar na fronteira não troca de arranjo: ") + Edge.Describe(), Conductor.GetLevel() == 4 && Edge.Changes.IsEmpty());
	}
	{
		FMindConductor Conductor;
		const FPerformance Down = Conduct(Conductor, { { 1.0, 0 }, { 6.0, 7 }, { 30.0, 0 } });
		const TArray<FMoment> Steps(Down.Changes.GetData() + 1, Down.Changes.Num() - 1);
		TestEqual(TEXT("sete degraus: ") + Down.Describe(), Steps.Num(), 7);
		for (int32 I = 0; I < Steps.Num(); ++I)
		{
			TestEqual(TEXT("esfria um nível por vez"), Steps[I].Level, 6 - I);
			TestTrue(TEXT("cada descida começa no compasso"), Off(Steps[I].Time, Rules.Bar) < 0.02);
		}
		TestTrue(TEXT("espera o combo esfriar e volta ao lento em menos de 15 s"), Steps.Num() && Steps[0].Time - 6.0 >= Rules.Patience && Steps.Last().Time - 6.0 < 15.0);
		TestTrue(TEXT("a descida inteira não abre buraco no volume"), Down.Gap < 0.001);
		TestEqual(TEXT("descer não toca impacto"), Down.Surges.Num(), 1);
	}
	{
		FMindConductor Conductor;
		const FPerformance Again = Conduct(Conductor, { { 1.0, 0 }, { 6.0, 5 }, { 10.3, 0 }, { 11.5, 6 } });
		TestTrue(TEXT("retomar o combo interrompe a descida: ") + Again.Describe(), Conductor.GetLevel() == 6 && Conductor.GetVolume(6) == 1.0 && Again.Gap < 0.001);
	}
	{
		FMindConductor Conductor;
		const FPerformance Slow = Conduct(Conductor, { { 1.0, 0 }, { 4.0, 3 }, { 12.0, 0 } }, 1.0 / 12.0);
		TestTrue(TEXT("a troca resiste a 12 quadros por segundo: ") + Slow.Describe(), Conductor.GetLevel() == 0 && Slow.Surges.Num() == 1 && Off(Slow.Surges[0].Time, Rules.Beat) < 0.05);
	}
	{
		FMindConductor Conductor;
		Conduct(Conductor, { { 3.0, 7 } });
		Conductor.Relax();
		const FPerformance Calm = Conduct(Conductor, { { 3.0, 0 } });
		TestTrue(TEXT("recomeçar volta direto ao lento: ") + Calm.Describe(), Calm.Changes.Num() == 1 && Conductor.GetLevel() == 0);
	}
	return true;
}

/** test_musica, com o jogo correndo: a classificação e os golpes seguidos mandam na música, e cada cena tem a sua. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindMusicTest, "ProjetoMind.Musica.Jogo", MindGameTestFlags)
bool FMindMusicTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 144.0 })
	{
		FMindArena Arena(*this, Rate);
		UMindMusic& Music = UMindMusic::Get(Arena.World());
		UMindScore& Score = UMindScore::Get(Arena.World());
		UMindMatch& Match = UMindMatch::Get(Arena.World());
		Match.Setup(*Arena.Hero);
		Music.Follow(*Arena.Hero);

		Arena.Check(Score.GetIntensity(0) == 0, TEXT("sem luta, nível 0"));
		Score.Style = 3.4;
		Arena.Check(Score.GetIntensity(0) == 3, TEXT("a classificação B pede o nível 3"));
		const TArray<int32>& HitsFor = MindData::Rules().Style.HitsFor;
		for (int32 Level = 1; Level < HitsFor.Num(); ++Level)
		{
			Arena.Check(Score.GetIntensity(HitsFor[Level]) == FMath::Max(3, Level), TEXT("os golpes seguidos garantem o nível"), FString::FromInt(Level));
			Arena.Check(Score.GetIntensity(HitsFor[Level] - 1) == FMath::Max(3, Level - 1), TEXT("e um golpe a menos, ainda não"), FString::FromInt(Level));
		}
		Arena.Check(Score.GetIntensity(400) == 7, TEXT("o nível mais alto é o 7"));
		Score.Reset();

		Arena.Check(Music.GetPlaying().IsNone(), TEXT("antes da primeira cena, silêncio"));
		Match.Menu();
		Arena.Run(0.5);
		Arena.Check(Music.GetPlaying() == TEXT("menu") && Music.GetLevel() == 0 && Music.GetPulse() == 0.0, TEXT("a primeira tela tem a própria música"));

		Match.Practice();
		Arena.Run(0.1);
		Arena.Check(Music.GetPlaying() == TEXT("combo"), TEXT("o treino começa com a música da luta"));
		double Strongest = 0.0;
		for (int32 Left = FMath::RoundToInt32(1.5 * Rate); Left > 0; --Left)
		{
			Score.Style = 4.5;
			Arena.Step();
			Strongest = FMath::Max(Strongest, Music.GetPulse());
		}
		Arena.Check(Music.GetLevel() == 4, TEXT("no jogo, o estilo A leva a música ao nível 4"), FString::FromInt(Music.GetLevel()));
		Arena.Check(Music.GetConductor().GetVolume(4) == 1.0 && Music.GetConductor().GetVolume(0) == 0.0, TEXT("e só ele se ouve"));
		Arena.Check(Strongest > 0.3, TEXT("a rosácea pulsa com a batida"), FString::SanitizeFloat(Strongest));

		const double Before = Music.GetClock();
		Match.Practice();
		Arena.Check(Score.GetIntensity(Arena.Hero->Combat().GetCombo()) == 0, TEXT("recomeçar zera a luta"));
		Arena.Run(0.6);
		Arena.Check(Music.GetLevel() == 0, TEXT("recomeçar acalma a música"), FString::FromInt(Music.GetLevel()));
		Arena.Check(Music.GetClock() > Before, TEXT("sem voltar a faixa ao começo"));
		Match.Menu();
		Arena.Run(0.1);
		Arena.Check(Music.GetPlaying() == TEXT("menu") && Music.GetPulse() == 0.0, TEXT("de volta à primeira tela, a música dela"));
	}
	return true;
}

#endif
