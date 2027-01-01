#include "World/MindWeather.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindOptions.h"
#include "Core/MindStage.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
	constexpr double Rain = 0.8;
	constexpr double Wetness = 0.88;
	constexpr double FallSpeed = 1550.0;
	/** A chuva inclina com o vento. Com a brisa média, cai como no original. */
	constexpr double WindOnRain = 1.4;
	/** Ondas guardadas ao mesmo tempo em MPC_World. */
	constexpr int32 MaxRipples = 8;
	constexpr double FirstBolt = 9.0;
	/** Parâmetro de M_Sky que multiplica só o céu visto, e não a luz que vem dele. */
	const FName DomeName = TEXT("ThroughFog");

	TAutoConsoleVariable<int32> LightDetail(TEXT("mind.LightDetail"), 1, TEXT("1: lampiões e braseiros fazem sombra, e as luzes dos becos e do campanário ficam acesas."), ECVF_Scalability);

	/** Verdadeiro só quando o valor muda. */
	bool Update(bool& bNow, bool bWanted)
	{
		const bool bChanged = bNow != bWanted;
		bNow = bWanted;
		return bChanged;
	}
}

FVector UMindWeather::GetWind(const UWorld* World, const FVector& At)
{
	const FVector Direction(0.86, 0.5, 0.0);
	const double Time = World->GetTimeSeconds();
	const double Front = FVector::DotProduct(At, Direction) / 900.0;
	const double Gust = FMath::PerlinNoise1D(Time * 0.45 - Front) * 0.65 + FMath::PerlinNoise1D(Time * 1.7 - Front * 2.0 + 31.0) * 0.35;
	return Direction * (90.0 + 150.0 * FMath::Max(0.0, Gust));
}

void UMindWeather::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	Shared = World.GetParameterCollectionInstance(MindData::Catalog(TEXT("Fx")).Find<UMaterialParameterCollection>(TEXT("world")));
	Send(TEXT("Rain"), Rain);
	Send(TEXT("Wetness"), Wetness);
	Send(TEXT("Flash"), 0.0);
	NextBolt = FirstBolt;
	FindLights();
}

void UMindWeather::FindLights()
{
	Flames.Reset();
	Beams.Reset();
	Shading.Reset();
	Details.Reset();
	bBeams = false;
	bLightDetail = true;
	for (const ADirectionalLight* Light : TActorRange<ADirectionalLight>(GetWorld()))
	{
		// das luzes direcionais, só a lua ilumina a neblina
		if (Light->GetLightComponent()->VolumetricScatteringIntensity > 0.0f)
		{
			Moon = { Light->GetLightComponent(), Light->GetLightComponent()->Intensity };
		}
	}
	for (const ASkyLight* Light : TActorRange<ASkyLight>(GetWorld()))
	{
		Sky = Light->GetLightComponent();
	}
	for (AActor* Actor : TActorRange<AActor>(GetWorld()))
	{
		ULightComponent* Light = Actor->FindComponentByClass<ULightComponent>();
		const bool bFlame = Light && Actor->ActorHasTag(TEXT("chama"));
		if (bFlame)
		{
			Flames.Add({ Light, Light->Intensity });
		}
		if (bFlame || (Light && Actor->ActorHasTag(TEXT("luz_sombra"))))
		{
			Shading.Add(Light);
		}
		if (Light && Actor->ActorHasTag(TEXT("luz_detalhe")))
		{
			Details.Add(Light);
		}
		if (Actor->ActorHasTag(TEXT("feixe_falso")))
		{
			Beams.Add(Actor);
		}
		if (Actor->ActorHasTag(TEXT("Ambiente/Ceu")))
		{
			Dome = Actor->FindComponentByClass<UStaticMeshComponent>()->CreateDynamicMaterialInstance(0);
			Dome->GetScalarParameterValue(DomeName, DomeForce);
		}
	}
}

void UMindWeather::Send(FName Name, double Value)
{
	Shared->SetScalarParameterValue(Name, Value);
}

void UMindWeather::Ripple(const FVector& At, double Strength)
{
	Shared->SetVectorParameterValue(*FString::Printf(TEXT("Ripple%d"), NextRipple), FLinearColor(At.X, At.Y, GetWorld()->GetTimeSeconds(), Strength));
	NextRipple = (NextRipple + 1) % MaxRipples;
}

void UMindWeather::Wet(int32 Part, const FVector& Center, double Radius)
{
	Shared->SetVectorParameterValue(*FString::Printf(TEXT("Body%d"), Part), FLinearColor(Center.X, Center.Y, Center.Z, Radius));
}

void UMindWeather::Strike()
{
	// com os relâmpagos fortes desligados, só um tremor de luz no céu
	Bolt = FMath::FRandRange(0.65, 1.0) * (MindOptions::Get().bGameFlashes ? 1.0 : 0.18);
	OnStruck.Broadcast(FMath::FRandRange(0.5, 1.8));
}

void UMindWeather::ShowSky()
{
	Send(TEXT("Flash"), Bolt);
	if (Moon.Light.IsValid())
	{
		Moon.Light->SetIntensity(Moon.Intensity * (1.0 + 2.2 * Bolt) * (1.0 - 0.80 * Dusk));
	}
	if (Sky)
	{
		// muda também os reflexos do chão molhado
		Sky->SetIntensity((1.0 + 1.7 * Bolt) * (1.0 - 0.55 * Dusk));
	}
	if (Dome)
	{
		Dome->SetScalarParameterValue(DomeName, DomeForce * (1.0 - 0.70 * Dusk));
	}
}

void UMindWeather::Flicker()
{
	const double Time = GetWorld()->GetTimeSeconds() * 9.0;
	for (int32 Index = 0; Index < Flames.Num(); ++Index)
	{
		const double T = Time + Index * 13.7;
		const double K = 0.82 + 0.10 * FMath::Sin(T) + 0.07 * FMath::Sin(T * 2.31 + 1.3) + 0.05 * FMath::Sin(T * 4.7);
		if (ULightComponent* Light = Flames[Index].Light.Get())
		{
			Light->SetIntensity(Flames[Index].Intensity * K);
		}
	}
}

void UMindWeather::FollowQuality()
{
	static const IConsoleVariable* const LitFog = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricFog"));
	if (Update(bBeams, LitFog->GetInt() == 0))
	{
		for (const TWeakObjectPtr<AActor>& Beam : Beams)
		{
			if (Beam.IsValid())
			{
				Beam->SetActorHiddenInGame(!bBeams);
			}
		}
	}
	if (Update(bLightDetail, LightDetail.GetValueOnGameThread() != 0))
	{
		for (const TWeakObjectPtr<ULightComponent>& Light : Shading)
		{
			if (Light.IsValid())
			{
				Light->SetCastShadows(bLightDetail);
			}
		}
		for (const TWeakObjectPtr<ULightComponent>& Light : Details)
		{
			if (Light.IsValid())
			{
				Light->SetVisibility(bLightDetail);
			}
		}
	}
}

void UMindWeather::MoveRain(double Delta)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const FVector Eye = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const FVector Fall = GetWind(GetWorld(), Eye) * WindOnRain - FVector(0.0, 0.0, FallSpeed);
	Drift += Fall * Delta;
	Shared->SetVectorParameterValue(TEXT("Fall"), FLinearColor(Fall));
	Shared->SetVectorParameterValue(TEXT("Drift"), FLinearColor(Drift));
}

void UMindWeather::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Shared)
	{
		return;
	}
	Send(TEXT("SkyTime"), GetWorld()->GetTimeSeconds());
	MoveRain(DeltaTime);
	Flicker();
	FollowQuality();

	NextBolt -= bStorm ? DeltaTime : 0.0;
	if (NextBolt <= 0.0)
	{
		NextBolt = FMath::FRandRange(16.0, 34.0);
		Strike();
	}
	if (Bolt > 0.0)
	{
		// um único pulso com cauda, sem piscar: segurança para quem é sensível à luz
		Bolt = FMath::Max(0.0, Bolt - DeltaTime * (2.6 + Bolt * 2.0));
		ShowSky();
	}
	if (const double Wanted = UMindStage::Get(*GetWorld()).Dusk; Wanted != Dusk)
	{
		Dusk = Wanted;
		ShowSky();
	}
}

TStatId UMindWeather::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindWeather, STATGROUP_Tickables);
}
