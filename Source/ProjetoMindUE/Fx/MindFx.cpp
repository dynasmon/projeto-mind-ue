#include "Fx/MindFx.h"

#include "Algo/Compare.h"
#include "Algo/Count.h"
#include "Algo/MinElement.h"
#include "Algo/Transform.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindOptions.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindUnits.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fx/MindHand.h"
#include "Fx/MindTail.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	using EPool = FMindFxHandle::EPool;

	/** Posições nos dados próprios de cada peça, as mesmas de Scripts/mind_materiais_efeitos.py. */
	constexpr int32 TintSlot = 0;
	constexpr int32 ClockSlot = 4;
	constexpr int32 ShapeSlot = 8;
	constexpr int32 ReachSlot = 12;

	constexpr int32 MaxLamps = 14;
	constexpr int32 MaxStains = 32;
	/** Pós-imagens ao mesmo tempo, em cada roupa. */
	constexpr int32 MaxGhosts = 8;
	/** Segundos que a mão do abismo espera por outro pedido antes de sumir. */
	constexpr double PalmPatience = 0.05;
	/** A que distância as luzes de clarão valem o mesmo que na Godot, em metros. */
	constexpr double LampReference = 1.5;
	constexpr double MarkDepth = 25.0;
	constexpr double SigilDepth = 45.0;
	/** Duração, no relógio do material, de uma peça que só some quando a soltam. */
	constexpr float Endless = 1e6f;
	/** Quanto a caveira de fumaça sobe, e de onde parte. */
	constexpr double HauntRise = 210.0;
	constexpr double HauntStart = 20.0;

	const UMindCatalog& Art() { return MindData::Catalog(TEXT("Fx")); }
	UMaterialInterface* Paint(FName Key) { return Art().Find<UMaterialInterface>(Key); }
	FName MeshOf(FName Recipe) { return *FString::Printf(TEXT("mesh_%s"), *Recipe.ToString()); }
	float Seed() { return FMath::FRandRange(0.0f, 1000.0f); }
	FVector4f Span(const FVector& From, const FVector& To) { return FVector4f(FVector3f(To - From), 0.0f); }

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

	/** Vida de uma partícula da receita, e quanto o jato inteiro dura. */
	TTuple<double, double> GetTiming(const UMaterialInterface& Recipe)
	{
		FLinearColor Timing;
		Recipe.GetVectorParameterValue(TEXT("Timing"), Timing);
		return { Timing.R, Timing.R * (2.0 - Timing.G) };
	}
}

template <typename T>
T* UMindFx::Find(TArray<T>& Pool, const FMindFxHandle& Handle, FMindFxHandle::EPool Kind)
{
	return Handle.Pool == Kind && Pool.IsValidIndex(Handle.Index) && Pool[Handle.Index].Serial == Handle.Serial ? &Pool[Handle.Index] : nullptr;
}

template <typename T>
FMindFxHandle UMindFx::Give(TArray<T>& Pool, T& Entry, FMindFxHandle::EPool Kind)
{
	return { Kind, static_cast<int32>(&Entry - Pool.GetData()), Entry.Serial };
}

double UMindFx::Now() const
{
	return GetWorld()->GetTimeSeconds();
}

FVector UMindFx::GetCamera() const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	return Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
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

double UMindFx::GetFloor(const FVector& At) const
{
	FHitResult Hit;
	const FVector Up(0.0, 0.0, 30.0);
	return GetWorld()->LineTraceSingleByObjectType(Hit, At + Up, At - Up * 20.0, FCollisionObjectQueryParams(ECC_WorldStatic)) ? Hit.ImpactPoint.Z : At.Z - 1000.0;
}

// --- peças --------------------------------------------------------------------------------------

void UMindFx::Send(UPrimitiveComponent& Piece, const FLook& Look)
{
	Piece.SetCustomPrimitiveDataVector4(TintSlot, FVector4(Look.Tint));
	Piece.SetCustomPrimitiveDataVector4(ClockSlot, FVector4(Look.Clock));
	Piece.SetCustomPrimitiveDataVector4(ShapeSlot, FVector4(Look.Shape));
	Piece.SetCustomPrimitiveDataVector4(ReachSlot, FVector4(Look.Reach));
}

FMindFxHandle UMindFx::Place(FName Mesh, UMaterialInterface* Material, const FTransform& At, const FLook& Look, double Seconds)
{
	UStaticMesh* Shape = Art().Find<UStaticMesh>(Mesh);
	FPiece* Free = Pieces.FindByPredicate([&](const FPiece& Piece) { return Piece.Until <= Now() && Piece.Component.IsValid() && Piece.Component->GetStaticMesh() == Shape; });
	if (!Free)
	{
		UStaticMeshComponent* Piece = Attach<UStaticMeshComponent>(GetHolder());
		Plain(*Piece);
		Piece->SetStaticMesh(Shape);
		Free = &Pieces.AddDefaulted_GetRef();
		Free->Component = Piece;
		Piece->SetVisibility(false);
		Piece->RegisterComponent();
	}
	UStaticMeshComponent& Piece = *Free->Component;
	Piece.SetMaterial(0, Material);
	Piece.SetWorldTransform(At);
	Send(Piece, Look);
	Piece.SetVisibility(true);
	++Free->Serial;
	Free->Until = Now() + Seconds;
	Free->Look = Look;
	Free->StreamLife = 0.0;
	return Give(Pieces, *Free, EPool::Piece);
}

void UMindFx::Burst(FName Key, const FVector& At, const FVector& Direction, const FLinearColor& Tint, double Amount, double Reach)
{
	UMaterialInterface* Recipe = Paint(Key);
	const double Seconds = GetTiming(*Recipe).Get<1>();
	const FTransform Aimed(FRotationMatrix::MakeFromX(Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).ToQuat(), At);
	Place(MeshOf(Key), Recipe, Aimed, { Tint, FVector4f(Now(), Seconds, FMath::FloorToFloat(Seed()), Amount), FVector4f(Reach, 0.0f, 0.0f, GetFloor(At)) }, Seconds);
}

FMindFxHandle UMindFx::Stream(FName Key, const FVector& At, const FLinearColor& Tint, double Amount, double Reach)
{
	UMaterialInterface* Recipe = Paint(Key);
	const FTransform Aimed(FRotationMatrix::MakeFromX(FVector::UpVector).ToQuat(), At);
	const FMindFxHandle Handle = Place(MeshOf(Key), Recipe, Aimed, { Tint, FVector4f(Now(), -1.0f, FMath::FloorToFloat(Seed()), Amount), FVector4f(Reach, 0.0f, 0.0f, GetFloor(At)) }, UE_BIG_NUMBER);
	Pieces[Handle.Index].StreamLife = GetTiming(*Recipe).Get<0>();
	return Handle;
}

void UMindFx::Sprite(const FMindSprite& Sprite)
{
	Place(TEXT("mesh_quad"), Paint(Sprite.Key), FTransform(Sprite.At), { Sprite.Color, FVector4f(Now(), Sprite.Time, FMath::FRandRange(0.0f, UE_TWO_PI), 1.0f), FVector4f(Sprite.From, Sprite.To, Sprite.Fade, Sprite.bFlat) }, Sprite.Time);
}

void UMindFx::Shock(const FMindShock& Shock)
{
	// rente ao chão, o relevo das pedras cobriria o anel deitado
	const FVector At = Shock.At + FVector(0.0, 0.0, Shock.bFlat ? 10.0 : 0.0);
	Place(TEXT("mesh_quad"), Paint(TEXT("shock")), FTransform(At), { Shock.Color, FVector4f(Now(), Shock.Time, 0.0f, 1.0f), FVector4f(Shock.Radius, Shock.Force, Shock.bPure, Shock.bFlat) }, Shock.Time);
	OnShock.Broadcast(Shock);
}

void UMindFx::Crescent(const FVector& At, double Yaw, double Tilt, double Radius, const FLinearColor& Color, double Time)
{
	// o arco da malha abre para -Y
	const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Yaw + 90.0)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Tilt));
	Place(TEXT("mesh_crescent"), Paint(TEXT("crescent")), FTransform(Turn, At, FVector(Radius / 100.0)), { Color, FVector4f(Now(), Time, Seed(), 1.0f), FVector4f(0.0f, 1.0f, 0.0f, 0.0f) }, Time);
}

FMindFxHandle UMindFx::HoldCrescent(const FTransform& At, const FLinearColor& Color, double Stay, double Fade)
{
	return Place(TEXT("mesh_crescent"), Paint(TEXT("crescent")), At, { Color, FVector4f(Now() + Stay, Fade, Seed(), 1.0f) }, Stay + Fade);
}

void UMindFx::Pillar(const FMindPillar& Pillar)
{
	const FTransform At(FQuat::Identity, Pillar.At, FVector(Pillar.Radius, Pillar.Radius, Pillar.Tall) / 100.0);
	Place(TEXT("mesh_tube"), Paint(TEXT("pillar")), At, { Pillar.Color, FVector4f(Now(), Pillar.Time, Seed(), 1.0f), FVector4f(Pillar.Flow, Pillar.Hard, Pillar.Drop, 0.0f) }, Pillar.Time);
}

void UMindFx::Beam(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth, double Time)
{
	Place(TEXT("mesh_line"), Paint(TEXT("beam")), FTransform(From), { Color, FVector4f(Now(), Time, 0.0f, 1.0f), FVector4f(HalfWidth, 0.0f, 0.0f, 0.0f), Span(From, To) }, Time);
}

void UMindFx::Bolt(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth, double Time, double Jag)
{
	Place(TEXT("mesh_strip"), Paint(TEXT("bolt")), FTransform(From), { Color, FVector4f(Now(), Time, Seed(), 1.0f), FVector4f(HalfWidth, Jag, 0.0f, 1.0f), Span(From, To) }, Time);
}

FMindFxHandle UMindFx::HoldCut(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth)
{
	return Place(TEXT("mesh_strip"), Paint(TEXT("bolt")), FTransform(From), { Color, FVector4f(Now(), Endless, Seed(), 1.0f), FVector4f(HalfWidth, 0.0f, 1.0f, 1.0f), Span(From, To) }, UE_BIG_NUMBER);
}

FMindFxHandle UMindFx::HoldBeam(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth)
{
	return Place(TEXT("mesh_line"), Paint(TEXT("beam")), FTransform(From), { Color, FVector4f(Now(), Endless, 0.0f, 1.0f), FVector4f(HalfWidth, 0.0f, 0.0f, 0.0f), Span(From, To) }, UE_BIG_NUMBER);
}

FMindFxHandle UMindFx::HoldBolt(const FVector& From, const FVector& To, const FLinearColor& Color, double HalfWidth, double Jag)
{
	return Place(TEXT("mesh_strip"), Paint(TEXT("bolt")), FTransform(From), { Color, FVector4f(Now(), Endless, Seed(), 1.0f), FVector4f(HalfWidth, Jag, 0.0f, 1.0f), Span(From, To) }, UE_BIG_NUMBER);
}

FMindFxHandle UMindFx::HoldMesh(FName Mesh, FName Material, const FTransform& At, const FLinearColor& Color, const FVector4f& Shape)
{
	return Place(Mesh, Paint(Material), At, { Color, FVector4f(Now(), Endless, Seed(), 1.0f), Shape }, UE_BIG_NUMBER);
}

void UMindFx::Haunt(const FVector& At, double Yaw, double Size, const FLinearColor& Color, double Time)
{
	// a malha olha para +Y; a testa pende um pouco para trás
	const FQuat Turn = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Yaw - 90.0)) * FQuat(FVector::XAxisVector, 0.12);
	Place(TEXT("mesh_skull"), Paint(TEXT("haunt")), FTransform(Turn, At + FVector(0.0, 0.0, HauntStart), FVector(Size)), { Color, FVector4f(Now(), Time, Seed(), 1.0f), FVector4f(HauntRise, 0.0f, 0.0f, 0.0f) }, Time);
}

// --- grupos de corpos iguais --------------------------------------------------------------------

FMindFxHandle UMindFx::Group(FName Mesh, FName Material, TArrayView<const FMindCopy> Copies, const FLook& Look, double Seconds)
{
	UStaticMesh* Shape = Art().Find<UStaticMesh>(Mesh);
	FSwarm* Free = Swarms.FindByPredicate([&](const FSwarm& Swarm) { return Swarm.Until <= Now() && Swarm.Component.IsValid() && Swarm.Component->GetStaticMesh() == Shape; });
	if (!Free)
	{
		UInstancedStaticMeshComponent* Body = Attach<UInstancedStaticMeshComponent>(GetHolder());
		Plain(*Body);
		Body->SetStaticMesh(Shape);
		Body->SetNumCustomDataFloats(2);
		Body->SetVisibility(false);
		Body->RegisterComponent();
		Free = &Swarms.AddDefaulted_GetRef();
		Free->Component = Body;
	}
	UInstancedStaticMeshComponent& Body = *Free->Component;
	TArray<FTransform> Places;
	Algo::Transform(Copies, Places, &FMindCopy::At);
	Body.ClearInstances();
	Body.SetMaterial(0, Paint(Material));
	Body.AddInstances(Places, false, true);
	for (int32 Index = 0; Index < Copies.Num(); ++Index)
	{
		const float Own[] = { Copies[Index].Delay, Copies[Index].Seed };
		Body.SetCustomData(Index, Own);
	}
	Send(Body, Look);
	Body.SetVisibility(true);
	++Free->Serial;
	Free->Until = Now() + Seconds;
	Free->Look = Look;
	return Give(Swarms, *Free, EPool::Swarm);
}

void UMindFx::Sprout(FName Mesh, FName Material, TArrayView<const FMindCopy> Copies, const FLinearColor& Color, double Grow, double Stay, double Fade)
{
	const double Seconds = Grow + Stay + Fade;
	Group(Mesh, Material, Copies, { Color, FVector4f(Now(), Seconds, 0.0f, 1.0f), FVector4f(Grow, Stay, Fade, 0.0f) }, Seconds);
}

FMindFxHandle UMindFx::HoldSwarm(FName Mesh, FName Material, TArrayView<const FMindCopy> Copies, const FLinearColor& Color, double Wait, double Grow)
{
	return Group(Mesh, Material, Copies, { Color, FVector4f(Now() + Wait, Endless, 0.0f, 1.0f), FVector4f(Grow, Endless, 1.0f, 0.0f) }, UE_BIG_NUMBER);
}

void UMindFx::MoveSwarm(const FMindFxHandle& Handle, TArrayView<const FTransform> Places)
{
	if (const FSwarm* Swarm = Find(Swarms, Handle, EPool::Swarm); Swarm && Swarm->Component.IsValid())
	{
		Swarm->Component->BatchUpdateInstancesTransforms(0, Places, true, true, true);
	}
}

void UMindFx::Hand(const FVector& At, double Yaw, const FLinearColor& Color, double Rise, double Grip, double Life)
{
	if (!Palm.IsValid())
	{
		UMindHand* Made = Attach<UMindHand>(GetHolder());
		Plain(*Made);
		Made->SetVisibility(false);
		Made->RegisterComponent();
		Palm = Made;
	}
	Palm->Pose(At, Yaw, Rise, Grip, Now());
	Send(*Palm, { Color, FVector4f(Now(), Endless, 0.0f, 1.0f), FVector4f(Life, 0.0f, 0.0f, 0.0f) });
	Palm->SetVisibility(true);
	PalmUntil = Now() + PalmPatience;
}

// --- luzes --------------------------------------------------------------------------------------

FMindFxHandle UMindFx::Light(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Time, double Fog)
{
	FLamp* Free = Lamps.FindByPredicate([&](const FLamp& Lamp) { return Lamp.Until <= Now() && Lamp.Light.IsValid(); });
	if (!Free && Lamps.Num() >= MaxLamps)
	{
		// todas acesas: cede a que está mais perto de apagar
		Free = Algo::MinElementBy(Lamps, [](const FLamp& Lamp) { return Lamp.Until; });
	}
	else if (!Free)
	{
		UPointLightComponent* Bulb = Attach<UPointLightComponent>(GetHolder());
		Bulb->CastShadows = false;
		Bulb->IntensityUnits = ELightUnits::Candelas;
		Bulb->bAffectReflection = false;
		Bulb->RegisterComponent();
		Free = &Lamps.AddDefaulted_GetRef();
		Free->Light = Bulb;
	}
	++Free->Serial;
	Free->Born = Now();
	Free->Time = Time;
	Free->Until = Time > 0.0 ? Now() + Time : UE_BIG_NUMBER;
	Free->Peak = MindUnits::Candelas(Energy, 1.0, LampReference);
	Free->Light->SetWorldLocation(At);
	Free->Light->SetLightColor(Color);
	Free->Light->SetAttenuationRadius(Range);
	Free->Light->SetVolumetricScatteringIntensity(Fog);
	Free->Light->SetIntensity(Free->Peak);
	Free->Light->SetVisibility(true);
	return Give(Lamps, *Free, EPool::Lamp);
}

void UMindFx::Flash(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Time)
{
	Light(At, Color, Energy, Range, Time);
}

FMindFxHandle UMindFx::HoldLamp(const FVector& At, const FLinearColor& Color, double Energy, double Range, double Fog)
{
	return Light(At, Color, Energy, Range, 0.0, Fog);
}

// --- chão ---------------------------------------------------------------------------------------

UMindFx::FStain& UMindFx::Stamp(bool bSigil, const FVector& At, double Radius, double Seconds)
{
	FStain* Free = Stains.FindByPredicate([&](const FStain& Stain) { return Stain.Until <= Now() && Stain.Decal.IsValid(); });
	if (!Free && Stains.Num() >= MaxStains)
	{
		Free = Algo::MinElementBy(Stains, [](const FStain& Stain) { return Stain.Until; });
	}
	else if (!Free)
	{
		UDecalComponent* Decal = Attach<UDecalComponent>(GetHolder());
		Free = &Stains.AddDefaulted_GetRef();
		Free->Decal = Decal;
		Free->Mark = Paints.Add_GetRef(UMaterialInstanceDynamic::Create(Paint(TEXT("mark")), this));
		Free->Sigil = Paints.Add_GetRef(UMaterialInstanceDynamic::Create(Paint(TEXT("sigil")), this));
		Decal->SetFadeScreenSize(0.0f);
		Decal->RegisterComponent();
	}
	++Free->Serial;
	Free->Until = Now() + Seconds;
	Free->Radius = Radius;
	UDecalComponent& Decal = *Free->Decal;
	const double Depth = bSigil ? SigilDepth : MarkDepth;
	Decal.SetDecalMaterial(bSigil ? Free->Sigil.Get() : Free->Mark.Get());
	Decal.SetSortOrder(bSigil);
	Decal.DecalSize = FVector(Depth, Radius, Radius);
	Decal.SetWorldLocationAndRotation(FVector(At.X, At.Y, FMath::Max(GetFloor(At), At.Z - 60.0)), FRotator(-90.0, bSigil ? 0.0 : FMath::FRandRange(0.0, 360.0), 0.0));
	Decal.MarkRenderStateDirty();
	Decal.SetVisibility(true);
	return *Free;
}

void UMindFx::Mark(EMindMark Kind, const FVector& At, double Radius, const FLinearColor& Color, double Time, double Open)
{
	if (Kind == EMindMark::Blood && !MindOptions::Get().bGameBlood)
	{
		return;
	}
	UMaterialInstanceDynamic& Material = *Stamp(false, At, Radius, Time).Mark;
	Material.SetVectorParameterValue(TEXT("Tint"), Color);
	Material.SetScalarParameterValue(TEXT("Mode"), static_cast<float>(Kind));
	Material.SetScalarParameterValue(TEXT("Radius"), Radius / 100.0);
	Material.SetScalarParameterValue(TEXT("Roughness"), Kind == EMindMark::Blood ? 0.12f : 0.85f);
	Material.SetVectorParameterValue(TEXT("Clock"), FLinearColor(Now(), Time, Seed(), Open));
}

UMindFx::FStain& UMindFx::Seal(const FMindSigil& Sigil)
{
	FStain& Stain = Stamp(true, Sigil.At, Sigil.Radius, Sigil.Time);
	const FVector At = Stain.Decal->GetComponentLocation();
	UMaterialInstanceDynamic& Material = *Stain.Sigil;
	Material.SetVectorParameterValue(TEXT("Center"), FLinearColor(At.X, At.Y, At.Z, Sigil.Radius));
	Material.SetVectorParameterValue(TEXT("Tint"), Sigil.Color);
	Material.SetScalarParameterValue(TEXT("Style"), static_cast<float>(Sigil.Style));
	Material.SetVectorParameterValue(TEXT("Clock"), FLinearColor(Now(), Sigil.Time, Sigil.Open, Sigil.Spin));
	Material.SetScalarParameterValue(TEXT("Fill"), -1.0f);
	Material.SetVectorParameterValue(TEXT("Fade"), FLinearColor(1e9f, 1.0f, 0.0f, 0.0f));
	Material.SetScalarParameterValue(TEXT("Pure"), Sigil.bPure ? 1.0f : 0.0f);
	Material.SetScalarParameterValue(TEXT("Alpha"), Sigil.Alpha);
	return Stain;
}

void UMindFx::Sigil(const FMindSigil& Sigil)
{
	Seal(Sigil);
}

FMindFxHandle UMindFx::HoldSigil(FMindSigil Sigil)
{
	Sigil.Time = Endless;
	return Give(Stains, Seal(Sigil), EPool::Stain);
}

FMindFxHandle UMindFx::HoldDanger(const FVector& At, double Radius, const FLinearColor& Color)
{
	const FMindFxHandle Handle = Give(Stains, Seal({ FMindSigil::EStyle::Danger, At, Radius, Color, Endless, 1.0, 0.8 }), EPool::Stain);
	Fill(Handle, 0.0);
	return Handle;
}

// --- caudas e pós-imagens -----------------------------------------------------------------------

FMindFxHandle UMindFx::HoldTail(const FLinearColor& Color, double HalfWidth, double Seconds)
{
	FTail* Free = Tails.FindByPredicate([&](const FTail& Tail) { return Tail.Until <= Now() && Tail.Strip.IsValid(); });
	if (!Free)
	{
		UMindTail* Strip = Attach<UMindTail>(GetHolder());
		Strip->RegisterComponent();
		Free = &Tails.AddDefaulted_GetRef();
		Free->Strip = Strip;
	}
	++Free->Serial;
	Free->Until = UE_BIG_NUMBER;
	Free->Strip->Begin(Color, HalfWidth, Seconds);
	return Give(Tails, *Free, EPool::Tail);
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
			Copy->SetMaterial(Slot, Paint(TEXT("ghost")));
		}
		Copy->SetVisibility(false);
		Copy->RegisterComponent();
		Result.Parts.Add(Copy);
	}
	return Result;
}

void UMindFx::Ghost(TArrayView<const TObjectPtr<USkeletalMeshComponent>> Parts, const FLinearColor& Color, double Time, TOptional<FTransform> At)
{
	if (Parts.IsEmpty())
	{
		return;
	}
	// cada classe tem a sua roupa: uma pós-imagem só serve a quem veste as mesmas partes
	const auto Fits = [&](const FGhost& Ghost)
	{
		return Algo::CompareBy(Ghost.Parts, Parts, [](const auto& Part) -> const USkinnedAsset* { const USkinnedMeshComponent* Body = Cast<USkinnedMeshComponent>(Part.Get()); return Body ? Body->GetSkinnedAsset() : nullptr; });
	};
	FGhost* Free = nullptr;
	int32 Same = 0;
	for (FGhost& Ghost : Ghosts)
	{
		if (Fits(Ghost))
		{
			++Same;
			Free = !Free || Ghost.Until < Free->Until ? &Ghost : Free;
		}
	}
	if (!Free || (Free->Until > Now() && Same < MaxGhosts))
	{
		Free = &Ghosts.Add_GetRef(MakeGhost(Parts));
	}
	Free->Until = Now() + Time;
	const FTransform Place = At.Get(Parts[0]->GetComponentTransform());
	for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Free->Parts)
	{
		if (!Part.IsValid())
		{
			continue;
		}
		Part->SetWorldTransform(Place);
		Send(*Part, { Color, FVector4f(Now(), Time, Seed(), 1.0f), FVector4f(1.0f, 1.0f, 1.0f, 0.0f) });
		Part->SetVisibility(true);
	}
	if (UPoseableMeshComponent* Leader = Cast<UPoseableMeshComponent>(Free->Parts[0].Get()))
	{
		Leader->CopyPoseFromSkeletalComponent(Parts[0]);
	}
}

// --- peças seguras ------------------------------------------------------------------------------

void UMindFx::Move(const FMindFxHandle& Handle, const FTransform& At)
{
	if (FPiece* Piece = Find(Pieces, Handle, EPool::Piece); Piece && Piece->Component.IsValid())
	{
		UStaticMeshComponent& Body = *Piece->Component;
		if (Piece->StreamLife <= 0.0)
		{
			Body.SetWorldTransform(At);
			return;
		}
		// as partículas nascem onde a fonte estava: o material precisa saber a velocidade dela
		if (const double Delta = GetWorld()->GetDeltaSeconds(); Delta > 0.0)
		{
			const FVector3f Velocity((At.GetTranslation() - Body.GetComponentLocation()) / Delta);
			Piece->Look.Reach = FVector4f(Velocity, 0.0f);
			Body.SetCustomPrimitiveDataVector4(ReachSlot, FVector4(Piece->Look.Reach));
		}
		Body.SetWorldLocation(At.GetTranslation());
	}
	else if (const FLamp* Lamp = Find(Lamps, Handle, EPool::Lamp); Lamp && Lamp->Light.IsValid())
	{
		Lamp->Light->SetWorldLocation(At.GetTranslation());
	}
	else if (const FStain* Stain = Find(Stains, Handle, EPool::Stain); Stain && Stain->Decal.IsValid())
	{
		const FVector Place = At.GetTranslation();
		Stain->Decal->SetWorldLocation(Place);
		Stain->Sigil->SetVectorParameterValue(TEXT("Center"), FLinearColor(Place.X, Place.Y, Place.Z, Stain->Radius));
	}
	else if (const FTail* Tail = Find(Tails, Handle, EPool::Tail); Tail && Tail->Strip.IsValid())
	{
		Tail->Strip->Push(At.GetTranslation(), Now());
	}
}

void UMindFx::Stretch(const FMindFxHandle& Handle, const FVector& From, const FVector& To)
{
	if (FPiece* Piece = Find(Pieces, Handle, EPool::Piece); Piece && Piece->Component.IsValid())
	{
		Piece->Look.Reach = Span(From, To);
		Piece->Component->SetWorldLocation(From);
		Piece->Component->SetCustomPrimitiveDataVector4(ReachSlot, FVector4(Piece->Look.Reach));
	}
}

void UMindFx::Form(const FMindFxHandle& Handle, const FVector4f& Shape)
{
	if (FPiece* Piece = Find(Pieces, Handle, EPool::Piece); Piece && Piece->Component.IsValid())
	{
		Piece->Look.Shape = Shape;
		Piece->Component->SetCustomPrimitiveDataVector4(ShapeSlot, FVector4(Shape));
	}
}

void UMindFx::Fill(const FMindFxHandle& Handle, double Share)
{
	if (const FStain* Stain = Find(Stains, Handle, EPool::Stain); Stain && Stain->Sigil.IsValid())
	{
		Stain->Sigil->SetScalarParameterValue(TEXT("Fill"), FMath::Clamp(Share, 0.02, 1.0));
	}
}

void UMindFx::Dim(const FMindFxHandle& Handle, double Force)
{
	if (const FLamp* Lamp = Find(Lamps, Handle, EPool::Lamp); Lamp && Lamp->Light.IsValid())
	{
		Lamp->Light->SetIntensity(Lamp->Peak * Force);
	}
	else if (const FStain* Stain = Find(Stains, Handle, EPool::Stain); Stain && Stain->Sigil.IsValid())
	{
		Stain->Sigil->SetScalarParameterValue(TEXT("Alpha"), Force);
	}
}

void UMindFx::Tune(const FMindFxHandle& Handle, double Force, double HalfWidth)
{
	if (FPiece* Piece = Find(Pieces, Handle, EPool::Piece); Piece && Piece->Component.IsValid())
	{
		Form(Handle, FVector4f(HalfWidth, Piece->Look.Shape.Y, Piece->Look.Shape.Z, Force));
	}
}

void UMindFx::Release(FMindFxHandle& Handle, double Fade)
{
	if (FPiece* Piece = Find(Pieces, Handle, EPool::Piece); Piece && Piece->Component.IsValid())
	{
		if (Piece->StreamLife > 0.0)
		{
			// as partículas que já saíram terminam a vida delas
			Piece->Look.Reach.W = Now();
			Piece->Component->SetCustomPrimitiveDataVector4(ReachSlot, FVector4(Piece->Look.Reach));
			Fade = Piece->StreamLife;
		}
		else if (Fade > 0.0)
		{
			Piece->Look.Clock.X = Now();
			Piece->Look.Clock.Y = Fade;
			Piece->Component->SetCustomPrimitiveDataVector4(ClockSlot, FVector4(Piece->Look.Clock));
		}
		Piece->Until = Now() + Fade;
	}
	else if (FSwarm* Swarm = Find(Swarms, Handle, EPool::Swarm); Swarm && Swarm->Component.IsValid())
	{
		// daqui em diante só contam os segundos até sumir
		Swarm->Look.Clock = FVector4f(Now(), FMath::Max(Fade, 0.01), 0.0f, 1.0f);
		Swarm->Look.Shape = FVector4f(ForceInitToZero);
		Send(*Swarm->Component, Swarm->Look);
		Swarm->Until = Now() + Fade;
	}
	else if (FLamp* Lamp = Find(Lamps, Handle, EPool::Lamp); Lamp && Lamp->Light.IsValid())
	{
		Lamp->Peak = Lamp->Light->Intensity;
		Lamp->Born = Now();
		Lamp->Time = FMath::Max(Fade, 0.05);
		Lamp->Until = Now() + Lamp->Time;
	}
	else if (FStain* Stain = Find(Stains, Handle, EPool::Stain); Stain && Stain->Sigil.IsValid())
	{
		Stain->Sigil->SetVectorParameterValue(TEXT("Fade"), FLinearColor(Now(), FMath::Max(Fade, 0.01), 0.0f, 0.0f));
		Stain->Until = Now() + Fade;
	}
	else if (FTail* Tail = Find(Tails, Handle, EPool::Tail); Tail && Tail->Strip.IsValid())
	{
		Tail->Until = Now() + Tail->Strip->GetLife();
	}
	Handle = {};
}

// --- a cada quadro ------------------------------------------------------------------------------

void UMindFx::WarmUp(const FVector& At)
{
	for (const TCHAR* Key : { TEXT("sparks"), TEXT("embers"), TEXT("straw"), TEXT("smoke"), TEXT("drops"), TEXT("mote"), TEXT("shade"), TEXT("miasma"), TEXT("blood"), TEXT("wake"), TEXT("lick"), TEXT("bolt_spark"), TEXT("petal"), TEXT("feather"), TEXT("debris"), TEXT("flame"), TEXT("suck"), TEXT("glass"), TEXT("raven") })
	{
		Burst(Key, At, FVector::UpVector);
	}
	for (const TCHAR* Key : { TEXT("flare"), TEXT("impact"), TEXT("ring"), TEXT("glow") })
	{
		Sprite({ Key, At });
	}
	constexpr double Time = 0.2;
	const FVector Ground = At - FVector(0.0, 0.0, 85.0);
	const FVector Aside = At + FVector(60.0, 60.0, 30.0);
	const FLinearColor White = FLinearColor::White;
	Crescent(At, 0.0, 0.0, 100.0, White, Time);
	Shock({ At });
	Beam(At, Aside, White, 2.0, Time);
	Bolt(At, Aside, White, 4.0, Time, 0.2);
	Pillar({ Ground, 60.0 });
	Haunt(Ground, 0.0, 1.0, White, Time);
	Sigil({ FMindSigil::EStyle::Cathedral, Ground });
	Flash(At, White, 1.0, 100.0, Time);
	Mark(EMindMark::Blood, At, 50.0, FLinearColor::Red, Time, 0.1);
	Mark(EMindMark::Cracks, At, 50.0, FLinearColor::Red, Time, 0.1);
	const TTuple<const TCHAR*, const TCHAR*> Bodies[] = { { TEXT("mesh_moon"), TEXT("body_moon") }, { TEXT("mesh_lance"), TEXT("body_lance") }, { TEXT("mesh_spire"), TEXT("body_spire") }, { TEXT("mesh_thorn_a"), TEXT("body_thorn") },
		{ TEXT("mesh_thorn_b"), TEXT("body_thorn") }, { TEXT("mesh_thorn_c"), TEXT("body_thorn") }, { TEXT("mesh_link"), TEXT("body_link") } };
	const FMindCopy Copy = { FTransform(FQuat::Identity, Ground, FVector(0.2)) };
	for (const auto& [Mesh, Material] : Bodies)
	{
		Sprout(Mesh, Material, { Copy }, White, 0.01, Time, 0.1);
		FMindFxHandle Single = HoldMesh(Mesh, Material, Copy.At, White);
		Release(Single, Time);
	}
	FMindFxHandle Sun = HoldMesh(TEXT("mesh_line"), TEXT("sun"), FTransform(Aside), White, FVector4f(40.0f, 0.24f, 1.0f, 1.0f));
	Hand(Ground, 0.0, White, 0.2, 0.0, 1.0);
	FMindFxHandle Skull = HoldMesh(TEXT("mesh_skull"), TEXT("skull"), FTransform(At), White);
	FMindFxHandle Ball = HoldMesh(TEXT("mesh_ball"), TEXT("orb"), FTransform(FQuat::Identity, Aside, FVector(0.1)), White);
	FMindFxHandle Tail = HoldTail(White, 10.0, Time);
	Tails[Tail.Index].Strip->Push(At, Now());
	Tails[Tail.Index].Strip->Push(Aside, Now());
	for (FMindFxHandle* Held : { &Sun, &Skull, &Ball, &Tail })
	{
		Release(*Held, Time);
	}
}

void UMindFx::Clear()
{
	const auto Drop = [](auto& Pool)
	{
		for (auto& Entry : Pool)
		{
			Entry.Until = 0.0;
			++Entry.Serial;
		}
	};
	Drop(Pieces);
	Drop(Swarms);
	Drop(Lamps);
	Drop(Stains);
	Drop(Tails);
	for (FGhost& Ghost : Ghosts)
	{
		Ghost.Until = 0.0;
	}
	PalmUntil = 0.0;
}

void UMindFx::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Time = Now();
	const auto Hide = [Time](const FEntry& Entry, USceneComponent* Component)
	{
		if (Entry.Until <= Time && Component && Component->IsVisible())
		{
			Component->SetVisibility(false);
		}
	};
	for (const FPiece& Piece : Pieces)
	{
		Hide(Piece, Piece.Component.Get());
	}
	for (const FSwarm& Swarm : Swarms)
	{
		Hide(Swarm, Swarm.Component.Get());
	}
	if (Palm.IsValid() && Palm->IsVisible() && PalmUntil <= Time)
	{
		Palm->SetVisibility(false);
	}
	for (const FLamp& Lamp : Lamps)
	{
		Hide(Lamp, Lamp.Light.Get());
		if (Lamp.Time > 0.0 && Lamp.Until > Time && Lamp.Light.IsValid())
		{
			Lamp.Light->SetIntensity(Lamp.Peak * FMath::Square(FMath::Clamp(1.0 - (Time - Lamp.Born) / Lamp.Time, 0.0, 1.0)));
		}
	}
	for (const FStain& Stain : Stains)
	{
		Hide(Stain, Stain.Decal.Get());
	}
	const FVector Camera = Tails.IsEmpty() ? FVector::ZeroVector : GetCamera();
	for (const FTail& Tail : Tails)
	{
		if (Tail.Strip.IsValid() && (Tail.Until > Time || !Tail.Strip->IsEmpty()))
		{
			Tail.Strip->Face(Camera, Time);
		}
	}
	for (const FGhost& Ghost : Ghosts)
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

int32 UMindFx::CountActive(double Ahead) const
{
	const double Time = Now() + Ahead;
	const auto Count = [Time](const auto& Pool) { return static_cast<int32>(Algo::CountIf(Pool, [Time](const auto& Entry) { return Entry.Until > Time; })); };
	return Count(Pieces) + Count(Swarms) + Count(Lamps) + Count(Stains) + Count(Tails) + Count(Ghosts);
}

TStatId UMindFx::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindFx, STATGROUP_Tickables);
}
