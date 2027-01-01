#include "Audio/MindConductor.h"

#include "Data/MindData.h"
#include "Data/MindRules.h"

namespace
{
	/** A próxima batida, ou o próximo compasso. */
	double NextOn(double Time, double Unit)
	{
		return (FMath::Floor(Time / Unit) + 1.0) * Unit;
	}
}

void FMindConductor::Reset()
{
	Parts.Init(0.0, MindData::Rules().Conductor.Levels);
	Parts[0] = 1.0;
	Before = Parts;
	Level = 0;
	Next = INDEX_NONE;
	At = Start = End = Held = 0.0;
	Cold = -1.0;
	bRising = bDrop = false;
}

void FMindConductor::Advance(double Now, int32 Target, double Step)
{
	const FMindConductorRules& Rules = MindData::Rules().Conductor;
	Target = FMath::Clamp(Target, 0, Rules.Levels - 1);
	if (Target > Level)
	{
		Cold = -1.0;
		bDrop = false;
		if (Next <= Level)
		{
			At = NextOn(Now + Rules.Rise * 0.5, Rules.Beat);
		}
		Next = Target;
		if (Now >= At - Rules.Rise)
		{
			Begin(Now, At, true);
		}
	}
	else if (Target < Level)
	{
		Cold = Cold < 0.0 ? Now : Cold;
		if (!bDrop && (Now - Cold < Rules.Patience || Now < Held))
		{
			Next = INDEX_NONE;
		}
		else
		{
			if (Next == INDEX_NONE)
			{
				// a próxima descida emenda no fim da anterior: um nível por compasso
				At = NextOn(FMath::Max(Now, End - 0.01), bDrop ? Rules.Beat : Rules.Bar);
			}
			Next = bDrop ? Target : Level - 1;
			if (Now + Step * 0.5 >= At)
			{
				Begin(Now, At + Rules.Fall, false);
			}
		}
	}
	else
	{
		Cold = -1.0;
		Next = INDEX_NONE;
		bDrop = false;
	}
	Mix(Now, Step);
}

void FMindConductor::Begin(double Now, double InEnd, bool bUp)
{
	Before = Parts;
	Level = Next;
	Next = INDEX_NONE;
	Start = Now;
	End = InEnd;
	bRising = bUp;
	Held = bUp ? End + MindData::Rules().Conductor.Hold : Held;
}

void FMindConductor::Mix(double Now, double Step)
{
	if (End <= 0.0)
	{
		return;
	}
	const double Way = Now + Step * 0.5 >= End ? 1.0 : FMath::Clamp((Now - Start) / FMath::Max(End - Start, 0.001), 0.0, 1.0);
	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		Parts[I] = FMath::Lerp(Before[I], I == Level ? 1.0 : 0.0, Way);
	}
	if (Way >= 1.0)
	{
		End = 0.0;
		if (bRising)
		{
			bRising = false;
			OnSurged.ExecuteIfBound(Level);
		}
	}
}

double FMindConductor::GetVolume(int32 Index) const
{
	// entre a soma linear, boa para partes iguais nos dois arranjos, e a de potência, boa para partes diferentes
	return Parts[Index] > 0.0005 ? FMath::Pow(Parts[Index], 0.7) : 0.0;
}
