#pragma once

#include "CoreMinimal.h"

/**
 * Único lugar que converte os números do jogo original para a Unreal.
 *
 * Godot:  metros, Y para cima, mão direita, frente em -Z, ângulos em radianos.
 * Unreal: centímetros, Z para cima, mão esquerda, frente em +X, ângulos em graus.
 *
 * Os dados (`Dados/*.json`) continuam em metros e nos eixos da Godot. Só quem lê esses arquivos chama estas funções.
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
		// o eixo vertical também importa: um foco com imagem projetada (o vitral) não pode sair girado
		return FRotationMatrix::MakeFromXZ(Direction(Godot.RotateVector(FVector(0.0, 0.0, -1.0))), Direction(Godot.RotateVector(FVector(0.0, 1.0, 0.0)))).Rotator();
	}

	/** Cor da Godot (sRGB, como nos arquivos de imagem) para a cor linear dos materiais e luzes da Unreal. */
	inline FLinearColor Color(const FLinearColor& Srgb)
	{
		const auto ToLinear = [](float C) { return C <= 0.04045f ? C / 12.92f : FMath::Pow((C + 0.055f) / 1.055f, 2.4f); };
		return FLinearColor(ToLinear(Srgb.R), ToLinear(Srgb.G), ToLinear(Srgb.B), Srgb.A);
	}

	/** Lua e contraluz, em lux: a Godot já conta com a divisão por pi que a Unreal faz no material. */
	inline double Lux(double Energy) { return UE_DOUBLE_PI * Energy; }

	/**
	 * Luminárias, em candelas. Na Godot a luz cai com d^-Decay e na Unreal sempre com d^-2: as duas só coincidem a uma distância,
	 * `Reference`, em metros. É a do chão ou da parede que a luz existe para iluminar (`Dados/iluminacao.json`).
	 */
	inline double Candelas(double Energy, double Decay, double Reference) { return Lux(Energy) * FMath::Pow(Reference, 2.0 - Decay); }

	/**
	 * Ângulo em que o miolo do foco começa a escurecer. A borda da Godot é 1 - x^Falloff e a da Unreal, um quadrado;
	 * este miolo deixa passar a mesma quantidade de luz. Ângulos em graus, a partir do eixo.
	 */
	inline double SpotInnerAngle(double OuterAngle, double Falloff)
	{
		const double Inner = FMath::Max(0.0, ((1.0 - 1.0 / (1.0 + Falloff)) - 1.0 / 3.0) * 1.5);
		return FMath::RadiansToDegrees(FMath::Acos(1.0 - Inner * (1.0 - FMath::Cos(FMath::DegreesToRadians(OuterAngle)))));
	}

	/** Guinada do personagem: na Godot a frente é (-sen, 0, -cos). */
	inline double Yaw(double GodotRadians)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(-FMath::Cos(GodotRadians), -FMath::Sin(GodotRadians)));
	}
}
