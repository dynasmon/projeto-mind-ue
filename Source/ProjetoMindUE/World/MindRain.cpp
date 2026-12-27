#include "World/MindRain.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

AMindRain::AMindRain()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Raiz")));
	const auto Make = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->CastShadow = false;
		Mesh->bReceivesDecals = false;
		Mesh->bAffectDynamicIndirectLighting = false;
		Mesh->bAffectDistanceFieldLighting = false;
		Mesh->bVisibleInRayTracing = false;
		return Mesh;
	};
	Streaks = Make(TEXT("Chuva"));
	Splashes = Make(TEXT("Respingos"));
}

void AMindRain::BeginPlay()
{
	const UMindCatalog& Art = MindData::Catalog(TEXT("Fx"));
	for (const auto& [Mesh, Key] : { TTuple<UStaticMeshComponent*, const TCHAR*>(Streaks, TEXT("rain")), TTuple<UStaticMeshComponent*, const TCHAR*>(Splashes, TEXT("splash")) })
	{
		Mesh->SetStaticMesh(Art.Find<UStaticMesh>(*FString::Printf(TEXT("mesh_%s"), Key)));
		UMaterialInstanceDynamic* Look = Mesh->CreateDynamicMaterialInstance(0, Art.Find<UMaterialInterface>(Key));
		Look->SetTextureParameterValue(TEXT("Heights"), Heights);
		Look->SetScalarParameterValue(TEXT("SideM"), SideM);
	}
	Super::BeginPlay();
}

void AMindRain::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// o material já acompanha a câmera; mover o ator só evita que o motor o julgue fora da vista
	if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
	{
		if (Player->PlayerCameraManager)
		{
			SetActorLocation(Player->PlayerCameraManager->GetCameraLocation());
		}
	}
}
