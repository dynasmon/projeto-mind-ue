#include "Enemies/MindEnemyAnim.h"

#include "Animation/AnimSequence.h"
#include "Data/MindEnemyData.h"
#include "Enemies/MindEnemy.h"
#include "World/MindWeather.h"

namespace
{
	/** Três tiras de quatro ossos, dos ombros à barra. */
	constexpr int32 CapeStrips = 3;
	constexpr int32 CapeLinks = 4;
}

void FMindEnemyAnimProxy::PreEvaluateAnimation(UAnimInstance* Instance)
{
	Super::PreEvaluateAnimation(Instance);
	UMindEnemyAnim& Owner = *CastChecked<UMindEnemyAnim>(Instance);
	Input = Owner.Flex;
	ToWorld = Owner.GetSkelMeshComponent()->GetComponentTransform();
	Wind = UMindWeather::GetWind(Owner.GetWorld(), ToWorld.GetTranslation());
	Owner.Flex.Kick = FVector::ZeroVector;
	Owner.Flex.bCalm = false;
}

void FMindEnemyAnimProxy::FindBones(const FBoneContainer& Bones)
{
	Flex.FindBones(Bones);
	Cape.Clear();
	bCape = FMindPose::Find(Bones, TEXT("capa_0_0")).IsValid();
	if (!bCape)
	{
		return;
	}
	// couro pesado: pende, demora a seguir o corpo e quase não liga para o vento
	Cape.Settings = { .RootStiffness = 90.0, .TipStiffness = 14.0, .Damping = 3.0, .AirDrag = 1.4, .Gravity = 520.0, .Radius = 5.0, .TipLength = 20.0 };
	for (int32 Strip = 0; Strip < CapeStrips; ++Strip)
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<CapeLinks>> Chain;
		for (int32 Link = 0; Link < CapeLinks; ++Link)
		{
			Chain.Add(FMindPose::Find(Bones, *FString::Printf(TEXT("capa_%d_%d"), Strip, Link)));
		}
		Cape.Add(Bones, Chain);
	}
	const FVector Ahead(0.0, 0.0, 12.0);
	Cape.Capsules = {
		{ FMindPose::Find(Bones, TEXT("pelvis")), Ahead, 20.0, 5.0 },
		{ FMindPose::Find(Bones, TEXT("thigh_l")), Ahead, 13.0, 17.0 },
		{ FMindPose::Find(Bones, TEXT("thigh_r")), Ahead, 13.0, 17.0 },
		{ FMindPose::Find(Bones, TEXT("spine_02")), Ahead, 22.0, 3.0 },
	};
}

void FMindEnemyAnimProxy::Adjust(FPoseContext& Output, double Elapsed)
{
	Flex.Apply(Output.Pose, Input, Elapsed);
	if (bCape)
	{
		FMindPose Pose(Output.Pose);
		Cape.Simulate(Pose, ToWorld, Wind, Elapsed);
	}
}

FName UMindEnemyAnim::GetCatalogId() const
{
	return CastChecked<AMindEnemy>(GetOwningActor())->GetData().GetCatalogId();
}

void UMindEnemyAnim::Loop(FName Clip, double Blend, double Speed)
{
	if (Current != Clip)
	{
		Play(Clip, Blend);
		// cada um começa num ponto do passo: um grupo não marcha junto
		Clips.Seek(FMath::FRand() * FindClip(Clip).GetPlayLength());
	}
	Clips.Rate = Speed;
}

void UMindEnemyAnim::Once(FName Clip, double Blend, double Speed, double From, double To)
{
	Play(Clip, Blend, Speed, From, To);
}

void UMindEnemyAnim::Pose(FName Clip, double Time)
{
	if (Current != Clip)
	{
		Play(Clip, 0.12, 0.0, Time);
	}
	Clips.Seek(Time);
}
