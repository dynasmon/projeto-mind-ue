#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/ScopeExit.h"
#include "World/MindWeather.h"

namespace
{
	double Scalar(const UWorld& World, FName Name)
	{
		float Value = -1.0f;
		World.GetParameterCollectionInstance(MindData::Catalog(TEXT("Fx")).Find<UMaterialParameterCollection>(TEXT("world")))->GetScalarParameterValue(Name, Value);
		return Value;
	}

	FLinearColor Vector(const UWorld& World, FName Name)
	{
		FLinearColor Value(ForceInit);
		World.GetParameterCollectionInstance(MindData::Catalog(TEXT("Fx")).Find<UMaterialParameterCollection>(TEXT("world")))->GetVectorParameterValue(Name, Value);
		return Value;
	}
}

/** O primeiro relâmpago vem aos 9 s; os outros, entre 16 e 34 s depois. Cada um é um pulso só, e a lua volta à força dela. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLightningTest, "ProjetoMind.Clima.Relampago", MindGameTestFlags)
bool FMindLightningTest::RunTest(const FString&)
{
	for (const double Rate : { 30.0, 240.0 })
	{
		FMindArena Arena(*this, Rate);
		ADirectionalLight* Moon = Arena.World().SpawnActor<ADirectionalLight>();
		Moon->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Moon->GetLightComponent()->VolumetricScatteringIntensity = 0.35f;
		Moon->GetLightComponent()->SetIntensity(3.0f);
		UMindWeather& Weather = *Arena.World().GetSubsystem<UMindWeather>();
		Weather.FindLights();

		TArray<double> Strikes;
		double Thunder = 0.0;
		Weather.OnStruck.AddLambda([&](double Delay) { Strikes.Add(Arena.World().GetTimeSeconds()); Thunder = Delay; });
		Arena.Check(Arena.RunUntil([&] { return Strikes.Num() == 1; }, 12.0), TEXT("cai um relâmpago"));
		Arena.Near(Strikes.Last(), 9.0, 0.05, TEXT("hora do primeiro"));
		Arena.Check(Thunder >= 0.5 && Thunder <= 1.8, TEXT("o trovão demora entre 0,5 e 1,8 s"), LexToString(Thunder));

		double Last = Weather.GetFlash(), Brightest = 0.0, Lasts = 0.0;
		Arena.Check(Last >= 0.5, TEXT("clarão forte no começo"), LexToString(Last));
		while (Weather.GetFlash() > 0.0 && Lasts < 2.0)
		{
			Arena.Step();
			Lasts += 1.0 / Rate;
			Arena.Check(Weather.GetFlash() < Last, TEXT("um pulso só, sem piscar"));
			Last = Weather.GetFlash();
			Brightest = FMath::Max(Brightest, double(Moon->GetLightComponent()->Intensity));
			Arena.Near(Moon->GetLightComponent()->Intensity, 3.0 * (1.0 + 2.2 * Last), 0.001, TEXT("a lua acompanha o clarão"));
			Arena.Near(Scalar(Arena.World(), TEXT("Flash")), Last, 0.001, TEXT("os materiais também"));
		}
		Arena.Check(Lasts > 0.1 && Lasts < 0.45, TEXT("duração do clarão"), LexToString(Lasts));
		Arena.Check(Brightest > 5.0, TEXT("a lua clareou"), LexToString(Brightest));
		Arena.Near(Moon->GetLightComponent()->Intensity, 3.0, 1e-4, TEXT("a lua volta ao que era"));

		if (Rate < 100.0)
		{
			Arena.Check(Arena.RunUntil([&] { return Strikes.Num() == 3; }, 75.0), TEXT("os relâmpagos continuam"));
			for (int32 Index = 1; Index < Strikes.Num(); ++Index)
			{
				const double Gap = Strikes[Index] - Strikes[Index - 1];
				Arena.Check(Gap > 15.9 && Gap < 34.1, TEXT("intervalo entre eles"), LexToString(Gap));
			}
			Weather.bStorm = false;
			Arena.Run(40.0);
			Arena.Check(Strikes.Num() == 3, TEXT("sem tempestade não cai nenhum"));
		}
	}
	return true;
}

/** Tochas tremem em volta da força delas; as ondas mais novas tomam o lugar das mais velhas; a chuva inclina com o vento. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindWeatherTest, "ProjetoMind.Clima.AguaVentoEFogo", MindGameTestFlags)
bool FMindWeatherTest::RunTest(const FString&)
{
	FMindArena Arena(*this, 60.0);
	APointLight* Torch = Arena.World().SpawnActor<APointLight>();
	Torch->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Torch->GetLightComponent()->SetIntensity(10.0f);
	Torch->Tags.Add(TEXT("chama"));
	UMindWeather& Weather = *Arena.World().GetSubsystem<UMindWeather>();
	Weather.FindLights();
	Arena.Near(Scalar(Arena.World(), TEXT("Rain")), 0.8, 1e-5, TEXT("quanto chove"));
	Arena.Near(Scalar(Arena.World(), TEXT("Wetness")), 0.88, 1e-5, TEXT("quanto o chão está molhado"));

	double Low = 100.0, High = 0.0;
	const double DriftBefore = Vector(Arena.World(), TEXT("Drift")).B;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		Arena.Step();
		Low = FMath::Min(Low, double(Torch->GetLightComponent()->Intensity));
		High = FMath::Max(High, double(Torch->GetLightComponent()->Intensity));
	}
	Arena.Check(Low > 5.9 && Low < 7.5, TEXT("a tocha enfraquece sem apagar"), LexToString(Low));
	Arena.Check(High > 9.0 && High < 10.5, TEXT("e volta sem estourar"), LexToString(High));
	Arena.Near(Vector(Arena.World(), TEXT("Drift")).B - DriftBefore, -15500.0, 30.0, TEXT("em 10 s a chuva cai 155 m"));
	const FLinearColor Fall = Vector(Arena.World(), TEXT("Fall"));
	Arena.Check(Fall.R > 100.0f && Fall.G > 55.0f && Fall.B == -1550.0f, TEXT("a chuva inclina para onde o vento sopra"), Fall.ToString());

	for (int32 Index = 0; Index < 11; ++Index)
	{
		Weather.Ripple(FVector(100.0 * Index, 5.0, 0.0), 0.5);
	}
	TSet<int32> Places;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const FLinearColor Drop = Vector(Arena.World(), *FString::Printf(TEXT("Ripple%d"), Index));
		Places.Add(FMath::RoundToInt32(Drop.R / 100.0f));
		Arena.Near(Drop.B, Arena.World().GetTimeSeconds(), 0.001, TEXT("a onda nasce agora"));
	}
	Arena.Check(Places.Num() == 8 && !Places.Contains(0) && !Places.Contains(2) && Places.Contains(3) && Places.Contains(10), TEXT("ficam as oito ondas mais novas"));
	return true;
}

/** Na Baixa os lampiões perdem a sombra e as luzes de detalhe se apagam; a lua e a rosácea não mudam. Tudo volta quando a qualidade sobe. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindLevelsTest, "ProjetoMind.Clima.NiveisDeQualidade", MindGameTestFlags)
bool FMindLevelsTest::RunTest(const FString&)
{
	IConsoleVariable* Detail = IConsoleManager::Get().FindConsoleVariable(TEXT("mind.LightDetail"));
	ON_SCOPE_EXIT { Detail->Unset(ECVF_SetByCode); };
	FMindArena Arena(*this, 60.0);
	const auto Make = [&](const TCHAR* Tag)
	{
		APointLight* Light = Arena.World().SpawnActor<APointLight>();
		Light->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Light->Tags.Add(Tag);
		return Light->GetLightComponent();
	};
	const ULightComponent* Lamp = Make(TEXT("luz_sombra"));
	const ULightComponent* Torch = Make(TEXT("chama"));
	const ULightComponent* Alley = Make(TEXT("luz_detalhe"));
	const ULightComponent* Rose = Make(TEXT("rosacea"));
	Arena.World().GetSubsystem<UMindWeather>()->FindLights();

	for (const int32 Level : { 3, 0, 1, 0, 2 })
	{
		const FString Name = FString::Printf(TEXT("nível %d"), Level);
		int32 Value = -1;
		Arena.Check(GConfig->GetInt(*FString::Printf(TEXT("ShadowQuality@%d"), Level), TEXT("mind.LightDetail"), Value, GScalabilityIni), TEXT("todo nível diz o que quer"), Name);
		Detail->Set(Value, ECVF_SetByCode);
		Arena.Step();
		Arena.Check(Lamp->CastShadows == (Level > 0) && Torch->CastShadows == (Level > 0), TEXT("sombra dos lampiões e dos braseiros"), Name);
		Arena.Check(Alley->GetVisibleFlag() == (Level > 0), TEXT("luzes de detalhe"), Name);
		Arena.Check(Rose->CastShadows && Rose->GetVisibleFlag() && Lamp->GetVisibleFlag(), TEXT("as outras não mudam"), Name);
	}
	return true;
}

#endif
