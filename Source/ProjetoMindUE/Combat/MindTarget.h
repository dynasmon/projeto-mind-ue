#pragma once

#include "Components/ActorComponent.h"
#include "Data/MindTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "MindTarget.generated.h"

/** Um golpe do herói a caminho de um alvo. */
struct FMindBlow
{
	int32 Damage = 0;
	EMindHitKind Kind = EMindHitKind::Normal;
	/** Velocidade vertical dada ao alvo, em cm/s. */
	double Lift = 0.0;
	FVector Point = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;

	/** Golpe que derruba e lança. */
	bool IsStrong() const { return Kind == EMindHitKind::Heavy || Kind == EMindHitKind::Starter; }
	/** Tiro ou dano contínuo: quase não empurra. */
	bool IsLight() const { return Kind == EMindHitKind::Gun || Kind == EMindHitKind::Tick; }
};

/**
 * Tudo o que o herói pode acertar: bonecos de treino e inimigos (scripts/combat/target.gd).
 * As regras de combate só conhecem esta classe; quem a tem decide como reage a cada golpe.
 */
UCLASS()
class PROJETOMINDUE_API UMindTarget : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Medidas do corpo, em cm, a partir dos pés. */
	struct FShape
	{
		double Radius = 62.0;
		double Center = 120.0;
		double Top = 242.0;
		/** Da linha do centro à superfície do corpo. */
		double Skin = 24.0;
	};
	FShape Shape;

	int32 MaxHp = 250;
	int32 Hp = 250;
	bool bAlive = true;

	/** Altura acima do chão num lançamento, e a velocidade dela. A posição do ator fica sempre no chão. */
	double Height = 0.0;
	double LiftSpeed = 0.0;

	FVector GetFeet() const;
	FVector GetCenter() const { return GetFeet() + FVector(0.0, 0.0, Shape.Center + Height); }
	FVector GetTop() const { return GetFeet() + FVector(0.0, 0.0, Shape.Top + Height); }
	/** Ponto visível do impacto, na superfície voltada para quem bate. */
	FVector GetHitPoint(const FVector& From) const;
	/** Onde um tiro que passa perto toca o corpo. */
	FVector GetSurfacePoint(const FVector& Origin, const FVector& Direction) const;

	/** Desconta a vida e avisa o dono. Sem efeito em quem já caiu. */
	void Strike(const FMindBlow& Blow);
	void Restore();
	/** Arrasta o alvo para um ponto, enquanto for chamado. `Speed` em cm/s; os pesados sentem menos. */
	void Pull(const FVector& To, double Speed, double Delta);
	/** Prende o alvo no lugar por este tempo. */
	void Bind(double Seconds);

	/** Só um: o dono do corpo, que reage ao golpe. */
	DECLARE_DELEGATE_OneParam(FOnStruck, const FMindBlow&);
	FOnStruck OnStruck;
	DECLARE_DELEGATE_ThreeParams(FOnPulled, const FVector&, double, double);
	FOnPulled OnPulled;
	DECLARE_DELEGATE_OneParam(FOnBound, double);
	FOnBound OnBound;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnTarget, UMindTarget&);
	FOnTarget OnDied;
	FOnTarget OnRestored;

	/** Altura da origem do ator em relação aos pés. */
	double OriginHeight = 0.0;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};

/** Os alvos que existem no nível. */
UCLASS()
class PROJETOMINDUE_API UMindTargets : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Os que estão de pé. */
	static TArray<UMindTarget*, TInlineAllocator<16>> Alive(const UWorld& World);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMindTarget>> All;
};
