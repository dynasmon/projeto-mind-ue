#include "Animation/MindClipPlayer.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Core/MindMath.h"

double FMindClip::GetWeight() const
{
	return Blend > 0.0 ? MindMath::SmoothStep(0.0, Blend, Age) : 1.0;
}

bool FMindClip::IsFinished() const
{
	return !bLoop && Speed != 0.0 && Time >= To;
}

void FMindClip::Advance(double Delta)
{
	Time += Speed * Delta;
	const double Length = To - From;
	if (!bLoop)
	{
		Time = FMath::Min(Time, To);
	}
	else if (Length > 0.0)
	{
		Time = From + FMath::Fmod(FMath::Fmod(Time - From, Length) + Length, Length);
	}
}

void FMindClipPlayer::Play(const UAnimSequence& Sequence, double Blend, double Speed, double From, double To)
{
	if (Clips.Num() == 4)
	{
		Clips.RemoveAt(0);
	}
	FMindClip& Clip = Clips.AddDefaulted_GetRef();
	Clip.Sequence = &Sequence;
	Clip.From = From;
	Clip.To = To >= 0.0 ? To : Sequence.GetPlayLength();
	Clip.Time = From;
	Clip.Speed = Speed;
	Clip.Blend = Clips.Num() > 1 ? Blend : 0.0;
	Clip.bLoop = Sequence.bLoop && To < 0.0;
	Rate = 1.0;
}

void FMindClipPlayer::Seek(double Time)
{
	if (!Clips.IsEmpty())
	{
		Clips.Last().Time = Time;
	}
}

void FMindClipPlayer::Advance(double Delta)
{
	for (int32 Index = 0; Index < Clips.Num(); ++Index)
	{
		const bool bCurrent = Index == Clips.Num() - 1;
		Clips[Index].Advance(bCurrent ? Delta * Rate : Delta);
		Clips[Index].Age += Delta;
	}
	// o que está debaixo de um clipe já inteiro não aparece mais
	for (int32 Index = Clips.Num() - 1; Index > 0; --Index)
	{
		if (Clips[Index].GetWeight() >= 1.0)
		{
			Clips.RemoveAt(0, Index);
			break;
		}
	}
}

void FMindClipPlayer::Evaluate(FPoseContext& Output) const
{
	if (Clips.IsEmpty())
	{
		Output.ResetToRefPose();
		return;
	}
	const auto Read = [](const FMindClip& Clip, FPoseContext& Context)
	{
		FAnimationPoseData Pose(Context);
		Clip.Sequence->GetAnimationPose(Pose, FAnimExtractContext(Clip.Time, false, {}, Clip.bLoop));
	};
	Read(Clips[0], Output);
	for (int32 Index = 1; Index < Clips.Num(); ++Index)
	{
		FPoseContext Next(Output);
		Read(Clips[Index], Next);
		FAnimationRuntime::LerpPoses(Output.Pose, Next.Pose, Output.Curve, Next.Curve, Clips[Index].GetWeight());
	}
}
