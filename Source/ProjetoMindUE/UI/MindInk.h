#pragma once

#include "Data/MindData.h"
#include "Data/MindRules.h"

/** Paleta e misturas de cor da interface (scripts/ui/ui_kit.gd). */
namespace MindInk
{
	inline const FMindUiKitRules& Kit() { return MindData::Rules().UiKit; }

	inline FLinearColor Clear(const FLinearColor& Color, double Alpha) { return Color.CopyWithNewOpacity(Alpha); }
	inline FLinearColor White(double Alpha = 1.0) { return FLinearColor(1.0f, 1.0f, 1.0f, Alpha); }
	inline FLinearColor Black(double Alpha) { return FLinearColor(0.0f, 0.0f, 0.0f, Alpha); }

	/** Mistura como a tela mostra: a conta em luz linear clarearia demais as cores escuras. */
	inline FLinearColor Mix(const FLinearColor& From, const FLinearColor& To, double Share)
	{
		const auto Channel = [Share](double A, double B) { return FMath::Pow(FMath::Lerp(FMath::Pow(A, 1.0 / 2.2), FMath::Pow(B, 1.0 / 2.2), Share), 2.2); };
		return FLinearColor(Channel(From.R, To.R), Channel(From.G, To.G), Channel(From.B, To.B), FMath::Lerp(From.A, To.A, Share));
	}

	/** Escurece nesta fração. */
	inline FLinearColor Darker(const FLinearColor& Color, double Share) { return Clear(Mix(Color, FLinearColor::Black, Share), Color.A); }

	/** Uma casa decimal, com vírgula. */
	inline FString Decimal(double Value) { return FString::Printf(TEXT("%.1f"), Value).Replace(TEXT("."), TEXT(",")); }
	/** Minutos e segundos. */
	inline FString Clock(double Seconds) { return FString::Printf(TEXT("%d:%02d"), static_cast<int32>(Seconds) / 60, static_cast<int32>(Seconds) % 60); }
}
