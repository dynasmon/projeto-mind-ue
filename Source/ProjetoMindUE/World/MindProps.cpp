#include "World/MindProps.h"

#include "Combat/MindTarget.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Horde/MindHorde.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/MindHero.h"

namespace
{
	/** Objetos `Degraus`, de DefaultEngine.ini: o relevo que se vê onde quem anda pisa numa rampa. */
	constexpr ECollisionChannel StepsChannel = ECC_GameTraceChannel2;
	constexpr float Friction = 0.7f;
	constexpr float Drag = 0.35f;
	constexpr float SpinDrag = 1.6f;
	/** Uma peça que começa dentro de outra sai devagar, em cm/s. */
	constexpr float EaseOut = 90.0f;
	constexpr double MaxSpeed = 650.0;
	/** Parte da velocidade de um golpe que levanta a peça do chão. */
	constexpr double Lift = 0.45;
	/** Uma peça mais alta que isto acima dos pés não é chutada por quem passa. */
	constexpr double KneeHigh = 110.0;
	constexpr double HeroGirth = 34.0;
	/** Abaixo disto nada vale um golpe nem um som, em cm/s. */
	constexpr double Faint = 25.0;
	/** Balanço: rigidez em 1/s², freio em 1/s, e o maior tranco, em rad/s. */
	constexpr double RockStiffness = 230.0;
	constexpr double RockDamping = 5.5;
	constexpr double RockKick = 1.1;
	/** cm/s de golpe que dão 1 rad/s de balanço. */
	constexpr double RockPerSpeed = 330.0;
	/** Caiu do mundo. */
	constexpr double Lost = -400.0;

	double ReachOf(const FVector& Extent) { return (Extent.X + Extent.Y) / 2.0; }
}

void UMindProps::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	FindProps();
}

void UMindProps::FindProps()
{
	Loose.Reset();
	Rockers.Reset();
	Waves.Reset();
	for (const AActor* Actor : TActorRange<AActor>(GetWorld()))
	{
		const bool bLoose = Actor->ActorHasTag(TEXT("solto"));
		UStaticMeshComponent* Mesh = bLoose || Actor->ActorHasTag(TEXT("balanca")) ? Actor->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		if (Mesh && Mesh->GetStaticMesh())
		{
			Mesh->SetMobility(EComponentMobility::Movable);
			bLoose ? AddLoose(*Mesh) : AddRocker(*Mesh);
		}
	}
}

void UMindProps::AddLoose(UStaticMeshComponent& Mesh)
{
	AActor* Owner = Mesh.GetOwner();
	const FBoxSphereBounds Local = Mesh.GetStaticMesh()->GetBounds();
	UBoxComponent* Shell = NewObject<UBoxComponent>(Owner);
	Shell->InitBoxExtent(Local.BoxExtent * Mesh.GetComponentScale().GetAbs());
	Shell->SetWorldLocationAndRotation(Mesh.GetComponentTransform().TransformPosition(Local.Origin), Mesh.GetComponentQuat());
	// só enxerga o cenário e as outras peças; ninguém a enxerga
	Shell->SetCollisionObjectType(ECC_PhysicsBody);
	Shell->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shell->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Shell->SetCollisionResponseToChannel(StepsChannel, ECR_Block);
	Shell->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Shell->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Shell->SetGenerateOverlapEvents(false);
	Shell->SetCanEverAffectNavigation(false);
	Shell->BodyInstance.bSimulatePhysics = true;
	Shell->BodyInstance.bStartAwake = false;
	Shell->BodyInstance.LinearDamping = Drag;
	Shell->BodyInstance.AngularDamping = SpinDrag;
	Shell->BodyInstance.SetMassOverride(12.0f);
	UPhysicalMaterial* Skin = NewObject<UPhysicalMaterial>(Shell);
	Skin->Friction = Friction;
	Skin->Restitution = 0.08f;
	Shell->SetPhysMaterialOverride(Skin);
	Shell->RegisterComponent();
	Shell->SetMaxDepenetrationVelocity(NAME_None, EaseOut);
	Owner->SetRootComponent(Shell);
	Mesh.AttachToComponent(Shell, FAttachmentTransformRules::KeepWorldTransform);
	Loose.Add({ Shell, Shell->GetComponentTransform(), ReachOf(Shell->GetScaledBoxExtent()) });
}

void UMindProps::AddRocker(UStaticMeshComponent& Mesh)
{
	FRocker& Rocker = Rockers.AddDefaulted_GetRef();
	const FBoxSphereBounds Bounds = Mesh.Bounds;
	Rocker.Mesh = &Mesh;
	Rocker.Home = Mesh.GetComponentTransform();
	Rocker.Center = Bounds.Origin;
	Rocker.Foot = FVector(Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z - Bounds.BoxExtent.Z);
	Rocker.Reach = ReachOf(Bounds.BoxExtent);
}

void UMindProps::Strike(const FVector& At, double Radius, const FVector& Push)
{
	Knock(At, -UE_BIG_NUMBER, Radius, Radius, Push.Size(), Push.GetSafeNormal2D());
}

void UMindProps::Wave(const FVector& At, double Radius, double Force, double Time)
{
	Waves.Add({ At, Radius, 150.0 * Force + 0.30 * Radius, FMath::Max(Time, 0.01) });
}

void UMindProps::Knock(const FVector& At, double From, double To, double Radius, double Speed, const FVector& Along)
{
	double Most = Faint;
	FVector Where = FVector::ZeroVector;
	bool bLoose = false;
	// devolve a velocidade que chega nela, e para onde
	const auto Feel = [&](const FVector& Center, double Reach, FVector& Way)
	{
		const double Far = FMath::Max(0.0, FVector::Dist(Center, At) - Reach);
		if (Far < From || Far >= To)
		{
			return 0.0;
		}
		Way = Along.IsNearlyZero() ? (Center - At).GetSafeNormal2D() : Along;
		return FMath::Min(Speed * (1.0 - 0.6 * Far / Radius), MaxSpeed);
	};
	const auto Hear = [&](const FVector& Center, double Felt, bool bIsLoose)
	{
		if (Felt > Most)
		{
			Most = Felt;
			Where = Center;
			bLoose = bIsLoose;
		}
	};
	FVector Way = FVector::ZeroVector;
	for (const FLoose& Piece : Loose)
	{
		UBoxComponent* Shell = Piece.Shell.Get();
		const double Felt = Shell ? Feel(Shell->GetComponentLocation(), Piece.Reach, Way) : 0.0;
		if (Felt > Faint)
		{
			Shell->SetPhysicsLinearVelocity((Way + FVector::UpVector * Lift) * Felt, true);
			Shell->SetPhysicsLinearVelocity(Shell->GetPhysicsLinearVelocity().GetClampedToMaxSize(MaxSpeed));
			// rola para o lado em que foi jogada
			Shell->SetPhysicsAngularVelocityInRadians(FVector::CrossProduct(FVector::UpVector, Way) * 0.6 * Felt / FMath::Max(Piece.Reach, 10.0), true);
			Hear(Shell->GetComponentLocation(), Felt, true);
		}
	}
	for (FRocker& Rocker : Rockers)
	{
		const double Felt = Feel(Rocker.Center, Rocker.Reach, Way);
		if (Felt > Faint)
		{
			Rocker.Tilt.Speed = (Rocker.Tilt.Speed + FVector::CrossProduct(FVector::UpVector, Way) * Felt / RockPerSpeed).GetClampedToMaxSize(RockKick);
			Rocker.bAwake = true;
			Hear(Rocker.Center, Felt, false);
		}
	}
	if (Most > Faint)
	{
		OnKnocked.Broadcast(Where, bLoose, Most);
	}
}

void UMindProps::Shove(double Delta)
{
	if (Loose.IsEmpty())
	{
		return;
	}
	const auto Pass = [&](const FVector& Feet, const FVector& Speed, double Girth)
	{
		for (const FLoose& Piece : Loose)
		{
			UBoxComponent* Shell = Piece.Shell.Get();
			const FVector Away = Shell ? Shell->GetComponentLocation() - Feet : FVector(0.0, 0.0, UE_BIG_NUMBER);
			if (Away.SizeSquared2D() > FMath::Square(Piece.Reach + Girth) || Away.Z < -30.0 || Away.Z > KneeHigh)
			{
				continue;
			}
			// raspa no pé e sai para o lado em que já estava: empurrada só para a frente, ela iria colada em quem corre
			const FVector Ahead = Speed.GetSafeNormal2D();
			const FVector Aside = FVector::CrossProduct(FVector::UpVector, Ahead);
			const FVector Way = (Away.GetSafeNormal2D() * 0.4 + Ahead * 0.6 + Aside * (FVector::DotProduct(Away, Aside) < 0.0 ? -0.8 : 0.8)).GetSafeNormal2D();
			const double Lack = FMath::Clamp(Speed.Size2D() * 1.05, 70.0, MaxSpeed) - FVector::DotProduct(Shell->GetPhysicsLinearVelocity(), Way);
			if (Lack > 0.0)
			{
				Shell->SetPhysicsLinearVelocity((Way + FVector::UpVector * 0.12) * Lack * (1.0 - FMath::Exp(-16.0 * Delta)), true);
			}
		}
	};
	if (const AMindHero* Hero = UMindHorde::Get(*GetWorld()).GetHero(); Hero && Hero->IsAlive())
	{
		Pass(Hero->GetFeet(), Hero->GetVelocity(), HeroGirth);
	}
	for (const AMindEnemy* Enemy : TActorRange<AMindEnemy>(GetWorld()))
	{
		if (Enemy->GetTarget().bAlive)
		{
			Pass(Enemy->GetFeet(), Enemy->GetVelocity(), Enemy->GetData().Girth);
		}
	}
}

void UMindProps::Rock(double Delta)
{
	for (FRocker& Rocker : Rockers)
	{
		UStaticMeshComponent* Mesh = Rocker.Mesh.Get();
		if (!Rocker.bAwake || !Mesh)
		{
			continue;
		}
		Rocker.Tilt.Advance(FVector::ZeroVector, RockStiffness, RockDamping, Delta);
		if (Rocker.Tilt.At.Size() < 0.002 && Rocker.Tilt.Speed.Size() < 0.03)
		{
			Rocker.Tilt.Stop();
			Rocker.bAwake = false;
			Mesh->SetWorldTransform(Rocker.Home);
			continue;
		}
		// apoiada numa quina da base: a outra levanta, e nada entra no chão
		const FQuat Turn = FQuat::MakeFromRotationVector(Rocker.Tilt.At);
		const FVector Rise(0.0, 0.0, Rocker.Reach * FMath::Sin(Rocker.Tilt.At.Size()));
		Mesh->SetWorldLocationAndRotation(Rocker.Foot + Rise + Turn.RotateVector(Rocker.Home.GetLocation() - Rocker.Foot), Turn * Rocker.Home.GetRotation());
	}
}

void UMindProps::Restore()
{
	Waves.Reset();
	for (const FLoose& Piece : Loose)
	{
		if (UBoxComponent* Shell = Piece.Shell.Get())
		{
			Shell->SetPhysicsLinearVelocity(FVector::ZeroVector);
			Shell->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
			Shell->SetWorldTransform(Piece.Home, false, nullptr, ETeleportType::TeleportPhysics);
			Shell->PutAllRigidBodiesToSleep();
		}
	}
	for (FRocker& Rocker : Rockers)
	{
		Rocker.Tilt.Stop();
		Rocker.bAwake = false;
		if (UStaticMeshComponent* Mesh = Rocker.Mesh.Get())
		{
			Mesh->SetWorldTransform(Rocker.Home);
		}
	}
}

void UMindProps::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	for (FWave& Wave : Waves)
	{
		// a mesma abertura do anel que se vê (MindFx.ush)
		const auto Front = [&] { return 0.94 * Wave.Radius * (1.0 - FMath::Pow(1.0 - FMath::Min(Wave.Age / Wave.Time, 1.0), 2.2)); };
		const double Before = Front();
		const bool bFirst = Wave.Age == 0.0;
		Wave.Age += DeltaTime;
		Knock(Wave.At, bFirst ? -1.0 : Before, Front(), Wave.Radius, Wave.Speed, FVector::ZeroVector);
	}
	Waves.RemoveAll([](const FWave& Wave) { return Wave.Age >= Wave.Time; });
	Shove(DeltaTime);
	Rock(DeltaTime);
	for (const FLoose& Piece : Loose)
	{
		if (UBoxComponent* Shell = Piece.Shell.Get(); Shell && Shell->GetComponentLocation().Z < Lost)
		{
			Shell->SetWorldTransform(Piece.Home, false, nullptr, ETeleportType::ResetPhysics);
		}
	}
}

TStatId UMindProps::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindProps, STATGROUP_Tickables);
}
