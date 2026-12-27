#pragma once

#include "CoreMinimal.h"

/** Contas que o jogo inteiro repete. As respostas exponenciais dão o mesmo resultado em qualquer taxa de quadros. */
namespace MindMath
{
	/** Fração percorrida em `Delta` segundos por uma resposta exponencial de taxa `Rate`. */
	inline double Ease(double Rate, double Delta) { return 1.0 - FMath::Exp(-Rate * Delta); }

	template <typename T>
	T Approach(const T& From, const T& To, double Rate, double Delta) { return FMath::Lerp(From, To, Ease(Rate, Delta)); }

	/**
	 * O mesmo que `Approach` para um alvo que andou de `Before` até `Now` durante o quadro. A distância que falta
	 * em velocidade constante sai igual a 30 ou a 240 quadros por segundo.
	 */
	template <typename T>
	T Follow(const T& From, const T& Before, const T& Now, double Rate, double Delta)
	{
		if (Delta <= 0.0)
		{
			return From;
		}
		const T Lag = (Now - Before) / (Delta * Rate);
		return Now - Lag + (From - Before + Lag) * FMath::Exp(-Rate * Delta);
	}

	/** Anda até `To` no máximo `Step`. */
	inline double MoveToward(double From, double To, double Step) { return From + FMath::Clamp(To - From, -Step, Step); }

	inline double SmoothStep(double A, double B, double X)
	{
		const double K = FMath::Clamp((X - A) / (B - A), 0.0, 1.0);
		return K * K * (3.0 - 2.0 * K);
	}

	/**
	 * O original aplica cada resposta em passos de 1/60 s e já anda com a velocidade nova, o que encurta a arrancada.
	 * Esta é a taxa contínua que percorre a mesma distância, e que por isso serve a qualquer taxa de quadros.
	 */
	inline double ContinuousRate(double Rate) { return (FMath::Exp(Rate / 60.0) - 1.0) * 60.0; }

	/**
	 * Avança um lançamento vertical. O original sobe com a velocidade do começo de cada passo de 1/60 s;
	 * a parcela a mais leva à mesma altura em qualquer taxa de quadros.
	 */
	inline void Fly(double& Height, double& Speed, double Gravity, double Delta)
	{
		Height += (Speed + Gravity / 120.0) * Delta - 0.5 * Gravity * Delta * Delta;
		Speed -= Gravity * Delta;
	}

	/** Só a parte no plano do chão. */
	inline FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.0); }

	/** Guinada, em graus, de quem olha para `Direction`. */
	inline double YawOf(const FVector& Direction) { return FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)); }

	/** Menor giro até ficar de frente para `Yaw`, em graus. */
	inline double Turn(double FromYaw, double ToYaw) { return FMath::FindDeltaAngleDegrees(FromYaw, ToYaw); }

	/** Rotação mais curta que leva uma direção à outra. */
	inline FQuat Swing(const FVector& From, const FVector& To)
	{
		return From.IsNearlyZero(1e-4) || To.IsNearlyZero(1e-4) ? FQuat::Identity : FQuat::FindBetweenVectors(From, To);
	}
}
