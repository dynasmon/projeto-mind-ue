#include "Enemies/MindEnemyMovement.h"

#include "Enemies/MindEnemy.h"

UMindEnemyMovement::UMindEnemyMovement()
{
	bRunPhysicsWithNoController = true;
	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	bEnablePhysicsInteraction = false;
	bCanWalkOffLedges = true;
	GravityScale = 25.0f / 9.8f;
	MaxStepHeight = 42.0f;
	MaxWalkSpeed = 2000.0f;
	SetWalkableFloorAngle(50.0f);
}

void UMindEnemyMovement::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	AMindEnemy* Enemy = Cast<AMindEnemy>(CharacterOwner);
	if (Enemy)
	{
		Enemy->Think(DeltaTime);
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Enemy)
	{
		Enemy->AfterMovement(DeltaTime);
	}
}

void UMindEnemyMovement::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	Velocity.X = Planned.X;
	Velocity.Y = Planned.Y;
}

FVector UMindEnemyMovement::GetFeet() const
{
	return GetActorFeetLocation() - FVector(0.0, 0.0, (MIN_FLOOR_DIST + MAX_FLOOR_DIST) / 2.0);
}
