#pragma once

#include "Components/ActorComponent.h"
#include "MindGuns.generated.h"

class AMindHero;
struct FMindAim;

/** Pistolas duplas do guerreiro: tiros que se alternam de mão, a Rajada e para onde os braços apontam (scripts/combat/warrior.gd). */
UCLASS()
class PROJETOMINDUE_API UMindGuns : public UActorComponent
{
	GENERATED_BODY()

public:
	/** O gatilho está preso. Quem controla escreve. */
	bool bTrigger = false;

	/** Seis tiros seguidos. */
	void StartBarrage();
	/** Baixa os braços e esquece a Rajada. */
	void Lower();
	/** Depois do movimento e dos golpes de espada. */
	void Advance(double Delta);

	/** Os braços estão erguidos, atirando ou logo depois. */
	bool IsAiming() const { return Pose > 0.0; }
	/** Ponto do mundo para onde os canos apontam. */
	const FVector& GetAimPoint() const { return AimPoint; }
	/** De 0 a 1, por mão: esquerda e direita. */
	double GetWeight(int32 Side) const { return Weight[Side]; }
	double GetRecoil(int32 Side) const { return Recoil[Side]; }

	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnShot, int32 /*0 esquerda, 1 direita*/, const FVector& /*cano*/, const FMindAim&);
	FOnShot OnShot;

private:
	AMindHero& Hero() const;
	void Fire(FName Attack);
	void UpdatePose(double Delta);

	/** Segundos até os braços baixarem. */
	double Pose = 0.0;
	double Cooldown = 0.0;
	int32 NextSide = 0;
	int32 BarrageLeft = 0;
	double BarrageTimer = 0.0;
	FVector AimPoint = FVector::ZeroVector;
	double Weight[2] = {};
	double Recoil[2] = {};
};
