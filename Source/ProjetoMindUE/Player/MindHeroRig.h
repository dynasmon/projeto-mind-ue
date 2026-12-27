#pragma once

#include "Animation/MindStrands.h"

/** O que o jogo pede ao corpo neste quadro, além do clipe. Posições no espaço da malha, em cm. */
struct FMindRigInput
{
	/** Quanto a mão esquerda segura o cabo, e em que altura da espada. */
	double GripWeight = 0.0;
	double GripOffset = 0.0;
	double FootWeight = 1.0;
	/** Altura e inclinação do chão sob cada pé: esquerdo e direito. */
	double Ground[2] = { 0.0, 0.0 };
	FVector Slope[2] = { FVector::UpVector, FVector::UpVector };
	FVector LookPoint = FVector::ForwardVector;
	double LookWeight = 0.0;
	/** Vento no mundo, em cm/s. */
	FVector Wind = FVector::ZeroVector;
};

/** O que o corpo devolve ao jogo. */
struct FMindRigOutput
{
	/** Onde o clipe pôs os pés, antes de eles se ajustarem ao chão. */
	FVector Foot[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** Antepé que tocou o chão neste quadro. */
	TOptional<FVector> Contact[2];
};

/**
 * Camada procedural do herói (scripts/player/procedural_rig.gd): olhar, segunda mão na espada, pés no relevo e cabelo.
 * Trabalha no espaço da malha: frente em +Y, alto em +Z, esquerda em +X.
 */
class FMindHeroRig
{
public:
	void FindBones(const FBoneContainer& Bones);
	void Apply(FCompactPose& Pose, const FTransform& ToWorld, const FMindRigInput& Input, double Delta, FMindRigOutput& Output);

private:
	void Look(FMindPose& Pose, const FMindRigInput& Input, double Delta);
	void Grip(FMindPose& Pose, const FMindRigInput& Input, double Delta);
	void Feet(FMindPose& Pose, const FMindRigInput& Input, double Delta, FMindRigOutput& Output);

	using FBone = FMindPose::FBone;

	struct FLimb
	{
		FBone Root = FBone(INDEX_NONE);
		FBone Middle = FBone(INDEX_NONE);
		FBone End = FBone(INDEX_NONE);
		double RootLength = 0.0;
		double MiddleLength = 0.0;
	};
	static FLimb FindLimb(const FBoneContainer& Bones, FName Root, FName Middle, FName End);

	FLimb LeftArm;
	FLimb Legs[2];
	FBone Balls[2] = { FBone(INDEX_NONE), FBone(INDEX_NONE) };
	FBone Pelvis = FBone(INDEX_NONE);
	FBone Neck = FBone(INDEX_NONE);
	FBone Head = FBone(INDEX_NONE);
	FBone Sword = FBone(INDEX_NONE);
	/** Soquete da arma visto da mão esquerda. */
	FTransform SocketInHand;

	FVector2D Gaze = FVector2D::ZeroVector;
	/** 1 quando a mão alcança o cabo sem atravessar o corpo. */
	double GripReach = 0.0;
	/** Giro da mão em torno do cabo escolhido no quadro anterior: só troca por um bem melhor. */
	int32 GripTurn = 0;
	double PelvisDrop = 0.0;
	double FootOffset[2] = { 0.0, 0.0 };
	FVector FootNormal[2] = { FVector::UpVector, FVector::UpVector };
	bool bFootDown[2] = { true, true };
	FMindStrands Hair;
};
