#pragma once

#include "CoreMinimal.h"

/** Mola amortecida, andada em passos curtos: dá o mesmo resultado em qualquer taxa de quadros. */
struct FMindSpring
{
	FVector At = FVector::ZeroVector;
	FVector Speed = FVector::ZeroVector;

	/** Rigidez em 1/s² e freio em 1/s. */
	void Advance(const FVector& Target, double Stiffness, double Damping, double Delta);
	void Stop() { At = Speed = FVector::ZeroVector; }
};

/**
 * Peso por cima de um clipe: enquanto o osso gira depressa ele vai um pouco além do que foi animado, e quando o clipe para o excesso
 * volta assentando. Um golpe ganha preparação e sobra sem mudar de tempo.
 */
class FMindCarry
{
public:
	/** `Now`: a rotação do osso no clipe. `Gain`: radianos a mais por rad/s de giro. Devolve o giro a mais, nos eixos da malha. */
	FQuat Follow(const FQuat& Now, double Gain, double Limit, double Delta);
	void Stop();

private:
	FMindSpring Spring;
	FQuat Before = FQuat::Identity;
	bool bAwake = false;
};

namespace MindWeight
{
	/**
	 * Quanto da preparação de um golpe já passou na animação, dado quanto passou no relógio: arranca devagar e chega ao impacto acelerando.
	 * Começa em 0 e termina em 1 junto com o relógio, então o golpe acerta na mesma hora de sempre.
	 */
	double Windup(double Elapsed);
}
