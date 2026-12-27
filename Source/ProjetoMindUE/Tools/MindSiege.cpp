#include "Tools/MindSiege.h"

#include "Core/MindHitStop.h"
#include "Core/MindLoading.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Horde/MindHorde.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "Player/MindHero.h"
#include "ProjetoMindUE.h"

namespace
{
	const TCHAR* Option = TEXT("-MindCerco=");
	/** Tempo de jogo para o inimigo chegar e acertar. */
	constexpr double Patience = 16.0;
	constexpr double Step = 60.0;
	constexpr double Away = 700.0;
	const FBox2D Yard(FVector2D(-2100.0, -2480.0), FVector2D(2100.0, 2480.0));
}

bool UMindSiege::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FCString::Stristr(FCommandLine::Get(), Option) != nullptr;
}

void UMindSiege::Begin()
{
	FString Text, Share;
	FParse::Value(FCommandLine::Get(), Option, Text, false);
	int32 Part = 0, Parts = 1;
	if (Text.Split(TEXT(":"), &Text, &Share))
	{
		FString Left, Right;
		Share.Split(TEXT("/"), &Left, &Right);
		Part = FCString::Atoi(*Left);
		Parts = FMath::Max(1, FCString::Atoi(*Right));
	}
	Class = *Text;
	FindSpots();
	TArray<FSpot> Mine;
	for (int32 I = Part; I < Spots.Num(); I += Parts)
	{
		Mine.Add(Spots[I]);
	}
	UE_LOGF(LogMind, Display, "Cerco: %d lugares apertados, %d nesta parte", Spots.Num(), Mine.Num());
	Spots = MoveTemp(Mine);
	GetWorld()->GetFirstPlayerController()->SetActorTickEnabled(false);
	GetWorld()->GetSubsystem<UMindHitStop>()->bEnabled = false;
	UMindHorde::Get(*GetWorld()).GetHero()->OnHurt.AddWeakLambda(this, [this](const FMindHurt&) { bStruck = true; });
}

void UMindSiege::FindSpots()
{
	const UWorld& World = *GetWorld();
	const FCollisionShape Body = FCollisionShape::MakeCapsule(38.0f, 86.0f);
	const FCollisionShape Wide = FCollisionShape::MakeSphere(150.0f);
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	const UNavigationSystemV1& Navigation = *FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const ANavigationData& Paths = *Navigation.GetNavDataForProps(FNavAgentProperties(MindData::Enemy(Class).Radius * 0.85f, 200.0f));
	for (double X = Yard.Min.X; X <= Yard.Max.X; X += Step)
	{
		for (double Y = Yard.Min.Y; Y <= Yard.Max.Y; Y += Step)
		{
			FHitResult Floor;
			if (!World.LineTraceSingleByObjectType(Floor, FVector(X, Y, 400.0), FVector(X, Y, -50.0), Scenery) || Floor.bStartPenetrating || Floor.ImpactPoint.Z > 200.0 || Floor.ImpactNormal.Z < 0.7)
			{
				continue;
			}
			const FVector Feet = Floor.ImpactPoint;
			if (World.OverlapAnyTestByObjectType(Feet + FVector(0.0, 0.0, 90.0), FQuat::Identity, Scenery, Body) || !World.OverlapAnyTestByObjectType(Feet + FVector(0.0, 0.0, 155.0), FQuat::Identity, Scenery, Wide))
			{
				continue;
			}
			// parte do lado do meio da praça, de onde ele caiba
			const FVector Middle(0.0, 300.0, Feet.Z);
			FNavLocation From;
			if (Navigation.ProjectPointToNavigation(Feet + (Middle - Feet).GetSafeNormal2D() * Away, From, FVector(300.0, 300.0, 300.0), &Paths))
			{
				Spots.Add({ Feet, From.Location });
			}
		}
	}
}

void UMindSiege::Next()
{
	UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	Horde.Stop();
	AMindHero& Hero = *Horde.GetHero();
	Hero.Revive();
	if (++Current < Spots.Num())
	{
		const FSpot& Spot = Spots[Current];
		Time = 0.0;
		bStruck = false;
		Hero.PlaceAt(Spot.Feet, -90.0);
		Horde.Spawn(Class, Spot.From, (Spot.Feet - Spot.From).GetSafeNormal2D());
		return;
	}
	UE_LOGF(LogMind, Display, "Cerco: %ls, %d lugares, %d a salvo, %.1f s até o golpe em média, %.1f s no mais demorado", *Class.ToString(), Spots.Num(), Safe, Total / FMath::Max(Spots.Num() - Safe, 1), Slowest);
	FPlatformMisc::RequestExit(false);
}

void UMindSiege::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UMindHorde& Horde = UMindHorde::Get(*GetWorld());
	AMindHero* Hero = Horde.GetHero();
	if (!Hero || !GetWorld()->GetSubsystem<UMindLoading>()->IsOver() || (Current != INDEX_NONE && Current >= Spots.Num()))
	{
		return;
	}
	if (Current == INDEX_NONE)
	{
		Begin();
		Next();
		return;
	}
	Time += DeltaTime;
	if (bStruck)
	{
		Total += Time;
		Slowest = FMath::Max(Slowest, Time);
		Next();
	}
	else if (Time > Patience)
	{
		++Safe;
		const FVector At = Horde.Living.IsEmpty() ? FVector::ZeroVector : Horde.Living[0]->GetFeet();
		UE_LOGF(LogMind, Error, "Cerco: a salvo em %ls (agora em %ls); o inimigo parou em %ls, a %.0f cm", *Spots[Current].Feet.ToCompactString(), *Hero->GetFeet().ToCompactString(), *At.ToCompactString(), FVector::Dist2D(At, Hero->GetFeet()));
		Next();
	}
}

TStatId UMindSiege::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindSiege, STATGROUP_Tickables);
}
