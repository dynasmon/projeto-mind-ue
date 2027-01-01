#include "Core/MindRecords.h"

#include "Core/MindOptions.h"

namespace
{
	/** Um campo por dificuldade, como no original. */
	FString FMindSettingsDefaults::* const Fields[] = { &FMindSettingsDefaults::HordeRecord0, &FMindSettingsDefaults::HordeRecord1, &FMindSettingsDefaults::HordeRecord2, &FMindSettingsDefaults::HordeRecord3 };
}

TOptional<FMindRecord> MindRecords::Get(int32 Level)
{
	return Parse(MindOptions::Get().*Fields[Level]);
}

void MindRecords::Add(int32 Level, const FMindRecord& Run)
{
	const FString Text = Print(Merge(Get(Level), Run));
	MindOptions::Change([&](FMindSettingsDefaults& Options) { Options.*Fields[Level] = Text; });
	MindOptions::Save();
}

FMindRecord MindRecords::Merge(const TOptional<FMindRecord>& Old, const FMindRecord& Run)
{
	if (!Old)
	{
		return Run;
	}
	const bool bBetter = Run.bWon != Old->bWon ? Run.bWon : Run.Waves > Old->Waves || (Run.bWon && Run.Waves == Old->Waves && Run.Seconds < Old->Seconds);
	FMindRecord Best = bBetter ? Run : *Old;
	Best.Combo = FMath::Max(Run.Combo, Old->Combo);
	return Best;
}

TOptional<FMindRecord> MindRecords::Parse(const FString& Text)
{
	TArray<FString> Parts;
	if (Text.ParseIntoArray(Parts, TEXT("/")) != 4 || Parts.ContainsByPredicate([](const FString& Part) { return !Part.IsNumeric(); }))
	{
		return {};
	}
	return FMindRecord{ FCString::Atoi(*Parts[0]), FCString::Atoi(*Parts[1]) != 0, FCString::Atod(*Parts[2]), FCString::Atoi(*Parts[3]) };
}

FString MindRecords::Print(const FMindRecord& Record)
{
	return FString::Printf(TEXT("%d/%d/%.1f/%d"), Record.Waves, Record.bWon ? 1 : 0, Record.Seconds, Record.Combo);
}
