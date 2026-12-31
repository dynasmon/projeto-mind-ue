#pragma once

#include "Animation/MindStrands.h"
#include "Animation/MindWeight.h"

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
	/** Pistolas: para onde apontam e, por mão (esquerda e direita), quanto o braço está erguido e o coice. */
	FVector AimPoint = FVector::ForwardVector;
	double AimWeight[2] = { 0.0, 0.0 };
	double Recoil[2] = { 0.0, 0.0 };
	/** Guarda própria da arma: mão direita em relação ao peito, giro da espada e do tronco, em radianos. */
	double GuardWeight = 0.0;
	FVector GuardHand = FVector::ZeroVector;
	FQuat GuardSword = FQuat::Identity;
	double GuardTwist = 0.0;
	/** Vento no mundo, em cm/s. */
	FVector Wind = FVector::ZeroVector;
	/** Peso do corpo: quanto ele exagera o próprio movimento (1 num golpe) e o quanto a arma na mão puxa o pulso, 0 sem arma. */
	double Vigor = 0.0;
	double WeaponMass = 0.0;
	/** Trancos desde a última pose: quadril em cm/s e tronco em rad/s. */
	FVector HipKick = FVector::ZeroVector;
	FVector ChestKick = FVector::ZeroVector;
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
 * Camada procedural do herói (scripts/player/procedural_rig.gd): olhar, mira das pistolas, guarda da espada pesada, segunda mão no cabo,
 * pés no relevo e cabelo. O peso não existia no original: tronco e lâmina passam do ponto e assentam, e as pernas cedem no tranco.
 * Trabalha no espaço da malha: frente em +Y, alto em +Z, esquerda em +X.
 */
class FMindHeroRig
{
public:
	void FindBones(const FBoneContainer& Bones);
	void Apply(FCompactPose& Pose, const FTransform& ToWorld, const FMindRigInput& Input, double Delta, FMindRigOutput& Output);

private:
	/** O tronco e o pulso levam adiante o giro do clipe. */
	void Carry(FMindPose& Pose, const FMindRigInput& Input, double Delta);
	void Look(FMindPose& Pose, const FMindRigInput& Input, double Delta);
	/** O tronco sobe e desce com a mira e torce na guarda. */
	void Torso(FMindPose& Pose, const FMindRigInput& Input);
	void Aim(FMindPose& Pose, const FMindRigInput& Input, int32 Side);
	void Guard(FMindPose& Pose, const FMindRigInput& Input);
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
	/** Leva a mão a `Goal`, com o cotovelo para `Pole`. */
	static void Reach(FMindPose& Pose, const FLimb& Arm, const FTransform& Goal, const FVector& Pole, double Weight, double PoleWeight);

	/** Esquerdo e direito. */
	FLimb Arms[2];
	FLimb Legs[2];
	FBone Spine[3] = { FBone(INDEX_NONE), FBone(INDEX_NONE), FBone(INDEX_NONE) };
	FBone Balls[2] = { FBone(INDEX_NONE), FBone(INDEX_NONE) };
	FBone Pelvis = FBone(INDEX_NONE);
	FBone Neck = FBone(INDEX_NONE);
	FBone Head = FBone(INDEX_NONE);
	FBone Sword = FBone(INDEX_NONE);
	/** Soquete da arma visto de cada mão. */
	FTransform SocketInHand[2];

	FVector2D Gaze = FVector2D::ZeroVector;
	/** 1 quando a mão alcança o cabo sem atravessar o corpo. */
	double GripReach = 0.0;
	/** Giro da mão em torno do cabo escolhido no quadro anterior: só troca por um bem melhor. */
	int32 GripTurn = 0;
	double PelvisDrop = 0.0;
	FMindCarry ChestCarry;
	FMindCarry SwordCarry;
	FMindSpring ChestSway;
	FMindSpring HipSway;
	/** O giro a mais da arma, aplicado depois da guarda. */
	FQuat Wrist = FQuat::Identity;
	double FootOffset[2] = { 0.0, 0.0 };
	FVector FootNormal[2] = { FVector::UpVector, FVector::UpVector };
	bool bFootDown[2] = { true, true };
	FMindStrands Hair;
};
