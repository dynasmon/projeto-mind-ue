#include "Fx/MindFx.h"

#include "Algo/Count.h"
#include "Algo/MinElement.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindUnits.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** Posições nos dados próprios de cada peça, as mesmas de Scripts/mind_materiais_efeitos.py. */
	constexpr int32 TintSlot = 0;
	constexpr int32 ClockSlot = 4;
	constexpr int32 ShapeSlot = 8;

	constexpr int32 MaxLamps = 10;
	constexpr int32 MaxStains = 24;
	constexpr int32 MaxGhosts = 8;
	/** A que distância as luzes de clarão valem o mesmo que na Godot, em metros. */
	constexpr double LampReference = 1.5;
	constexpr double DecalDepth = 25.0;

	const UMindCatalog& Art() { return MindData::Catalog(TEXT("Fx")); }
	float Seed() { return FMath::FRandRange(0.0f, 1000.0f); }

	void Send(UPrimitiveComponent& Piece, const FLinearColor& Tint, const FVector4f& Clock, const FVector4f& Shape)
	{
		Piece.SetCustomPrimitiveDataVector4(TintSlot, FVector4(Tint));
		Piece.SetCustomPrimitiveDataVector4(ClockSlot, FVector4(Clock));
		Piece.SetCustomPrimitiveDataVector4(ShapeSlot, FVector4(Shape));
	}

	template <typename T>
	T* Attach(AActor& Holder)
	{
		T* Piece = NewObject<T>(&Holder);
		Piece->SetupAttachment(Holder.GetRootComponent());
		Piece->SetUsingAbsoluteLocation(true);
		Piece->SetUsingAbsoluteRotation(true);
		Piece->SetUsingAbsoluteScale(true);
		return Piece;
	}

	void Plain(UPrimitiveComponent& Piece)
	{
		Piece.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece.SetCanEverAffectNavigation(false);
		Piece.SetGenerateOverlapEvents(false);
		Piece.CastShadow = false;
		Piece.bReceivesDecals = false;
		Piece.bAffectDynamicIndirectLighting = false;
		Piece.bAffectDistanceFieldLighting = false;
		Piece.bVisibleInRayTracing = false;
	}
}

double UMindFx::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

AActor& UMindFx::GetHolder()
{
	if (!Holder)
	{
		FActorSpawnParameters How;
		How.ObjectFlags |= RF_Transient;
		Holder = GetWorld()->SpawnActor<AActor>(How);
		USceneComponent* Root = NewObject<USceneComponent>(Holder);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	return *Holder;
}

void UMindFx::Place(UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& At, const FLinearColor& Tint, const FVector4f& Clock, const FVector4f& Shape, double Seconds)
{
	FPiece* Free = Pieces.FindByPredicate([&](const FPiece& Piece) { return Piece.Until <= Now() && Piece.Component.IsValid() && Piece.Component->GetStaticMesh() == Mesh; });
	if (!Free)
	{
		UStaticMeshComponent* Piece = Attach<UStaticMeshComponent>(GetHolder());
		Plain(*Piece);
		Piece->SetStaticMesh(Mesh);
		Free = &Pieces.AddDefaulted_GetRef();
		Free->Component = Piece;
		Piece->SetVisibility(false);
		Piece->RegisterComponent();
	}
	UStaticMeshComponent& Piece = *Free->Component;
	Piece.SetMaterial(0, Material);
	Piece.SetWorldTransform(At);
	Send(Piece, Tint, Clock, Shape);
	Piece.SetVisibility(true);
	Free->Until = Now() + Seconds;
}

double UMindFx::GetFloor(const FVector& At) const
{
	FHitResult Hit;
	const FVector Up(0.0, 0.0, 30.0);
	return GetWorld()->LineTraceSingleByObjectType(Hit, At + Up, At - Up * 20.0, FCollisionObjectQueryParams(ECC_WorldStatic)) ? Hit.ImpactPoint.Z : At.Z - 1000.0;
}

void UMindFx::Burst(FName Key, const FVector& At, const FVector& Direction, const FLinearColor& Tint, double Amount, double Reach)
{
	UMaterialInterface* Recipe = Art().Find<UMaterialInterface>(Key);
	FLinearColor Timing;
	Recipe->GetVectorParameterValue(TEXT("Timing"), Timing);
	// vida de cada partícula mais o intervalo entre a primeira e a última
	const double Seconds = Timing.R * (2.0 - Timing.G);
	const FTransform Place3d(FRotationMatrix::MakeFromX(Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat(), At);
	Place(Art().Find<UStaticMesh>(*FString::Printf(TEXT("mesh_%s"), *Key.ToString())), Recipe, Place3d, Tint, FVector4f(Now(), Seconds, FMath::FloorToFloat(Seed()), Amount), FVector4f(Reach, 0.0f, 0.0f, GetFloor(At)), Seconds);
}

void UMindFx::Sprite(const FMindSprite& Sprite)
{
	Place(Art().Find<UStaticMesh>(TEXT("mesh_quad")), Art().Find<UMaterialInterface>(Sprite.Key), FTransform(Sprite.At), Sprite.Color, FVector4f(Now(), Sprite.Time, FMath::FRandRange(0.0f, UE_TWO_PI), 1.0f),
		FVector4f(Sprite.From, Sprite.To, Sprite.Fade, Sprite.bFlat), Sprite.Time);
}

void UMindFx::Crescent(const FVector& At, double Yaw, double Tilt, double Radius, const FLinearColor& Color, double Time)
{
	// o arco da malha abre para -Y
	const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Yaw + 90.0)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Tilt));
	Place(Art().Find<UStaticMesh>(TEXT("mesh_crescent")), Art().Find<UMaterialInterface>(TEXT("crescent")), FTransform(Turn, At, FVector(Radius / 100.0)), Color, FVector4f(Now(), Time, Seed(), 1.0f), FVector4f(0.0f, 1.0f, 0.0f, 0.0f), Time);
}

void UMindFx::Shock(const FVector& At, double Radius, const FLinearColor& Color, double Force, double Time, bool bFlat)
{
	Place(Art().Find<UStaticMesh>(TEXT("mesh_quad")), Art().Find<UMaterialInterface>(TEXT("shock")), FTransform(At), Color, FVector4f(Now(), Time, 0.0f, 1.0f), FVector4f(Radius, Force, 0.0f, bFlat), Time);
}

void UMindFx::Flash(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Time)
{
	FLamp* Free = Lamps.FindByPredicate([](const FLamp& Lamp) { return !Lamp.bOn && Lamp.Light.IsValid(); });
	if (!Free && Lamps.Num() >= MaxLamps)
	{
		// todas acesas: cede a que está mais perto de apagar
		Free = Algo::MinElementBy(Lamps, [](const FLamp& Lamp) { return Lamp.Born + Lamp.Time; });
	}
	else if (!Free)
	{
		UPointLightComponent* Light = Attach<UPointLightComponent>(GetHolder());
		Light->CastShadows = false;
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->VolumetricScatteringIntensity = 0.6f;
		Light->bAffectReflection = false;
		Light->RegisterComponent();
		Free = &Lamps.AddDefaulted_GetRef();
		Free->Light = Light;
	}
	*Free = { Free->Light, Now(), Time, MindUnits::Candelas(Energy, 1.0, LampReference), true };
	Free->Light->SetWorldLocation(At);
	Free->Light->SetLightColor(Color);
	Free->Light->SetAttenuationRadius(Range);
	Free->Light->SetIntensity(Free->Peak);
	Free->Light->SetVisibility(true);
}

void UMindFx::Mark(EMindMark Kind, const FVector& At, double Radius, const FLinearColor& Color, double Time, double Open)
{
	FStain* Free = Stains.FindByPredicate([&](const FStain& Stain) { return Stain.Until <= Now() && Stain.Decal.IsValid(); });
	if (!Free && Stains.Num() >= MaxStains)
	{
		Free = Algo::MinElementBy(Stains, [](const FStain& Stain) { return Stain.Until; });
	}
	else if (!Free)
	{
		UDecalComponent* Decal = Attach<UDecalComponent>(GetHolder());
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Art().Find<UMaterialInterface>(TEXT("mark")), Decal);
		Decal->SetDecalMaterial(Material);
		Decal->SetFadeScreenSize(0.0f);
		Decal->RegisterComponent();
		Free = &Stains.AddDefaulted_GetRef();
		Free->Decal = Decal;
		Free->Material = Material;
	}
	Free->Until = Now() + Time;
	UMaterialInstanceDynamic& Material = *Free->Material;
	Material.SetVectorParameterValue(TEXT("Tint"), Color);
	Material.SetScalarParameterValue(TEXT("Mode"), Kind == EMindMark::Blood ? 1.0f : 0.0f);
	Material.SetScalarParameterValue(TEXT("Radius"), Radius / 100.0);
	Material.SetScalarParameterValue(TEXT("Roughness"), Kind == EMindMark::Blood ? 0.12f : 0.85f);
	Material.SetVectorParameterValue(TEXT("Clock"), FLinearColor(Now(), Time, Seed(), Open));
	Free->Decal->DecalSize = FVector(DecalDepth, Radius, Radius);
	Free->Decal->SetWorldLocationAndRotation(FVector(At.X, At.Y, FMath::Max(GetFloor(At), At.Z - 60.0)), FRotator(-90.0, FMath::FRandRange(0.0, 360.0), 0.0));
	Free->Decal->MarkRenderStateDirty();
	Free->Decal->SetVisibility(true);
}

UMindFx::FGhost UMindFx::MakeGhost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts)
{
	FGhost Result;
	USkinnedMeshComponent* Leader = nullptr;
	for (const USkeletalMeshComponent* Part : Parts)
	{
		USkinnedMeshComponent* Copy = nullptr;
		if (!Leader)
		{
			Copy = Leader = Attach<UPoseableMeshComponent>(GetHolder());
		}
		else
		{
			Copy = Attach<USkeletalMeshComponent>(GetHolder());
			Copy->SetLeaderPoseComponent(Leader);
		}
		Plain(*Copy);
		Copy->SetSkinnedAssetAndUpdate(Part->GetSkinnedAsset());
		for (int32 Slot = 0; Slot < Copy->GetNumMaterials(); ++Slot)
		{
			Copy->SetMaterial(Slot, Art().Find<UMaterialInterface>(TEXT("ghost")));
		}
		Copy->SetVisibility(false);
		Copy->RegisterComponent();
		Result.Parts.Add(Copy);
	}
	return Result;
}

void UMindFx::Ghost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts, const FLinearColor& Color, double Time)
{
	if (Parts.IsEmpty())
	{
		return;
	}
	FGhost* Free = Ghosts.FindByPredicate([&](const FGhost& Ghost) { return Ghost.Until <= Now(); });
	if (!Free)
	{
		Free = Ghosts.Num() < MaxGhosts ? &Ghosts.Add_GetRef(MakeGhost(Parts)) : Algo::MinElementBy(Ghosts, [](const FGhost& Ghost) { return Ghost.Until; });
	}
	Free->Until = Now() + Time;
	const FTransform At = Parts[0]->GetComponentTransform();
	for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Free->Parts)
	{
		if (!Part.IsValid())
		{
			continue;
		}
		Part->SetWorldTransform(At);
		Send(*Part, Color, FVector4f(Now(), Time, Seed(), 1.0f), FVector4f(1.0f, 1.0f, 1.0f, 0.0f));
		Part->SetVisibility(true);
	}
	if (UPoseableMeshComponent* Leader = Cast<UPoseableMeshComponent>(Free->Parts[0].Get()))
	{
		Leader->CopyPoseFromSkeletalComponent(Parts[0]);
	}
}

void UMindFx::WarmUp(const FVector& At, TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts)
{
	for (const TCHAR* Key : { TEXT("sparks"), TEXT("embers"), TEXT("straw"), TEXT("smoke"), TEXT("drops"), TEXT("mote"), TEXT("shade"), TEXT("miasma"), TEXT("blood") })
	{
		Burst(Key, At, FVector::UpVector);
	}
	for (const TCHAR* Key : { TEXT("flare"), TEXT("impact"), TEXT("ring"), TEXT("glow") })
	{
		Sprite({ Key, At });
	}
	Crescent(At, 0.0, 0.0, 100.0, FLinearColor::White, 0.2);
	Shock(At, 100.0, FLinearColor::White, 1.0, 0.2);
	Flash(At, FLinearColor::White, 1.0, 100.0, 0.2);
	Mark(EMindMark::Blood, At, 50.0, FLinearColor::Red, 0.2, 0.1);
	Mark(EMindMark::Cracks, At, 50.0, FLinearColor::Red, 0.2, 0.1);
	Ghost(Parts, FLinearColor::White, 0.2);
}

void UMindFx::Clear()
{
	for (FPiece& Piece : Pieces)
	{
		Piece.Until = 0.0;
	}
	for (FLamp& Lamp : Lamps)
	{
		Lamp.Born = -UE_BIG_NUMBER;
	}
	for (FStain& Stain : Stains)
	{
		Stain.Until = 0.0;
	}
	for (FGhost& Ghost : Ghosts)
	{
		Ghost.Until = 0.0;
	}
}

void UMindFx::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Time = Now();
	for (FPiece& Piece : Pieces)
	{
		if (Piece.Until <= Time && Piece.Component.IsValid() && Piece.Component->IsVisible())
		{
			Piece.Component->SetVisibility(false);
		}
	}
	for (FLamp& Lamp : Lamps)
	{
		if (Lamp.bOn && Lamp.Light.IsValid())
		{
			const double Left = 1.0 - (Time - Lamp.Born) / Lamp.Time;
			Lamp.bOn = Left > 0.0;
			Lamp.Light->SetVisibility(Lamp.bOn);
			Lamp.Light->SetIntensity(Lamp.Peak * FMath::Square(FMath::Max(Left, 0.0)));
		}
	}
	for (FStain& Stain : Stains)
	{
		if (Stain.Until <= Time && Stain.Decal.IsValid() && Stain.Decal->IsVisible())
		{
			Stain.Decal->SetVisibility(false);
		}
	}
	for (FGhost& Ghost : Ghosts)
	{
		if (Ghost.Until <= Time && Ghost.Parts[0].IsValid() && Ghost.Parts[0]->IsVisible())
		{
			for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Ghost.Parts)
			{
				Part->SetVisibility(false);
			}
		}
	}
}

int32 UMindFx::CountActive() const
{
	const double Time = Now();
	return Algo::CountIf(Pieces, [&](const FPiece& Piece) { return Piece.Until > Time; }) + Algo::CountIf(Lamps, [](const FLamp& Lamp) { return Lamp.bOn; })
		+ Algo::CountIf(Stains, [&](const FStain& Stain) { return Stain.Until > Time; }) + Algo::CountIf(Ghosts, [&](const FGhost& Ghost) { return Ghost.Until > Time; });
}

TStatId UMindFx::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindFx, STATGROUP_Tickables);
}
