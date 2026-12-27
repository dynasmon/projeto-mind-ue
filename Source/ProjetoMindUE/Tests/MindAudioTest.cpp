#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Audio/MindAudio.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWave.h"

/** Cada som do banco tem todas as gravações, prontas para tocar no canal certo. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSoundBankTest, "ProjetoMind.Som.Banco", MindGameTestFlags)
bool FMindSoundBankTest::RunTest(const FString&)
{
	const UMindCatalog& Catalog = MindData::Catalog(TEXT("Sounds"));
	int32 Count = 0;
	for (const auto& [Id, Sound] : MindData::Rules().Sound.Bank)
	{
		for (int32 Index = 1; Index <= Sound.Variations; ++Index)
		{
			const FName Name = *FString::Printf(TEXT("%s_%d"), *Id.ToString(), Index);
			const USoundWave* Wave = Catalog.Has(Name) ? Catalog.Find<USoundWave>(Name) : nullptr;
			if (!TestNotNull(Name.ToString(), Wave))
			{
				continue;
			}
			++Count;
			TestTrue(Name.ToString() + TEXT(" tem som"), Wave->Duration > 0.02f && !Wave->bLooping);
			TestEqual(Name.ToString() + TEXT(" no canal certo"), GetNameSafe(Wave->SoundClassObject), TEXT("SC_") + Sound.Bus.ToString());
		}
		TestFalse(Id.ToString() + TEXT(" não tem gravação a mais"), Catalog.Has(*FString::Printf(TEXT("%s_%d"), *Id.ToString(), Sound.Variations + 1)));
	}
	for (const TCHAR* Loop : { TEXT("rain"), TEXT("fire") })
	{
		TestTrue(FString(Loop) + TEXT(" se repete"), Catalog.Find<USoundWave>(Loop)->bLooping);
	}
	AddInfo(FString::Printf(TEXT("%d gravações, com os valores do banco"), Count));
	return true;
}

/** Limite de vozes, intervalo mínimo e variação. Um som interrompido não bloqueia os próximos. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindSoundVoicesTest, "ProjetoMind.Som.Vozes", MindGameTestFlags)
bool FMindSoundVoicesTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 240.0 })
	{
		FMindArena Arena(*this, Rate);
		UMindAudio& Audio = *Arena.World().GetSubsystem<UMindAudio>();
		const TMap<FName, FMindSound>& Bank = MindData::Rules().Sound.Bank;

		const FName Hit = TEXT("hit_blade");
		Arena.Check(Audio.PlayAt(Hit, FVector::ZeroVector), TEXT("o primeiro toca"));
		Arena.Check(!Audio.PlayAt(Hit, FVector::ZeroVector), TEXT("no mesmo instante, o segundo não toca"));

		// muitos pedidos seguidos nunca passam do limite
		int32 Most = 0;
		for (int32 Index = 0; Index < 30; ++Index)
		{
			Arena.Run(FMath::Max(1.0 / Rate, 0.025));
			Audio.PlayAt(Hit, FVector::ZeroVector);
			Most = FMath::Max(Most, Audio.CountVoices(Hit));
		}
		Arena.Check(Most == Bank[Hit].Voices, TEXT("limite de vozes"), FString::FromInt(Most));

		// com as vozes cheias, o pedido é recusado; parar tudo libera todas na hora
		for (int32 Round = 0; Round < 4; ++Round)
		{
			for (int32 Index = 0; Index < 60 && Audio.CountVoices(Hit) < Bank[Hit].Voices; ++Index)
			{
				Arena.Run(FMath::Max(1.0 / Rate, Bank[Hit].MinInterval));
				Audio.PlayAt(Hit, FVector::ZeroVector);
			}
			Arena.Check(Audio.CountVoices(Hit) == Bank[Hit].Voices, TEXT("as vozes enchem"));
			Arena.Run(Bank[Hit].MinInterval);
			Arena.Check(Audio.CountVoices(Hit) < Bank[Hit].Voices || !Audio.PlayAt(Hit, FVector::ZeroVector), TEXT("com as vozes cheias, não toca"));
			Audio.StopAll();
			Arena.Check(Audio.CountVoices(Hit) == 0, TEXT("parado, não conta mais"));
			Arena.Check(Audio.PlayAt(Hit, FVector::ZeroVector), TEXT("um som interrompido não bloqueia o próximo"));
		}

		// a mesma gravação não toca duas vezes seguidas
		int32 Before = 0;
		TSet<int32> Heard;
		bool bRepeated = false;
		for (int32 Index = 0; Index < 60; ++Index)
		{
			Arena.Run(0.1);
			Audio.StopAll();
			Audio.PlayAt(TEXT("step"), FVector::ZeroVector);
			const int32 Now = Audio.GetVariation(TEXT("step"));
			bRepeated |= Now == Before;
			Before = Now;
			Heard.Add(Now);
		}
		Arena.Check(!bRepeated, TEXT("não repete a mesma gravação em seguida"));
		Arena.Check(Heard.Num() == Bank[TEXT("step")].Variations, TEXT("todas as gravações aparecem"), FString::FromInt(Heard.Num()));
	}
	return true;
}

#endif
