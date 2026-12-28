#include "Combat/MindTarget.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

void UMindTarget::BeginPlay()
{
	Super::BeginPlay();
	GetWorld()->GetSubsystem<UMindTargets>()->All.Add(this);
}

void UMindTarget::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UMindTargets* Targets = GetWorld()->GetSubsystem<UMindTargets>())
	{
		Targets->All.RemoveSingleSwap(this);
	}
	Super::EndPlay(Reason);
}

FVector UMindTarget::GetFeet() const
{
	return GetOwner()->GetActorLocation() - FVector(0.0, 0.0, OriginHeight);
}

FVector UMindTarget::GetHitPoint(const FVector& From) const
{
	const FVector Center = GetCenter();
	FVector Out = From - Center;
	Out.Z = FMath::Clamp(Out.Z, -35.0, 35.0);
	return Center + Out.GetSafeNormal() * (Shape.Skin + 2.0);
}

FVector UMindTarget::GetSurfacePoint(const FVector& Origin, const FVector& Direction) const
{
	const FVector Center = GetCenter();
	const FVector Nearest = Origin + Direction * FVector::DotProduct(Center - Origin, Direction);
	return Center + (Nearest - Center).GetClampedToMaxSize(Shape.Skin) - Direction * (Shape.Skin - 4.0);
}

void UMindTarget::Strike(const FMindBlow& Blow)
{
	if (!bAlive)
	{
		return;
	}
	Hp = FMath::Max(0, Hp - Blow.Damage);
	bAlive = Hp > 0;
	OnStruck.ExecuteIfBound(Blow);
	if (!bAlive)
	{
		OnDied.Broadcast(*this);
	}
}

void UMindTarget::Pull(const FVector& To, double Speed, double Delta)
{
	if (bAlive)
	{
		OnPulled.ExecuteIfBound(To, Speed, Delta);
	}
}

void UMindTarget::Bind(double Seconds)
{
	if (bAlive)
	{
		OnBound.ExecuteIfBound(Seconds);
	}
}

void UMindTarget::Restore()
{
	Hp = MaxHp;
	bAlive = true;
	Height = LiftSpeed = 0.0;
	OnRestored.Broadcast(*this);
}

TArray<UMindTarget*, TInlineAllocator<16>> UMindTargets::Alive(const UWorld& World)
{
	TArray<UMindTarget*, TInlineAllocator<16>> Result;
	for (UMindTarget* Target : World.GetSubsystem<UMindTargets>()->All)
	{
		if (Target->bAlive)
		{
			Result.Add(Target);
		}
	}
	return Result;
}
