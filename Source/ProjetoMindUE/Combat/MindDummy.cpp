#include "Combat/MindDummy.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/MindLighting.h"
#include "Core/MindMath.h"
#include "Core/MindPrimitiveData.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/StaticMesh.h"

namespace
{
	/** As molas andam em passos curtos: a resposta não muda com a taxa de quadros. */
	constexpr double MaxStep = 1.0 / 120.0;
	constexpr double FlashTime = 0.09;
	constexpr double MaxTilt = 0.75;
	/** O modelo olha para as costas do marcador: na Godot, a frente do boneco é +Z e a do marcador, -Z. */
	constexpr double MeshYaw = 90.0;
}

AMindDummy::AMindDummy()
{
	PrimaryActorTick.bCanEverTick = true;
	const auto Mesh = [&](const TCHAR* Name, USceneComponent* Parent)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetRelativeRotation(FRotator(0.0, MeshYaw, 0.0));
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Component;
	};
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Raiz"));
	Base = Mesh(TEXT("Base"), RootComponent);
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Eixo"));
	Pivot->SetupAttachment(RootComponent);
	Body = Mesh(TEXT("Corpo"), Pivot);

	Blocker = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Colisao"));
	Blocker->SetupAttachment(Pivot);
	Blocker->InitCapsuleSize(34.0f, 95.0f);
	Blocker->SetRelativeLocation(FVector(0.0, 0.0, 95.0));
	Blocker->SetCollisionObjectType(ECC_Pawn);
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Blocker->SetCanEverAffectNavigation(false);
	Blocker->CanCharacterStepUpOn = ECB_No;

	Target = CreateDefaultSubobject<UMindTarget>(TEXT("Alvo"));
}

void AMindDummy::Setup(FName InModel, int32 Hp)
{
	Model = InModel;
	Target->MaxHp = Target->Hp = Hp;
}

void AMindDummy::BeginPlay()
{
	const UMindCatalog& Art = MindData::Catalog(TEXT("Dummies"));
	Base->SetStaticMesh(Art.Find<UStaticMesh>(TEXT("dummy_base")));
	Body->SetStaticMesh(Art.Find<UStaticMesh>(Model));
	for (UStaticMeshComponent* Part : { Base.Get(), Body.Get() })
	{
		MindLighting::MarkCharacter(*Part);
		MindPrimitiveData::Reset(*Part);
	}
	MindPrimitiveData::Set(*Body, MindPrimitiveData::FlashColor, FLinearColor::FromSRGBColor(FColor(255, 107, 115)));
	Target->Shape.Radius = MindData::Rules().Dummy.Radius;
	Target->OnStruck.BindUObject(this, &AMindDummy::HandleStrike);
	Place();
	Super::BeginPlay();
}

void AMindDummy::HandleStrike(const FMindBlow& Blow)
{
	Flash = FlashTime;
	Eyes = 1.0;
	if (Blow.Lift > 0.0)
	{
		Target->LiftSpeed = FMath::Max(Target->LiftSpeed, Blow.Lift);
	}
	const double Power = Blow.Kind == EMindHitKind::Heavy ? 5.2 : Blow.Kind == EMindHitKind::Starter ? 4.4 : Blow.Kind == EMindHitKind::Gun ? 1.5 : 3.2;
	// eixo horizontal que inclina o corpo para onde o golpe vai
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Blow.Direction);
	const FVector Axis = FVector(-Local.Y, Local.X, 0.0);
	TiltSpeed += Axis * Power;
	TiltSpeed.Z += FMath::FRandRange(-0.7, 0.7) * Power;
	if (Target->Hp > 0)
	{
		return;
	}
	RespawnLeft = MindData::Rules().Dummy.Respawn;
	// o que cai reto do céu não tem lado: tomba para um qualquer
	FallAxis = Axis.SizeSquared() > 0.0025 ? Axis.GetSafeNormal() : FVector::XAxisVector.RotateAngleAxis(FMath::FRandRange(0.0, 360.0), FVector::UpVector);
	FallSpeed = 1.2;
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AMindDummy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(DeltaTime / MaxStep), 1, 12);
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const double Delta = static_cast<double>(DeltaTime) / Steps;
		Fly(Delta);
		if (Target->bAlive)
		{
			Wobble(Delta);
		}
		else
		{
			Topple(Delta);
		}
	}
	Place();

	Flash = FMath::Max(0.0, Flash - DeltaTime);
	Eyes = MindMath::Approach(Eyes, Target->bAlive ? 0.35 : 0.0, 3.0, DeltaTime);
	// desintegra antes de reaparecer e se recompõe ao voltar
	Dissolve = Target->bAlive ? FMath::Max(0.0, Dissolve - DeltaTime / 0.45) : FMath::Clamp((1.05 - RespawnLeft) / 0.95, 0.0, 1.0);
	MindPrimitiveData::Set(*Body, MindPrimitiveData::Flash, Flash / FlashTime * 0.62);
	MindPrimitiveData::Set(*Body, MindPrimitiveData::Dissolve, Dissolve);
	MindPrimitiveData::Set(*Body, MindPrimitiveData::Eyes, Eyes);
}

void AMindDummy::Fly(double Delta)
{
	if (Target->Height <= 0.0 && Target->LiftSpeed <= 0.0)
	{
		return;
	}
	const double Gravity = MindData::Rules().Dummy.LiftGravity;
	MindMath::Fly(Target->Height, Target->LiftSpeed, Gravity, Delta);
	bFlew |= Target->Height > 30.0;
	if (Target->Height > 0.0)
	{
		return;
	}
	const double Impact = -Target->LiftSpeed;
	Target->Height = Target->LiftSpeed = 0.0;
	if (bFlew)
	{
		bFlew = false;
		TiltSpeed += FVector(FMath::FRandRange(-1.0, 1.0), FMath::FRandRange(-1.0, 1.0), 0.0) * FMath::Clamp(Impact / 100.0, 0.0, 8.0) * 0.35;
		OnLanded.Broadcast(GetActorLocation(), FMath::Clamp(Impact / 900.0, 0.2, 1.0));
	}
}

/** Mola amortecida: no chão o poste segura; no ar o corpo gira solto. */
void AMindDummy::Wobble(double Delta)
{
	const bool bGrounded = Target->Height <= 0.0;
	TiltSpeed += (-Tilt * (bGrounded ? 95.0 : 22.0) - TiltSpeed * (bGrounded ? 5.4 : 1.6)) * Delta;
	Tilt += TiltSpeed * Delta;
	Tilt.X = FMath::Clamp(Tilt.X, -MaxTilt, MaxTilt);
	Tilt.Y = FMath::Clamp(Tilt.Y, -MaxTilt, MaxTilt);
}

void AMindDummy::Topple(double Delta)
{
	RespawnLeft -= Delta;
	if (Target->Height <= 0.0 && Fall < 1.0)
	{
		FallSpeed += 9.5 * FMath::Max(FMath::Sin(Fall * UE_DOUBLE_HALF_PI), 0.12) * Delta;
		Fall += FallSpeed * Delta;
		if (Fall >= 1.0)
		{
			const bool bBounces = FallSpeed > 1.4;
			Fall = bBounces ? 0.999 : 1.0;
			if (bBounces)
			{
				OnLanded.Broadcast(GetActorLocation() + Pivot->GetUpVector() * 120.0, 0.8);
				FallSpeed *= -0.22;
			}
		}
	}
	if (RespawnLeft <= 0.0)
	{
		Revive();
	}
}

void AMindDummy::Revive()
{
	Tilt = TiltSpeed = FVector::ZeroVector;
	Fall = FallSpeed = 0.0;
	Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->Restore();
}

void AMindDummy::SetPresent(bool bPresent)
{
	Revive();
	Target->bAlive = bPresent;
	Target->Height = Target->LiftSpeed = 0.0;
	SetActorHiddenInGame(!bPresent);
	SetActorEnableCollision(bPresent);
	SetActorTickEnabled(bPresent);
	Place();
}

void AMindDummy::Place()
{
	const double Socket = MindData::Rules().Dummy.SocketHeight;
	const FQuat Toppled(FallAxis, Fall * UE_DOUBLE_PI * 0.485);
	const FQuat Tilted = FQuat::MakeFromRotationVector(Tilt * (1.0 - Fall));
	Pivot->SetRelativeLocationAndRotation(FVector(0.0, 0.0, Socket * (1.0 - Fall * 0.55) + Target->Height), Toppled * Tilted);
}
