#pragma once

#include "CoreMinimal.h"

/**
 * Único lugar que converte os números do jogo original para a Unreal.
 *
 * Godot:  metros, Y para cima, mão direita, frente em -Z, ângulos em radianos.
 * Unreal: centímetros, Z para cima, mão esquerda, frente em +X, ângulos em graus.
 *
 * Os dados (`dados/*.json`) continuam em metros e nos eixos da Godot. Só o importador chama estas funções.
 * É a mesma conversão do importador glTF da Epic (ConversionUtilities.h), então malha e posição combinam sem ajuste.
 */
namespace MindUnits
{
	inline constexpr double CmPerMeter = 100.0;

	/** Direção ou eixo, sem escala. Trocar Y por Z também troca a mão do sistema. */
	inline FVector Direction(const FVector& Godot) { return FVector(Godot.X, Godot.Z, Godot.Y); }

	inline FVector Position(const FVector& GodotMeters) { return Direction(GodotMeters) * CmPerMeter; }

	/** Escala negativa (peça espelhada) é preservada. */
	inline FVector Scale(const FVector& Godot) { return FVector(Godot.X, Godot.Z, Godot.Y); }

	/** Não usar em luzes e marcadores: a luz da Godot aponta para -Z e a da Unreal para +X. Neles, usar LookRotation. */
	inline FQuat Rotation(const FQuat& Godot) { return FQuat(-Godot.X, -Godot.Z, -Godot.Y, Godot.W); }

	/** Rotação de uma luz ou marcador que, na Godot, aponta para -Z girado por `Godot`. */
	inline FRotator LookRotation(const FQuat& Godot)
	{
		return FRotationMatrix::MakeFromX(Direction(Godot.RotateVector(FVector(0.0, 0.0, -1.0)))).Rotator();
	}

	/** Cor da Godot (sRGB, como nos arquivos de imagem) para a cor linear dos materiais e luzes da Unreal. */
	inline FLinearColor Color(const FLinearColor& Srgb)
	{
		const auto ToLinear = [](float C) { return C <= 0.04045f ? C / 12.92f : FMath::Pow((C + 0.055f) / 1.055f, 2.4f); };
		return FLinearColor(ToLinear(Srgb.R), ToLinear(Srgb.G), ToLinear(Srgb.B), Srgb.A);
	}

	/** Guinada do personagem: na Godot a frente é (-sen, 0, -cos). */
	inline double Yaw(double GodotRadians)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(GodotRadians), -FMath::Sin(GodotRadians)));
	}
}
