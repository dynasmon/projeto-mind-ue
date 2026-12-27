#pragma once

#include "GameFramework/Actor.h"
#include "MindRain.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTexture2D;

/**
 * A chuva e os respingos da praça: duas malhas de quadrados soltos, que o material leva ao lugar a cada quadro (Shaders/MindRain.ush).
 * Posta no nível por Scripts/montar_praca.py, que também grava o mapa de alturas.
 */
UCLASS()
class PROJETOMINDUE_API AMindRain : public AActor
{
	GENERATED_BODY()

public:
	AMindRain();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** O que está mais alto em cada ponto da praça, em cm: a chuva para ali e os respingos nascem ali. */
	UPROPERTY(EditAnywhere, Category = "Mind")
	TObjectPtr<UTexture2D> Heights;

	/** Lado do mapa de alturas, em metros. */
	UPROPERTY(EditAnywhere, Category = "Mind")
	float SideM = 64.0f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> Streaks;
	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> Splashes;
};
