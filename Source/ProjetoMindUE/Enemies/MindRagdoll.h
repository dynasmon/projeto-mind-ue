#pragma once

#include "CoreMinimal.h"

class USkeletalMeshComponent;

/**
 * O corpo de quem morreu, entregue à física: cai para o lado do golpe, bate em paredes e se acomoda em degraus. As juntas ainda puxam para o
 * clipe da queda, cada vez menos, até só restar o peso. É aparência: as regras continuam na cápsula, e nada daqui volta para elas.
 * As partes e os limites das juntas estão em Scripts/mind_corpos.py.
 */
class PROJETOMINDUE_API FMindRagdoll
{
public:
	/** Peso do corpo solto, em cm/s²: ele cai no ritmo do jogo, mais depressa que no mundo. */
	static constexpr double Weight = 1900.0;

	/** Uma vez, com a malha já escolhida: as partes ficam prontas e desligadas, para a morte não criar nada. */
	void Setup(USkeletalMeshComponent& InBody);

	/**
	 * Solta o corpo na pose em que está. `Velocity` é a dos pés; `Topple`, em rad/s, gira o corpo inteiro em volta deles e é o que o derruba.
	 * `bLimp`: já sem força, para quem morre deitado. Falso se a malha não tiver corpo físico.
	 */
	bool Release(const FVector& Velocity, const FVector& Topple, const FVector& Feet, bool bLimp);
	/** `Delta` em segundos do dono. */
	void Tick(double Delta);
	/** O tempo dos inimigos parou, e a física não sabe: o corpo fica no ar como está e depois segue com a mesma velocidade. */
	void Hold(bool bStill);
	/** Volta a ser só animação. */
	void Restore();

	bool IsLoose() const { return bLoose; }
	/** O chão que segura um corpo caído logo abaixo deste ponto: na escadaria são os degraus, não a rampa em que se anda. */
	static double FindFloor(const UWorld& World, const FVector& Below, double Otherwise);
	/** Onde o quadril está, no mundo. */
	FVector GetLocation() const;
	/** Uma vez por queda, quando o corpo bate no chão: a velocidade da batida, em cm/s. */
	TOptional<double> TakeLanding();

private:
	void SetGrip(double Share);

	/** Do mesmo dono, que vive mais que isto. */
	USkeletalMeshComponent* Body = nullptr;
	bool bLoose = false;
	bool bHeld = false;
	double Time = 0.0;
	/** Segundos já descontados da força das juntas. */
	double Head = 0.0;
	/** Maior velocidade de descida do quadril desde que se soltou. */
	double Fastest = 0.0;
	bool bLanded = false;
	bool bAnnounced = false;
	struct FMotion
	{
		FVector Linear;
		FVector Angular;
	};
	TArray<FMotion> Paused;
};
