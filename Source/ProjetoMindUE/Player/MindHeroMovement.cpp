#include "Player/MindHeroMovement.h"

#include "Combat/MindCombat.h"
#include "Combat/MindMage.h"
#include "Components/CapsuleComponent.h"
#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Player/MindHero.h"

namespace
{
	/** Canal que só as paredes em que dá para se agarrar bloqueiam (Config/DefaultEngine.ini). */
	constexpr ECollisionChannel WallLatchChannel = ECC_GameTraceChannel1;
	/** Altura e alcance do raio que procura a parede. */
	constexpr double LatchRayHeight = 135.0;
	constexpr double LatchRayLength = 72.0;
	/** Distância do centro do corpo à parede. */
	constexpr double LatchGap = 40.0;
	constexpr double ShoveDecay = 6.5;
	/** Abaixo disto o herói está parado. */
	constexpr double StopSpeed = 5.0;
	/** Velocidade que sobra no chão enquanto canaliza uma magia. */
	constexpr double ChannelMoveShare = 0.55;
}

UMindHeroMovement::UMindHeroMovement()
{
	bOrientRotationToMovement = false;
	bUseControllerDesiredRotation = false;
	bRunPhysicsWithNoController = true;
	NavAgentProps.bCanCrouch = true;
	bCanWalkOffLedgesWhenCrouching = true;
	SetWalkableFloorAngle(50.0f);
	MaxStepHeight = 35.0f;
	SetCrouchedHalfHeight(57.5f);
	// o passo nunca passa de 1/60 s: a 30 quadros por segundo o corpo não atravessa quinas nem muda de resposta
	MaxSimulationTimeStep = 1.0f / 60.0f;
	MaxSimulationIterations = 12;
	// as velocidades vêm todas de CalcVelocity
	MaxWalkSpeed = 10000.0f;
	MaxWalkSpeedCrouched = 10000.0f;
	AirControl = 1.0f;
}

AMindHero& UMindHeroMovement::Hero() const
{
	return *CastChecked<AMindHero>(CharacterOwner);
}

bool UMindHeroMovement::HasControl() const
{
	return Hero().bControlEnabled && !Hero().IsStunned() && !Hero().IsGhost();
}

void UMindHeroMovement::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	if (!CharacterOwner || DeltaTime <= 0.0f)
	{
		Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
		return;
	}

	Hero().BeforeMovement(DeltaTime);
	DashCooldown = FMath::Max(0.0, DashCooldown - DeltaTime);
	JumpBuffer = FMath::Max(0.0, JumpBuffer - DeltaTime);
	LatchLock = FMath::Max(0.0, LatchLock - DeltaTime);
	if (Hero().IsGhost())
	{
		// quem move o corpo é o especial
		Velocity = BodyAcceleration = FVector::ZeroVector;
		ClearPushes();
		Hero().AfterMovement(DeltaTime);
		return;
	}

	const FVector OldVelocity = Velocity;
	bRunning = HasControl() && bWishRun && (!bWishCrouch || !IsMovingOnGround());
	if (State != EMindPlayerState::Dash && State != EMindPlayerState::Latch)
	{
		// correr levanta quem travou o agachar
		if (HasControl() && bWishRun && WantsToMove())
		{
			bCrouchLocked = false;
		}
		bWantsToCrouch = HasControl() && (bWishCrouch || bCrouchLocked) && IsMovingOnGround();
		if (IsMovingOnGround())
		{
			Coyote = CoyoteTime;
			AirJumps = 1;
			AirHits = 0;
		}
		else
		{
			Coyote -= DeltaTime;
		}
		TryJump();
	}

	bJustLanded = false;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (State != EMindPlayerState::Dash && State != EMindPlayerState::Latch)
	{
		if (bJustLanded && IsMovingOnGround())
		{
			// o pulo guardado sai no quadro em que toca o chão: a 30 quadros por segundo, esperar o próximo o perderia
			Coyote = CoyoteTime;
			AirJumps = 1;
			AirHits = 0;
			TryJump();
		}
		TurnToVelocity(DeltaTime);
		State = !IsMovingOnGround() ? EMindPlayerState::Air : IsCrouching() ? EMindPlayerState::Crouch : EMindPlayerState::Ground;
		if (State == EMindPlayerState::Air)
		{
			TryLatch();
		}
	}
	BodyAcceleration = (Velocity - OldVelocity) / DeltaTime;
	Hero().AfterMovement(DeltaTime);
}

// --- passo de movimento -------------------------------------------------------------------------

void UMindHeroMovement::PerformMovement(float DeltaTime)
{
	// a esquiva termina no instante exato, no meio do quadro se for preciso
	if (State == EMindPlayerState::Dash)
	{
		const float Dash = FMath::Min(DeltaTime, static_cast<float>(DashLeft));
		DashLeft -= Dash;
		Super::PerformMovement(Dash);
		if (DashLeft > UE_KINDA_SMALL_NUMBER)
		{
			return;
		}
		EndDash();
		DeltaTime -= Dash;
		if (DeltaTime < MIN_TICK_TIME)
		{
			return;
		}
	}
	ApplyPushes(DeltaTime);
	Super::PerformMovement(DeltaTime);
}

void UMindHeroMovement::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	SettleVelocity();
	if (State == EMindPlayerState::Dash)
	{
		Velocity = DashDir * DashSpeed;
		return;
	}

	const bool bGrounded = IsMovingOnGround();
	const bool bMoving = WantsToMove() && HasControl();
	const double Speed = IsCrouching() ? CrouchSpeed : bRunning ? RunSpeed : WalkSpeed;
	const double Share = Hero().IsAttacking() ? AttackMoveShare : bGrounded && Hero().Mage().IsChanneling() ? ChannelMoveShare : 1.0;
	const FVector Want = bMoving ? WishDir * Speed * Share : FVector::ZeroVector;
	double Rate = bMoving ? AccelResponse : BrakeResponse;
	if (!bGrounded)
	{
		Rate *= bMoving ? AirControlShare : AirBrakeShare;
	}
	Rate = MindMath::ContinuousRate(Rate);

	const FVector Start = Velocity;
	const double Left = FMath::Exp(-Rate * DeltaTime);
	StepEnd = Want + (Start - Want) * Left;
	if (StepEnd.SizeSquared() < FMath::Square(StopSpeed))
	{
		StepEnd = FVector::ZeroVector;
	}
	if (!bGrounded)
	{
		// a queda já anda pela média entre o começo e o fim do passo
		Velocity = StepEnd;
		return;
	}
	StepMean = Want + (Start - Want) * (1.0 - Left) / (Rate * DeltaTime);
	Velocity = StepMean;
	bStepPending = true;
}

void UMindHeroMovement::SettleVelocity()
{
	if (!bStepPending)
	{
		return;
	}
	bStepPending = false;
	const FVector Walked = MindMath::Flat(Velocity);
	const double Mean = StepMean.Size2D();
	// numa parede o corpo só andou parte do caminho: a velocidade do fim perde a mesma parte
	Velocity = Walked.Equals(StepMean, 1.0) || Mean < 1.0 ? StepEnd : Walked * (StepEnd.Size2D() / Mean);
}

void UMindHeroMovement::PhysWalking(float DeltaTime, int32 Iterations)
{
	Super::PhysWalking(DeltaTime, Iterations);
	SettleVelocity();
}

void UMindHeroMovement::PhysFalling(float DeltaTime, int32 Iterations)
{
	SettleVelocity();
	Super::PhysFalling(DeltaTime, Iterations);
	FallSpeed = IsFalling() ? FMath::Max(0.0, -Velocity.Z) : FallSpeed;
}

float UMindHeroMovement::GetGravityZ() const
{
	if (!CharacterOwner)
	{
		return -Gravity;
	}
	return State == EMindPlayerState::Dash ? 0.0f : -Gravity * Hero().GetAirGravityScale();
}

FVector UMindHeroMovement::NewFallVelocity(const FVector& InitialVelocity, const FVector& InGravity, float DeltaTime) const
{
	FVector Result = InitialVelocity + InGravity * DeltaTime;
	Result.Z = FMath::Max(Result.Z, -MaxFallSpeed);
	return Result;
}

void UMindHeroMovement::ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations)
{
	const double Impact = FMath::Max(FallSpeed, -Velocity.Z);
	FallSpeed = 0.0;
	bJustLanded = true;
	Super::ProcessLanded(Hit, RemainingTime, Iterations);
	if (State != EMindPlayerState::Dash)
	{
		Hero().NotifyLanded(Impact);
	}
}

// --- empurrões ----------------------------------------------------------------------------------

void UMindHeroMovement::Lunge(const FVector& Direction, double Distance, double Time)
{
	LungeLeft = Direction * Distance;
	LungeSpeed = Distance / Time;
}

void UMindHeroMovement::ClearPushes()
{
	LungeLeft = FVector::ZeroVector;
	ShoveVelocity = FVector::ZeroVector;
}

void UMindHeroMovement::ApplyPushes(double Delta)
{
	const FVector LungeStep = LungeLeft.GetClampedToMaxSize(LungeSpeed * Delta);
	LungeLeft -= LungeStep;
	FVector Step = LungeStep;
	if (ShoveVelocity.SizeSquared() > FMath::Square(20.0))
	{
		Step += ShoveVelocity * MindMath::Ease(ShoveDecay, Delta) / ShoveDecay;
		ShoveVelocity *= FMath::Exp(-ShoveDecay * Delta);
	}
	if (Step.IsNearlyZero() || IsLatched())
	{
		return;
	}
	if (IsMovingOnGround())
	{
		MoveAlongFloor(Step / Delta, Delta);
		bForceNextFloorCheck = true;
		return;
	}
	FHitResult Hit;
	SafeMoveUpdatedComponent(Step, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		SlideAlongSurface(Step, 1.0f - Hit.Time, Hit.Normal, Hit, true);
	}
}

// --- pulo ---------------------------------------------------------------------------------------

void UMindHeroMovement::TryJump()
{
	if (JumpBuffer <= 0.0 || !HasControl())
	{
		return;
	}
	if (Coyote > 0.0)
	{
		JumpBuffer = 0.0;
		Coyote = 0.0;
		bCrouchLocked = false;
		bWantsToCrouch = false;
		Velocity.Z = JumpSpeed;
		SetMovementMode(MOVE_Falling);
		Hero().NotifyJumped(EMindJump::Ground);
	}
	else if (AirJumps > 0)
	{
		JumpBuffer = 0.0;
		--AirJumps;
		if (WantsToMove())
		{
			Velocity = WishDir.GetSafeNormal2D() * FMath::Max(Velocity.Size2D(), static_cast<double>(DoubleJumpBoost));
		}
		Velocity.Z = DoubleJumpSpeed;
		Hero().NotifyJumped(EMindJump::Double);
	}
}

void UMindHeroMovement::AirHold()
{
	constexpr double Hold = 200.0;
	if (IsMovingOnGround() || Velocity.Z >= Hold)
	{
		return;
	}
	Velocity.Z = FMath::Max(Velocity.Z, Hold * FMath::Pow(0.6, FMath::Max(0, AirHits - 3)));
	++AirHits;
}

void UMindHeroMovement::TurnToVelocity(double Delta)
{
	if (Velocity.SizeSquared2D() > FMath::Square(25.0) && !Hero().IsAttacking() && !Hero().Combat().IsAiming() && WantsToMove() && HasControl())
	{
		const double Yaw = Hero().GetActorRotation().Yaw;
		Hero().Face(Yaw + MindMath::Turn(Yaw, MindMath::YawOf(Velocity)) * MindMath::Ease(TurnResponse, Delta));
	}
}

// --- esquiva ------------------------------------------------------------------------------------

bool UMindHeroMovement::StartDash()
{
	if (DashCooldown > 0.0 || State == EMindPlayerState::Dash)
	{
		return false;
	}
	if (State == EMindPlayerState::Latch)
	{
		LeaveWall(0.0);
	}
	DashDir = WantsToMove() ? WishDir.GetSafeNormal2D() : FRotator(0.0, Hero().View.Yaw, 0.0).Vector();
	Hero().Face(MindMath::YawOf(DashDir));
	State = EMindPlayerState::Dash;
	DashLeft = DashTime;
	DashCooldown = DashCooldownTime;
	bCrouchLocked = false;
	bWantsToCrouch = false;
	bStepPending = false;
	ClearPushes();
	Velocity = DashDir * DashSpeed;
	// a esquiva atravessa os inimigos
	Hero().GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	return true;
}

void UMindHeroMovement::EndDash()
{
	if (State != EMindPlayerState::Dash)
	{
		return;
	}
	DashLeft = 0.0;
	State = IsMovingOnGround() ? EMindPlayerState::Ground : EMindPlayerState::Air;
	Velocity = WantsToMove() ? DashDir * RunSpeed : FVector::ZeroVector;
	Hero().GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Hero().NotifyDashEnded();
}

FVector UMindHeroMovement::FindBlink(const FVector& Direction, double Reach) const
{
	constexpr double Stride = 40.0;
	constexpr double Step = 70.0;
	/** Mais de frente para a parede que isto, para. */
	constexpr double Graze = 0.5;
	constexpr double Slack = 0.5;
	const UCapsuleComponent& Capsule = *Hero().GetCapsuleComponent();
	const FCollisionShape Body = Capsule.GetCollisionShape();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(MindBlink), false, CharacterOwner);
	// a mesma colisão de quem anda, menos a dos inimigos
	FCollisionResponseParams Response(Capsule.GetCollisionResponseToChannels());
	Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	/** Leva a cápsula por este caminho até encostar em algo. */
	const auto Sweep = [&](FVector& At, const FVector& Way)
	{
		FHitResult Hit;
		const bool bHit = GetWorld()->SweepSingleByChannel(Hit, At, At + Way, FQuat::Identity, Capsule.GetCollisionObjectType(), Body, Query, Response);
		At += bHit ? Way.GetSafeNormal() * FMath::Max(0.0, Hit.Distance - Slack) : Way;
		return Hit;
	};
	/** Desce até o chão, se houver um até esta distância. */
	const auto Drop = [&](FVector& At, double Distance)
	{
		FVector Low = At;
		At = Sweep(Low, FVector(0.0, 0.0, -Distance)).bBlockingHit ? Low : At;
	};

	FVector At = UpdatedComponent->GetComponentLocation();
	bool bStopped = false;
	for (double Left = Reach; Left > 0.0 && !bStopped; Left -= Stride)
	{
		const double Level = At.Z;
		Sweep(At, FVector(0.0, 0.0, Step));
		const FVector From = At;
		const FVector Way = Direction * FMath::Min(Stride, Left);
		FHitResult Wall = Sweep(At, Way);
		if (Wall.bBlockingHit)
		{
			const FVector Normal = Wall.Normal.GetSafeNormal2D();
			bStopped = Wall.bStartPenetrating || FVector::DotProduct(Direction, -Normal) > Graze;
			if (!bStopped)
			{
				const FVector Rest = FVector::VectorPlaneProject(From + Way - At, Normal);
				At += Normal * Slack;
				bStopped = Sweep(At, Rest).bBlockingHit;
			}
		}
		Sweep(At, FVector(0.0, 0.0, Level - At.Z));
		Drop(At, Step);
	}
	Drop(At, 4000.0);
	return At - FVector(0.0, 0.0, Body.GetCapsuleHalfHeight() + Slack);
}

// --- parede -------------------------------------------------------------------------------------

void UMindHeroMovement::TryLatch()
{
	if (LatchLock > 0.0 || !WantsToMove() || !HasControl() || Velocity.Z > 550.0 || Hero().IsAttacking())
	{
		return;
	}
	const FVector Feet = GetFeet();
	const FVector From = Feet + FVector(0.0, 0.0, LatchRayHeight);
	const FVector Direction = WishDir.GetSafeNormal2D();
	FHitResult Hit;
	if (Feet.Z < 90.0 || !GetWorld()->LineTraceSingleByChannel(Hit, From, From + Direction * LatchRayLength, WallLatchChannel, FCollisionQueryParams(SCENE_QUERY_STAT(MindLatch), false, CharacterOwner)))
	{
		return;
	}
	if (FMath::Abs(Hit.ImpactNormal.Z) > 0.25 || FVector::DotProduct(Direction, -Hit.ImpactNormal) < 0.45)
	{
		return;
	}
	LatchNormal = Hit.ImpactNormal.GetSafeNormal2D();
	LatchLeft = LatchTime;
	State = EMindPlayerState::Latch;
	AirJumps = 1;
	AirHits = 0;
	FallSpeed = 0.0;
	Velocity = FVector::ZeroVector;
	SetMovementMode(MOVE_Custom);
	Hero().Face(MindMath::YawOf(-LatchNormal));
	Hero().AddActorWorldOffset(LatchNormal * (LatchGap - FVector::DotProduct(From - Hit.ImpactPoint, LatchNormal)));
	Hero().NotifyLatched(LatchNormal);
}

void UMindHeroMovement::PhysCustom(float DeltaTime, int32 Iterations)
{
	LatchLeft -= DeltaTime;
	if (JumpBuffer > 0.0 && HasControl())
	{
		JumpBuffer = 0.0;
		LeaveWall(0.18);
		Velocity = LatchNormal * WallJumpPush + FVector(0.0, 0.0, WallJumpUp) + (WantsToMove() ? WishDir * 200.0 : FVector::ZeroVector);
		Hero().Face(MindMath::YawOf(LatchNormal));
		Hero().NotifyJumped(EMindJump::Wall);
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}

	// escorrega devagar, encostado na parede
	Velocity = FVector(0.0, 0.0, -LatchSlide);
	FHitResult Hit;
	SafeMoveUpdatedComponent((Velocity - LatchNormal * 40.0) * DeltaTime, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		SlideAlongSurface((Velocity - LatchNormal * 40.0) * DeltaTime, 1.0f - Hit.Time, Hit.Normal, Hit, true);
	}
	FFindFloorResult Floor;
	FindFloor(UpdatedComponent->GetComponentLocation(), Floor, false);
	const bool bTouchedFloor = Floor.IsWalkableFloor() && Floor.GetDistanceToFloor() < 5.0f;
	if (bTouchedFloor || LatchLeft <= 0.0 || !HasControl() || bWishCrouch || (WantsToMove() && FVector::DotProduct(WishDir, LatchNormal) > 0.6))
	{
		LeaveWall(0.35);
	}
}

void UMindHeroMovement::LeaveWall(double Lock)
{
	LatchLock = Lock;
	State = EMindPlayerState::Air;
	SetMovementMode(MOVE_Falling);
}

void UMindHeroMovement::DropFromWall()
{
	if (State == EMindPlayerState::Latch)
	{
		LeaveWall(1.0);
	}
}

void UMindHeroMovement::Refresh()
{
	EndDash();
	DropFromWall();
	ClearPushes();
	bCrouchLocked = false;
	bStepPending = false;
	JumpBuffer = 0.0;
	DashCooldown = 0.0;
	LatchLock = 0.0;
	FallSpeed = 0.0;
	AirHits = 0;
	Velocity = FVector::ZeroVector;
	BodyAcceleration = FVector::ZeroVector;
}
