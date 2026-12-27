#pragma once

#include "CoreMinimal.h"

class UAnimSequence;
struct FPoseContext;

/** Um trecho de clipe tocando, e quanto ele já tomou o lugar do anterior. */
struct FMindClip
{
	const UAnimSequence* Sequence = nullptr;
	double Time = 0.0;
	double From = 0.0;
	double To = 0.0;
	double Speed = 1.0;
	/** Duração da entrada e quanto dela já passou. */
	double Blend = 0.0;
	double Age = 0.0;
	bool bLoop = false;

	double GetWeight() const;
	bool IsFinished() const;
	void Advance(double Delta);
};

/** Toca clipes como o AnimationPlayer do original: um trecho, uma velocidade e a mistura com o que vinha antes. */
class PROJETOMINDUE_API FMindClipPlayer
{
public:
	/** `To` negativo: até o fim do clipe. Velocidade zero segura a pose. */
	void Play(const UAnimSequence& Sequence, double Blend, double Speed = 1.0, double From = 0.0, double To = -1.0);
	void Seek(double Time);
	void Advance(double Delta);
	void Evaluate(FPoseContext& Output) const;

	const FMindClip* GetCurrent() const { return Clips.IsEmpty() ? nullptr : &Clips.Last(); }
	double GetTime() const { return Clips.IsEmpty() ? 0.0 : Clips.Last().Time; }
	/** Falso quando um trecho sem repetição chegou ao fim. */
	bool IsPlaying() const { return !Clips.IsEmpty() && !Clips.Last().IsFinished(); }

	/** Multiplica a velocidade do clipe atual, sem mexer na mistura. */
	double Rate = 1.0;

private:
	/** O último é o atual; os outros estão saindo. */
	TArray<FMindClip, TInlineAllocator<4>> Clips;
};
