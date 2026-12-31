#pragma once

#include "Animation/MindPose.h"
#include "Animation/MindWeight.h"

/** O que o jogo pede ao tronco neste quadro. Ângulos em radianos. */
struct FMindFlexInput
{
	/** Torque dos golpes desde a última pose, no espaço da malha. */
	FVector Kick = FVector::ZeroVector;
	/** Giro da cabeça e para cima. */
	FVector2D Look = FVector2D::ZeroVector;
	/** Tronco para cima, para a ponta da arma achar o jogador. */
	double Lean = 0.0;
	double Stiffness = 150.0;
	/** Quanto o tronco leva adiante o giro do próprio clipe, em radianos por rad/s. */
	double Carry = 0.0;
	bool bCalm = false;
};

/**
 * Vida por cima de qualquer animação: cada golpe torce a coluna como uma mola, a cabeça procura o jogador
 * e o tronco sobe ou desce para mirar a arma (scripts/enemies/flex.gd).
 */
class FMindFlex
{
public:
	void FindBones(const FBoneContainer& Bones);
	void Apply(FCompactPose& Pose, const FMindFlexInput& Input, double Delta);

private:
	TArray<FCompactPoseBoneIndex, TInlineAllocator<5>> Spine;
	FCompactPoseBoneIndex Chest = FCompactPoseBoneIndex(INDEX_NONE);
	FMindSpring Blow;
	FMindCarry Carry;
	FVector2D Look = FVector2D::ZeroVector;
	double Lean = 0.0;
};
