#pragma once

#include "CoreMinimal.h"
#include "Data/MindTypes.h"
#include "InputCoreTypes.h"

/** Uma linha que muda um valor (scripts/ui/setting_row.gd). Não sabe o que o valor quer dizer: lê e escreve por quem a montou. */
struct FMindRow
{
	EMindSettingKind Kind = EMindSettingKind::Toggle;
	/** O que ela faz, no rodapé. */
	FString Hint;
	/** Os valores de uma lista. `Read` e `Write` usam o lugar dele aqui. */
	TArray<FString> Names;
	double Least = 0.0;
	double Most = 1.0;
	double Step = 0.05;
	TFunction<double()> Read;
	TFunction<void(double)> Write;
	/** O valor de um controle deslizante, ou a tecla, em texto. */
	TFunction<FString()> Show;
	TFunction<void(const FKey&)> Bind;

	/** Largura do trilho e da coluna dos valores, e a folga até a borda. */
	static constexpr double Track = 260.0;
	static constexpr double TrackEnd = 108.0;

	/** Um passo para o lado. Falso se não há para onde ir. */
	bool Nudge(int32 Way) const
	{
		const double Now = Read ? Read() : 0.0;
		switch (Kind)
		{
		case EMindSettingKind::Toggle:
			Write(Now > 0.5 ? 0.0 : 1.0);
			return true;
		case EMindSettingKind::Choice:
			Write((FMath::RoundToInt32(Now) + Way + Names.Num()) % Names.Num());
			return true;
		case EMindSettingKind::Slider:
			return Place(Now + Step * Way);
		default:
			return false;
		}
	}
	/** Leva o controle deslizante ao passo mais próximo daqui. */
	bool Place(double Value) const
	{
		const double Next = FMath::Clamp(FMath::RoundToDouble(Value / Step) * Step, Least, Most);
		if (FMath::IsNearlyEqual(Next, Read(), Step * 0.01))
		{
			return false;
		}
		Write(Next);
		return true;
	}
	double GetShare() const { return FMath::Clamp((Read() - Least) / (Most - Least), 0.0, 1.0); }
};
