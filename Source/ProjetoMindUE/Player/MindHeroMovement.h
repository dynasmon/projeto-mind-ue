#pragma once

#include "Data/MindTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MindHeroMovement.generated.h"

class AMindHero;

/**
 * Movimento do herói: andar, correr, agachar, pular, esquivar e agarrar paredes (scripts/player/player.gd).
 *
 * Os números são os do original, já corrigidos para o tempo contínuo: a altura do pulo e a distância da esquiva
 * são as mesmas a 30 ou a 240 quadros por segundo (`ProjetoMind.Movimento`).
 */
UCLASS()
class PROJETOMINDUE_API UMindHeroMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UMindHeroMovement();

	// --- pedidos de quem controla ---

	/** Direção pedida, no mundo, com comprimento de 0 a 1. */
	FVector WishDir = FVector::ZeroVector;
	bool bWishRun = false;
	bool bWishCrouch = false;

	/** O pulo pode ser pedido um pouco antes de tocar o chão. */
	void PressJump() { JumpBuffer = JumpBufferTime; }
	void ToggleCrouch() { bCrouchLocked = !bCrouchLocked; }
	/** Falso se a esquiva ainda não pode sair. */
	bool StartDash();
	void EndDash();

	// --- pedidos do combate ---

	/** Avanço de um golpe: exatamente `Distance`, que não vira inércia. */
	void Lunge(const FVector& Direction, double Distance, double Time = 0.07);
	/** Empurrão recebido, que se gasta sozinho. */
	void Shove(const FVector& Push) { ShoveVelocity = Push; }
	void ClearPushes();
	/** Sustentação de um golpe no ar. Os quatro primeiros seguram; depois cada um segura menos, até o corpo cair. */
	void AirHold();
	/**
	 * Até onde o corpo inteiro chega naquela direção, sem entrar em nada: sobe e desce degraus, passa por cima do que é baixo,
	 * segue a parede em que raspa e para na que está de frente. Devolve os pés, já no chão (CORRECOES.md, nº 22).
	 */
	FVector FindBlink(const FVector& Direction, double Reach) const;
	/** Quem morre não se segura na parede. */
	void DropFromWall();
	/** Recomeço de partida: nada da anterior passa adiante. */
	void Refresh();

	// --- consultas ---

	EMindPlayerState GetState() const { return State; }
	bool IsDashing() const { return State == EMindPlayerState::Dash; }
	bool IsLatched() const { return State == EMindPlayerState::Latch; }
	bool IsRunning() const { return bRunning; }
	bool WantsToMove() const { return WishDir.SizeSquared() > 0.01; }
	/** Aceleração do último passo, para inclinar o corpo. */
	FVector GetBodyAcceleration() const { return BodyAcceleration; }
	double GetDashCooldown() const { return DashCooldown; }
	/** Onde a sola toca o chão. */
	FVector GetFeet() const { return GetActorFeetLocation() - FVector(0.0, 0.0, GetFloorGap()); }
	/** O motor mantém a cápsula sempre a esta altura do chão. */
	static double GetFloorGap() { return (MIN_FLOOR_DIST + MAX_FLOOR_DIST) / 2.0; }

	// --- UCharacterMovementComponent ---

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void PerformMovement(float DeltaTime) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	virtual float GetGravityZ() const override;
	virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;
	virtual void PhysWalking(float DeltaTime, int32 Iterations) override;
	virtual void PhysFalling(float DeltaTime, int32 Iterations) override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations) override;

	/** Quantos golpes já deu sem tocar o chão. */
	int32 AirHits = 0;
	/** Pulos que ainda restam no ar. */
	int32 AirJumps = 1;

	// --- valores de player.gd ---

	UPROPERTY(EditAnywhere, Category = "Mind|Movimento", meta = (Units = "cm/s"))
	float WalkSpeed = 540.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento", meta = (Units = "cm/s"))
	float RunSpeed = 980.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento", meta = (Units = "cm/s"))
	float CrouchSpeed = 290.0f;
	/** Resposta exponencial ao acelerar e ao frear. */
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento")
	float AccelResponse = 16.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento")
	float BrakeResponse = 22.0f;
	/** Fração da resposta no ar, com e sem direção pedida. */
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento")
	float AirControlShare = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento")
	float AirBrakeShare = 0.12f;
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento")
	float TurnResponse = 14.0f;
	/** Velocidade que sobra durante um golpe. */
	UPROPERTY(EditAnywhere, Category = "Mind|Movimento")
	float AttackMoveShare = 0.32f;

	UPROPERTY(EditAnywhere, Category = "Mind|Pulo", meta = (Units = "cm/s"))
	float JumpSpeed = 981.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Pulo", meta = (Units = "cm/s"))
	float DoubleJumpSpeed = 1081.0f;
	/** Velocidade horizontal mínima de um pulo duplo com direção. */
	UPROPERTY(EditAnywhere, Category = "Mind|Pulo", meta = (Units = "cm/s"))
	float DoubleJumpBoost = 780.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Pulo")
	float Gravity = 2500.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Pulo", meta = (Units = "cm/s"))
	float MaxFallSpeed = 3200.0f;
	/** Ainda dá para pular por este tempo depois de sair da beirada. */
	UPROPERTY(EditAnywhere, Category = "Mind|Pulo", meta = (Units = "s"))
	float CoyoteTime = 0.10f;
	UPROPERTY(EditAnywhere, Category = "Mind|Pulo", meta = (Units = "s"))
	float JumpBufferTime = 0.12f;

	UPROPERTY(EditAnywhere, Category = "Mind|Esquiva", meta = (Units = "cm/s"))
	float DashSpeed = 2200.0f;
	/** 14 passos de 1/60 s no original. */
	UPROPERTY(EditAnywhere, Category = "Mind|Esquiva", meta = (Units = "s"))
	float DashTime = 14.0f / 60.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Esquiva", meta = (Units = "s"))
	float DashCooldownTime = 0.425f;

	UPROPERTY(EditAnywhere, Category = "Mind|Parede", meta = (Units = "s"))
	float LatchTime = 2.6f;
	UPROPERTY(EditAnywhere, Category = "Mind|Parede", meta = (Units = "cm/s"))
	float LatchSlide = 35.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Parede", meta = (Units = "cm/s"))
	float WallJumpUp = 1061.0f;
	UPROPERTY(EditAnywhere, Category = "Mind|Parede", meta = (Units = "cm/s"))
	float WallJumpPush = 920.0f;

private:
	AMindHero& Hero() const;
	bool HasControl() const;
	void ApplyPushes(double Delta);
	/** Troca a velocidade média do passo, usada para andar, pela do fim dele. */
	void SettleVelocity();
	void TryJump();
	void TurnToVelocity(double Delta);
	void TryLatch();
	void LeaveWall(double Lock);

	EMindPlayerState State = EMindPlayerState::Ground;
	bool bRunning = false;
	bool bCrouchLocked = false;
	double JumpBuffer = 0.0;
	double Coyote = 0.0;
	double DashLeft = 0.0;
	double DashCooldown = 0.0;
	FVector DashDir = FVector::ForwardVector;
	double LatchLeft = 0.0;
	double LatchLock = 0.0;
	FVector LatchNormal = FVector::ForwardVector;
	FVector LungeLeft = FVector::ZeroVector;
	double LungeSpeed = 0.0;
	FVector ShoveVelocity = FVector::ZeroVector;
	double FallSpeed = 0.0;
	FVector BodyAcceleration = FVector::ZeroVector;
	FVector StepMean = FVector::ZeroVector;
	FVector StepEnd = FVector::ZeroVector;
	bool bStepPending = false;
	bool bJustLanded = false;
};
