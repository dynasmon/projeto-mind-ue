#include "Animation/MindAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"

void FMindAnimProxy::PreEvaluateAnimation(UAnimInstance* Instance)
{
	Super::PreEvaluateAnimation(Instance);
	UMindAnimInstance& Owner = *CastChecked<UMindAnimInstance>(Instance);
	Clips = Owner.Clips;
	Delta = Owner.Pending;
	Owner.Pending = 0.0;
}

bool FMindAnimProxy::Evaluate(FPoseContext& Output)
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	if (BonesSerial != Bones.GetSerialNumber())
	{
		BonesSerial = Bones.GetSerialNumber();
		FindBones(Bones);
	}
	Clips.Evaluate(Output);
	Adjust(Output, Delta);
	return true;
}

const UAnimSequence& UMindAnimInstance::FindClip(FName Name) const
{
	return *MindData::Catalog(GetCatalogId()).Find<UAnimSequence>(Name);
}

void UMindAnimInstance::Play(FName Clip, double Blend, double Speed, double From, double To)
{
	Current = Clip;
	Clips.Play(FindClip(Clip), Blend, Speed, From, To);
}

void UMindAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	Decide(DeltaSeconds);
	Clips.Advance(DeltaSeconds);
	Pending += DeltaSeconds;
}
