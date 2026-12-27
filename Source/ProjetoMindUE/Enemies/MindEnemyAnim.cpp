#include "Enemies/MindEnemyAnim.h"

#include "Animation/AnimSequence.h"

void FMindEnemyAnimProxy::PreEvaluateAnimation(UAnimInstance* Instance)
{
	Super::PreEvaluateAnimation(Instance);
	UMindEnemyAnim& Owner = *CastChecked<UMindEnemyAnim>(Instance);
	Input = Owner.Flex;
	Owner.Flex.Kick = FVector::ZeroVector;
	Owner.Flex.bCalm = false;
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
