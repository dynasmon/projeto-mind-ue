#include "Enemies/MindRagdoll.h"

#include "Components/SkeletalMeshComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"

namespace
{
	/** Objetos `Degraus`, de DefaultEngine.ini: o relevo que se vê onde quem anda pisa numa rampa. */
	constexpr ECollisionChannel StepsChannel = ECC_GameTraceChannel2;
	/** Força das juntas, em 1/s²: presas ao clipe da queda no começo, quase soltas depois de `LimpTime` segundos. */
	constexpr double Firm = 520.0;
	constexpr double Limp = 14.0;
	constexpr double LimpTime = 0.42;
	/** Amortecimento das juntas em relação ao crítico. */
	constexpr double Damping = 0.7;
	/** Uma parte que já começa dentro do cenário sai devagar, em cm/s, em vez de ser atirada. */
	constexpr float EaseOut = 120.0f;
	/** Queda mais lenta que esta não faz barulho. */
	constexpr double SoftLanding = 160.0;
	/** O quadril parou de descer: esta parte da maior velocidade. */
	constexpr double Stopped = 0.35;
	/** Couro e pano em pedra molhada. */
	constexpr float Friction = 0.5f;
}

void FMindRagdoll::Setup(USkeletalMeshComponent& InBody)
{
	Body = &InBody;
	// só enxerga o cenário, e ninguém o enxerga
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetCollisionResponseToChannel(StepsChannel, ECR_Block);
	Body->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	// vivo, as partes ficam paradas onde estão: não custa nada, e na morte vão para a pose do quadro
	Body->KinematicBonesUpdateType = EKinematicBonesUpdateToPhysics::SkipAllBones;
	// quem anda é a cápsula; a física só mexe nos ossos
	Body->PhysicsTransformUpdateMode = EPhysicsTransformUpdateMode::ComponentTransformIsKinematic;
	Body->bUpdateOverlapsOnAnimationFinalize = false;
	// o tamanho na tela sai das cápsulas, um pouco menores que a malha
	Body->SetBoundsScale(1.15f);

	UPhysicalMaterial* Flesh = NewObject<UPhysicalMaterial>(Body);
	Flesh->Friction = Friction;
	Flesh->Restitution = 0.0f;
	Flesh->bOverrideRestitutionCombineMode = true;
	Flesh->RestitutionCombineMode = EFrictionCombineMode::Min;
	Body->SetPhysMaterialOverride(Flesh);
}

bool FMindRagdoll::Release(const FVector& Velocity, const FVector& Topple, const FVector& Feet, bool bLimp)
{
	if (!Body || Body->Bodies.IsEmpty() || bLoose)
	{
		return false;
	}
	bLoose = true;
	bHeld = bLanded = bAnnounced = false;
	Time = Fastest = 0.0;
	Head = bLimp ? LimpTime : 0.0;

	// as partes vão para onde os ossos estavam no último quadro
	Body->KinematicBonesUpdateType = EKinematicBonesUpdateToPhysics::SkipSimulatingBones;
	Body->UpdateKinematicBonesToAnim(Body->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, false, EAllowKinematicDeferral::DisallowDeferral);
	Body->KinematicBonesUpdateType = EKinematicBonesUpdateToPhysics::SkipAllBones;
	Body->bUpdateMeshWhenKinematic = true;
	Body->bUpdateJointsFromAnimation = true;
	SetGrip(1.0);
	Body->SetAllBodiesSimulatePhysics(true);
	Body->SetAllBodiesPhysicsBlendWeight(1.0f);
	for (FBodyInstance* Part : Body->Bodies)
	{
		Part->SetMaxDepenetrationVelocity(EaseOut);
		Part->SetLinearVelocity(Velocity + FVector::CrossProduct(Topple, Part->GetCOMPosition() - Feet), false);
		Part->SetAngularVelocityInRadians(Topple, false);
	}
	return true;
}

void FMindRagdoll::SetGrip(double Share)
{
	const double Spring = FMath::Lerp(Limp, Firm, Share);
	Body->SetAllMotorsAngularDriveParams(static_cast<float>(Spring), static_cast<float>(2.0 * Damping * FMath::Sqrt(Spring)), 0.0f);
}

void FMindRagdoll::Tick(double Delta)
{
	if (!bLoose || bHeld)
	{
		return;
	}
	Time += Delta;
	const double Age = (Time + Head) / LimpTime;
	if (Age - Delta / LimpTime < 1.0)
	{
		SetGrip(FMath::Square(FMath::Max(0.0, 1.0 - Age)));
	}
	const FVector Extra(0.0, 0.0, -Weight - Body->GetWorld()->GetGravityZ());
	for (FBodyInstance* Part : Body->Bodies)
	{
		Part->AddForce(Extra, true, true);
	}
	const FBodyInstance* Hip = Body->GetBodyInstance();
	const double Down = Hip ? -Hip->GetUnrealWorldVelocity().Z : 0.0;
	Fastest = FMath::Max(Fastest, Down);
	bLanded |= Fastest > SoftLanding && Down < Fastest * Stopped;
}

void FMindRagdoll::Hold(bool bStill)
{
	if (!bLoose || bHeld == bStill)
	{
		return;
	}
	bHeld = bStill;
	if (bHeld)
	{
		Paused.Reset();
		for (const FBodyInstance* Part : Body->Bodies)
		{
			Paused.Add({ Part->GetUnrealWorldVelocity(), Part->GetUnrealWorldAngularVelocityInRadians() });
		}
	}
	for (FBodyInstance* Part : Body->Bodies)
	{
		Part->SetInstanceSimulatePhysics(!bHeld, true, true);
	}
	Body->SetAllBodiesPhysicsBlendWeight(1.0f);
	if (!bHeld)
	{
		for (int32 Index = 0; Index < Body->Bodies.Num(); ++Index)
		{
			Body->Bodies[Index]->SetLinearVelocity(Paused[Index].Linear, false);
			Body->Bodies[Index]->SetAngularVelocityInRadians(Paused[Index].Angular, false);
		}
	}
}

void FMindRagdoll::Restore()
{
	if (!bLoose)
	{
		return;
	}
	bLoose = bHeld = false;
	Body->bUpdateMeshWhenKinematic = false;
	Body->bUpdateJointsFromAnimation = false;
	Body->SetAllBodiesSimulatePhysics(false);
	Body->SetAllBodiesPhysicsBlendWeight(0.0f);
}

double FMindRagdoll::FindFloor(const UWorld& World, const FVector& Below, double Otherwise)
{
	FCollisionResponseParams Scenery(ECR_Ignore);
	Scenery.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	Scenery.CollisionResponse.SetResponse(StepsChannel, ECR_Block);
	FHitResult Hit;
	return World.LineTraceSingleByChannel(Hit, Below, Below - FVector(0.0, 0.0, 1000.0), ECC_PhysicsBody, FCollisionQueryParams(SCENE_QUERY_STAT(MindFallenFloor)), Scenery) ? Hit.ImpactPoint.Z : Otherwise;
}

FVector FMindRagdoll::GetLocation() const
{
	const FBodyInstance* Hip = Body ? Body->GetBodyInstance() : nullptr;
	return Hip ? Hip->GetUnrealWorldTransform().GetLocation() : FVector::ZeroVector;
}

TOptional<double> FMindRagdoll::TakeLanding()
{
	if (!bLanded || bAnnounced)
	{
		return {};
	}
	bAnnounced = true;
	return Fastest;
}
