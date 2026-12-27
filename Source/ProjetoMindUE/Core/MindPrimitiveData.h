#pragma once

#include "Components/PrimitiveComponent.h"

/**
 * Valores que cada ator passa aos materiais dele, sem criar um material por ator (Custom Primitive Data).
 * As posições são as mesmas de Scripts/mind_materiais_personagens.py; `ProjetoMind.Personagens.Materiais` confere.
 */
namespace MindPrimitiveData
{
	inline constexpr int32 Flash = 0;
	/** Cor linear: ocupa quatro posições. */
	inline constexpr int32 FlashColor = 1;
	inline constexpr int32 Dissolve = 5;
	/** Cor linear do contorno, com a força no alfa: ocupa quatro posições. */
	inline constexpr int32 Aura = 6;
	inline constexpr int32 Eyes = 10;
	/** Brilho das runas da arma. */
	inline constexpr int32 Charge = 11;

	inline void Set(UPrimitiveComponent& Component, int32 Index, float Value) { Component.SetCustomPrimitiveDataFloat(Index, Value); }
	inline void Set(UPrimitiveComponent& Component, int32 Index, const FLinearColor& Color) { Component.SetCustomPrimitiveDataVector4(Index, FVector4(Color)); }

	/** Sem isto, o material usa os valores padrão dele, e não os de um corpo inteiro e apagado. */
	inline void Reset(UPrimitiveComponent& Component)
	{
		Set(Component, Flash, 0.0f);
		Set(Component, FlashColor, FLinearColor::White);
		Set(Component, Dissolve, 0.0f);
		Set(Component, Aura, FLinearColor::Transparent);
		Set(Component, Eyes, 0.6f);
		Set(Component, Charge, 0.1f);
	}
}
