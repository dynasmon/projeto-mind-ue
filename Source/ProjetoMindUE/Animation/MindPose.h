#pragma once

#include "BoneContainer.h"
#include "BonePose.h"

/**
 * Lê e muda uma pose no espaço da malha, em centímetros. Cada consulta percorre só os pais do osso pedido:
 * as camadas procedurais mexem em poucos ossos de um esqueleto de mais de cem.
 */
class FMindPose
{
public:
	using FBone = FCompactPoseBoneIndex;

	explicit FMindPose(FCompactPose& InPose) : Pose(InPose) {}

	/** Inválido se o esqueleto não tiver o osso. */
	static FBone Find(const FBoneContainer& Bones, FName Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FBone(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	/** Posição de descanso, no espaço da malha. */
	static FTransform GetRest(const FBoneContainer& Bones, FBone Bone)
	{
		FTransform Result = Bones.GetRefPoseTransform(Bone);
		for (FBone Parent = Bones.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Bones.GetParentBoneIndex(Parent))
		{
			Result *= Bones.GetRefPoseTransform(Parent);
		}
		return Result;
	}

	FTransform Get(FBone Bone) const
	{
		FTransform Result = Pose[Bone];
		for (FBone Parent = Pose.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			Result *= Pose[Parent];
		}
		return Result;
	}

	FVector GetPosition(FBone Bone) const { return Get(Bone).GetTranslation(); }

	void Set(FBone Bone, const FTransform& Target)
	{
		const FBone Parent = Pose.GetParentBoneIndex(Bone);
		Pose[Bone] = Parent.IsValid() ? Target.GetRelativeTransform(Get(Parent)) : Target;
	}

	void SetRotation(FBone Bone, const FQuat& Rotation)
	{
		const FBone Parent = Pose.GetParentBoneIndex(Bone);
		Pose[Bone].SetRotation((Parent.IsValid() ? Get(Parent).GetRotation().Inverse() * Rotation : Rotation).GetNormalized());
	}

	/** Gira o osso, e tudo o que pende dele, em torno da própria origem. */
	void Rotate(FBone Bone, const FQuat& Turn) { SetRotation(Bone, Turn * Get(Bone).GetRotation()); }

	/** Leva a ponta de uma cadeia de dois ossos até `Target`, dobrando para o lado de `Pole`. A torção que veio do clipe fica. */
	void BendTo(FBone Root, FBone Middle, FBone End, double RootLength, double MiddleLength, const FVector& Target, const FVector& Pole);

private:
	FCompactPose& Pose;
};
