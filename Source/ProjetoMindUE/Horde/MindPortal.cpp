#include "Horde/MindPortal.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindLighting.h"
#include "Core/MindMath.h"
#include "Core/MindPrimitiveData.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindUnits.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/** As malhas olham para +Y; o portão, para +X. */
	const FRotator Facing(0.0, -90.0, 0.0);
	constexpr double SurgeFade = 1.7;
	/** Tremor do arco enquanto rompe o chão. */
	constexpr double Tremble = 3.0;
	constexpr double TrembleRate = 260.0;
	const FVector LampPlace(140.0, 0.0, 200.0);
	constexpr float LampRange = 1100.0f;
	/** A que distância a luz vale o mesmo que na Godot, em metros. */
	constexpr double LampReference = 3.0;
	/** Posições dos valores do vórtice nos dados do ator: Scripts/mind_materiais_efeitos.py. */
	constexpr int32 VortexTint = 0;
	constexpr int32 VortexShape = 8;
}

AMindPortal::AMindPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Raiz")));
	const auto Part = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetRelativeRotation(Facing);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	};
	Arch = Part(TEXT("Arco"));
	Void = Part(TEXT("Vao"));
	Void->SetCastShadow(false);
	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Luz"));
	Lamp->SetupAttachment(GetRootComponent());
	Lamp->SetRelativeLocation(LampPlace);
	Lamp->CastShadows = false;
	Lamp->IntensityUnits = ELightUnits::Candelas;
	Lamp->AttenuationRadius = LampRange;
	Lamp->VolumetricScatteringIntensity = 1.5f;
	Lamp->SetIntensity(0.0f);
	SetActorHiddenInGame(true);
}

void AMindPortal::BeginPlay()
{
	Super::BeginPlay();
	Arch->SetStaticMesh(MindData::Catalog(TEXT("Portal")).Find<UStaticMesh>(TEXT("portal")));
	Void->SetStaticMesh(MindData::Catalog(TEXT("Fx")).Find<UStaticMesh>(TEXT("mesh_void")));
	Void->SetMaterial(0, MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(TEXT("vortex")));
	SetColor(Color);
	Place();
}

void AMindPortal::SetColor(const FLinearColor& InColor)
{
	Color = InColor;
	MindPrimitiveData::Set(*Void, VortexTint, Color);
	Lamp->SetLightColor(Color);
}

void AMindPortal::Open()
{
	if (bWanted)
	{
		return;
	}
	bWanted = true;
	Surge = 1.0;
	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
	OnOpened.Broadcast(*this);
}

void AMindPortal::Close(bool bNow)
{
	const bool bWasOpen = bWanted;
	bWanted = false;
	if (bNow)
	{
		Share = Surge = 0.0;
		Place();
	}
	else if (bWasOpen)
	{
		OnClosed.Broadcast(*this);
	}
}

void AMindPortal::Preview(const FTransform& At)
{
	SetActorTransform(At);
	SetActorHiddenInGame(false);
	Share = 1.0;
	Place();
}

void AMindPortal::Cross(double Tall)
{
	Surge = 1.0;
	OnCrossed.Broadcast(*this, Tall);
}

void AMindPortal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const FMindPortalRules& Rules = MindData::Rules().Portal;
	Share = MindMath::MoveToward(Share, bWanted ? 1.0 : 0.0, DeltaTime / (Rules.Rise + Rules.Tear));
	Surge = FMath::Max(0.0, Surge - DeltaTime * SurgeFade);
	Place();
}

void AMindPortal::Place()
{
	const FMindPortalRules& Rules = MindData::Rules().Portal;
	const double At = Share * (Rules.Rise + Rules.Tear);
	const double Up = FMath::Clamp(At / Rules.Rise, 0.0, 1.0);
	const double Tear = FMath::Clamp((At - Rules.Rise) / Rules.Tear, 0.0, 1.0);
	Arch->SetRelativeLocation(FVector(0.0, Tremble * FMath::Sin(Share * TrembleRate) * (1.0 - Up), -Rules.Depth * FMath::Pow(1.0 - Up, 3.0)));
	Void->SetVisibility(Tear > 0.0);
	Void->SetCustomPrimitiveDataVector4(VortexShape, FVector4(Tear, Surge * Surge, 0.0, 0.0));
	Lamp->SetIntensity(MindUnits::Candelas((3.4 * Tear + 1.4 * Up * (1.0 - Tear)) * (1.0 + 0.9 * Surge), 1.1, LampReference));
	if (Share <= 0.0 && !bWanted)
	{
		// dentro do chão não custa nada
		SetActorHiddenInGame(true);
		SetActorTickEnabled(false);
	}
}
