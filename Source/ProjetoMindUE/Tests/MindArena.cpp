#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindDummy.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

FMindArena::FMindArena(FAutomationTestBase& InTest, double InRate, bool bWall)
	: Rate(InRate), Test(InTest)
{
	Wrapper.CreateTestWorld(EWorldType::Game);
	AddBox(FVector(0.0, 0.0, -100.0), FVector(20000.0, 20000.0, 100.0), TEXT("Praca"));
	if (bWall)
	{
		AddBox(FVector(WallX + 50.0, 0.0, 0.0), FVector(100.0, 4000.0, 1200.0), TEXT("PracaParede"));
	}
	Wrapper.BeginPlayInTestWorld();
	Hero = World().SpawnActor<AMindHero>(FVector(0.0, 0.0, 91.0), FRotator(0.0, -90.0, 0.0));
	Hero->Combat().OnHit.AddLambda([this](const FMindHit& Hit) { Hits.Add(Hit); });
	Wrapper.ForwardErrorMessages(&Test);
	Reset();
}

FMindArena::~FMindArena()
{
	Wrapper.ForwardErrorMessages(&Test);
}

void FMindArena::Step()
{
	Wrapper.TickTestWorld(static_cast<float>(1.0 / Rate));
}

void FMindArena::Run(double Seconds)
{
	for (int32 Left = FMath::RoundToInt32(Seconds * Rate); Left > 0; --Left)
	{
		Step();
	}
}

bool FMindArena::RunUntil(TFunctionRef<bool()> Done, double MaxSeconds)
{
	for (int32 Left = FMath::RoundToInt32(MaxSeconds * Rate); Left > 0 && !Done(); --Left)
	{
		Step();
	}
	return Done();
}

void FMindArena::Reset(const FVector& Feet, double Yaw)
{
	Hold(0.0);
	Hero->Movement().bWishRun = false;
	Hero->Movement().bWishCrouch = false;
	Hero->Revive();
	Hero->PlaceAt(Feet, Yaw);
	Hits.Reset();
	Run(0.1);
}

void FMindArena::Hold(double Forward, double Right)
{
	Hero->Movement().WishDir = FRotator(0.0, Hero->View.Yaw, 0.0).RotateVector(FVector(Forward, Right, 0.0));
}

AMindDummy& FMindArena::AddDummy(const FVector& Feet, int32 Hp)
{
	const FTransform Place(FRotator(0.0, 90.0, 0.0), Feet);
	AMindDummy* Dummy = World().SpawnActorDeferred<AMindDummy>(AMindDummy::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Dummy->Setup(TEXT("dummy"), Hp);
	Dummy->FinishSpawning(Place);
	return *Dummy;
}

void FMindArena::AddBox(const FVector& Base, const FVector& Size, FName Profile)
{
	AActor* Actor = World().SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
	Box->SetBoxExtent(Size / 2.0);
	Box->SetCollisionProfileName(Profile);
	Actor->SetRootComponent(Box);
	Box->SetWorldLocation(Base + FVector(0.0, 0.0, Size.Z / 2.0));
	Box->RegisterComponent();
}

void FMindArena::Check(bool bValue, const FString& What, const FString& Detail)
{
	if (!bValue)
	{
		Test.AddError(FString::Printf(TEXT("a %.0f quadros por segundo: %s%s"), Rate, *What, Detail.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *Detail)));
	}
}

void FMindArena::Near(double Actual, double Expected, double Tolerance, const FString& What)
{
	Check(FMath::Abs(Actual - Expected) <= Tolerance, What, FString::Printf(TEXT("%.3f, esperado %.3f"), Actual, Expected));
}

#endif
