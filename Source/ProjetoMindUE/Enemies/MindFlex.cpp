#include "Enemies/MindFlex.h"

#include "Core/MindMath.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"

namespace
{
	constexpr double Damping = 11.0;
	constexpr double MaxSpeed = 14.0;
	/** Até onde o tronco passa do ponto num golpe, em radianos. */
	constexpr double MaxCarry = 0.22;
}

void FMindFlex::FindBones(const FBoneContainer& Bones)
{
	Spine.Reset();
	for (const FMindBoneWeight& Bone : MindData::Rules().Flex.Bones)
	{
		Spine.Add(FMindPose::Find(Bones, Bone.Bone));
	}
	Chest = FMindPose::Find(Bones, TEXT("spine_03"));
}

void FMindFlex::Apply(FCompactPose& Pose, const FMindFlexInput& Input, double Delta)
{
	if (Input.bCalm)
	{
		Blow.Stop();
		Carry.Stop();
		Look = FVector2D::ZeroVector;
		Lean = 0.0;
	}
	Blow.Speed = (Blow.Speed + Input.Kick).GetClampedToMaxSize(MaxSpeed);
	Blow.Advance(FVector::ZeroVector, Input.Stiffness, Damping, Delta);
	Look = MindMath::Approach(Look, Input.Look, 7.0, Delta);
	Lean = MindMath::Approach(Lean, Input.Lean, 16.0, Delta);

	const FMindFlexRules& Rules = MindData::Rules().Flex;
	const auto Share = [](const TArray<float>& Shares, int32 Index) { return Shares.IsValidIndex(Index) ? Shares[Index] : 0.0f; };
	FMindPose Body(Pose);
	const FVector Angle = Blow.At + (Chest.IsValid() ? Carry.Follow(Body.Get(Chest).GetRotation(), Input.Carry, MaxCarry, Delta).ToRotationVector() : FVector::ZeroVector);
	for (int32 Index = 0; Index < Spine.Num(); ++Index)
	{
		if (Spine[Index].IsValid())
		{
			const FQuat Twist = FQuat::MakeFromRotationVector(Angle * Rules.Bones[Index].Weight);
			const FQuat Rise(FVector::XAxisVector, Lean * Share(Rules.Lean, Index) + Look.Y * Share(Rules.Look, Index));
			const FQuat Turn(FVector::ZAxisVector, Look.X * Share(Rules.Look, Index));
			Body.Rotate(Spine[Index], Turn * Rise * Twist);
		}
	}
}
