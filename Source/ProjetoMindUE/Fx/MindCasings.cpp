#include "Fx/MindCasings.h"

#include "Components/StaticMeshComponent.h"
#include "Core/MindLighting.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace
{
	constexpr int32 MaxCasings = 32;
	/** Segundos no chão, e o tempo em que some. */
	constexpr double CasingLife = 5.0;
	constexpr double Shrink = 0.35;
	constexpr double CasingScale = 1.25;
	constexpr double CasingGravity = 1100.0;
	constexpr double MaxSpin = 22.0;
	constexpr int32 MaxBounces = 3;
	/** O que sobra da velocidade ao quicar: rente à pedra e para fora dela. */
	constexpr double KeptSlide = 0.5;
	constexpr double Rebound = 0.38;
	/** Meia espessura da cápsula deitada. */
	constexpr double CasingRadius = 1.0;
}

UMindCasings::FCasing& UMindCasings::Take()
{
	FCasing* Free = Casings.FindByPredicate([](const FCasing& Casing) { return Casing.Left <= 0.0; });
	if (!Free && Casings.Num() >= MaxCasings)
	{
		Free = Algo::MinElementBy(Casings, [](const FCasing& Casing) { return Casing.Left; });
	}
	if (Free)
	{
		return *Free;
	}
	if (!Holder)
	{
		Holder = GetWorld()->SpawnActor<AActor>();
		Holder->SetRootComponent(NewObject<USceneComponent>(Holder));
		Holder->GetRootComponent()->RegisterComponent();
	}
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Holder);
	Body->SetStaticMesh(MindData::Catalog(TEXT("Weapons")).Find<UStaticMesh>(TEXT("casing")));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->CastShadow = false;
	Body->bReceivesDecals = false;
	Body->bAffectDynamicIndirectLighting = false;
	Body->bVisibleInRayTracing = false;
	MindLighting::MarkCharacter(*Body);
	Body->SetupAttachment(Holder->GetRootComponent());
	Body->RegisterComponent();
	FCasing& Made = Casings.AddDefaulted_GetRef();
	Made.Body = Body;
	return Made;
}

void UMindCasings::Drop(const FVector& At, const FVector& Velocity)
{
	const auto Random = [] { return FMath::FRandRange(-MaxSpin, MaxSpin); };
	FCasing& Casing = Take();
	Casing.Velocity = Velocity;
	Casing.Spin = FVector(Random(), Random(), Random());
	Casing.Left = CasingLife;
	Casing.Bounces = 0;
	if (UStaticMeshComponent* Body = Casing.Body.Get())
	{
		Body->SetWorldTransform(FTransform(FQuat(FMath::VRand(), FMath::FRandRange(0.0, UE_PI)), At, FVector(CasingScale)));
		Body->SetVisibility(true);
	}
}

void UMindCasings::Clear()
{
	for (FCasing& Casing : Casings)
	{
		Casing.Left = 0.0;
		if (UStaticMeshComponent* Body = Casing.Body.Get())
		{
			Body->SetVisibility(false);
		}
	}
}

void UMindCasings::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	for (FCasing& Casing : Casings)
	{
		UStaticMeshComponent* Body = Casing.Body.Get();
		if (Casing.Left <= 0.0 || !Body)
		{
			continue;
		}
		Casing.Left -= DeltaTime;
		if (Casing.Left < Shrink)
		{
			Body->SetWorldScale3D(FVector(CasingScale * FMath::Max(Casing.Left / Shrink, 0.01)));
			Body->SetVisibility(Casing.Left > 0.0);
		}
		if (Casing.Bounces >= MaxBounces)
		{
			continue;
		}
		Casing.Velocity.Z -= CasingGravity * DeltaTime;
		const FVector From = Body->GetComponentLocation();
		FVector To = From + Casing.Velocity * DeltaTime;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, From, To - FVector(0.0, 0.0, CasingRadius), FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			To = Hit.ImpactPoint + Hit.ImpactNormal * CasingRadius;
			const double Into = FVector::DotProduct(Casing.Velocity, Hit.ImpactNormal);
			Casing.Velocity = (Casing.Velocity - Hit.ImpactNormal * Into) * KeptSlide - Hit.ImpactNormal * FMath::Min(Into, 0.0) * Rebound;
			Casing.Spin *= KeptSlide;
			if (++Casing.Bounces == 1)
			{
				OnLanded.Broadcast(To);
			}
		}
		const FQuat Turn = FQuat::MakeFromRotationVector(Casing.Spin * DeltaTime);
		Body->SetWorldLocationAndRotation(To, Turn * Body->GetComponentQuat());
	}
}

TStatId UMindCasings::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindCasings, STATGROUP_Tickables);
}
