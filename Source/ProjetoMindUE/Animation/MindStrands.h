#pragma once

#include "Animation/MindPose.h"

/** Como um fio de ossos reage. Rigidez e amortecimento por segundo: iguais em qualquer taxa de quadros. */
struct FMindStrandSettings
{
	/** Força que devolve cada elo à forma do penteado, na raiz e na ponta (1/s²). */
	double RootStiffness = 900.0;
	double TipStiffness = 260.0;
	/** Freio do balanço em relação à cabeça (1/s). */
	double Damping = 14.0;
	/** Freio do ar: é ele que joga o cabelo para trás na corrida (1/s). */
	double AirDrag = 2.2;
	double Gravity = 500.0;
	/** Espessura do fio nas colisões, em cm. */
	double Radius = 2.0;
	/** Comprimento do pedaço que passa do último osso, em cm. */
	double TipLength = 8.0;
};

/** Cápsula presa a um osso, ao longo do eixo Z dele. */
struct FMindBoneCapsule
{
	FCompactPoseBoneIndex Bone = FCompactPoseBoneIndex(INDEX_NONE);
	FVector Center = FVector::ZeroVector;
	double Radius = 0.0;
	double HalfLength = 0.0;
};

/** Mechas de cabelo e abas de roupa: cadeias de ossos com peso, vento e colisão com o corpo. */
class FMindStrands
{
public:
	FMindStrandSettings Settings;
	TArray<FMindBoneCapsule> Capsules;

	void Clear();
	/** Ossos do primeiro ao último da cadeia. */
	void Add(const FBoneContainer& Bones, TConstArrayView<FCompactPoseBoneIndex> Chain);
	void Simulate(FMindPose& Pose, const FTransform& ToWorld, const FVector& Wind, double Delta);

private:
	struct FStrand
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<4>> Bones;
		/** Direção e comprimento de cada elo, no espaço do próprio osso. */
		TArray<FVector, TInlineAllocator<4>> Axes;
		TArray<double, TInlineAllocator<4>> Lengths;
		/** Ponta de cada elo, no mundo. */
		TArray<FVector, TInlineAllocator<4>> Points;
		TArray<FVector, TInlineAllocator<4>> Speeds;
		TArray<FVector, TInlineAllocator<4>> RestPoints;
		FTransform Root;
		bool bAwake = false;
	};

	struct FWorldCapsule
	{
		FVector A;
		FVector B;
		double Radius;
	};

	/** `Scale`: a escala do corpo no mundo; os comprimentos guardados são os da malha. */
	void Reset(FStrand& Strand, const FTransform& Root, TConstArrayView<FQuat> Local, double Scale) const;
	void Step(FStrand& Strand, const FTransform& Root, TConstArrayView<FQuat> Local, TConstArrayView<FWorldCapsule> Body, const FVector& Wind, double Scale, double Delta) const;

	TArray<FStrand> Strands;
};
