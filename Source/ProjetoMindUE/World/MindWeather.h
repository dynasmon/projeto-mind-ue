#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "MindWeather.generated.h"

class ULightComponent;
class UMaterialInstanceDynamic;
class UMaterialParameterCollectionInstance;
class USkyLightComponent;

/**
 * O tempo na praça (scripts/world/world.gd): vento, chuva, relâmpagos, nuvens, tochas e a água do chão. Quem precisa saber do tempo
 * pergunta aqui; quem mexe na água avisa aqui. Os materiais leem tudo de MPC_World.
 */
UCLASS()
class PROJETOMINDUE_API UMindWeather : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Vento num ponto, em cm/s: uma brisa constante com rajadas que atravessam a praça. */
	static FVector GetWind(const UWorld* World, const FVector& At);

	/** Onda na água do chão: passo, pouso ou golpe. `Strength` de 0 a 1. */
	void Ripple(const FVector& At, double Strength);
	/** Uma parte do herói em que a chuva bate, de 0 a 3. */
	void Wet(int32 Part, const FVector& Center, double Radius);
	/** Um relâmpago agora. */
	void Strike();
	/** Clarão do relâmpago, de 0 a 1. */
	double GetFlash() const { return Bolt; }

	/** Procura no nível a lua, a luz do céu e as tochas. É feito uma vez, quando a partida começa. */
	void FindLights();

	/** Desligado, não há relâmpagos sorteados: fotos e medições saem sempre iguais. */
	bool bStorm = true;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnStruck, double /*segundos até o trovão*/);
	FOnStruck OnStruck;

	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
	/** Uma luz do nível e a força que ela tem sem relâmpago nem vento. */
	struct FLamp
	{
		TWeakObjectPtr<ULightComponent> Light;
		double Intensity = 0.0;
	};

	void MoveRain(double Delta);
	void Flicker();
	/** Sem a neblina que recebe luz, nas duas qualidades mais baixas, os postes ganham o feixe falso do original. */
	void ShowBeams();
	/** O relâmpago clareia a praça e a Missa do Eclipse a apaga. */
	void ShowSky();
	void Send(FName Name, double Value);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollectionInstance> Shared;

	UPROPERTY(Transient)
	TObjectPtr<USkyLightComponent> Sky;

	/** O que se vê do céu, com a força que ele tem numa noite normal. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Dome;
	float DomeForce = 1.0f;

	FLamp Moon;
	TArray<FLamp> Flames;
	TArray<TWeakObjectPtr<AActor>> Beams;
	bool bBeams = false;
	/** Caminho que a chuva já fez, em cm. */
	FVector Drift = FVector::ZeroVector;
	double Bolt = 0.0;
	/** Quanto o céu já se apagou (UMindStage::Dusk). */
	double Dusk = 0.0;
	double NextBolt = 9.0;
	int32 NextRipple = 0;
};
