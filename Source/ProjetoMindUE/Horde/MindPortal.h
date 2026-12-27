#pragma once

#include "GameFramework/Actor.h"
#include "MindPortal.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Portão de onde saem as hordas: um arco de pedra negra que brota do chão e se rasga num vórtice (scripts/horde/portal.gd).
 * A cor diz a classificação do portão. A frente é +X.
 */
UCLASS()
class PROJETOMINDUE_API AMindPortal : public AActor
{
	GENERATED_BODY()

public:
	AMindPortal();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	void SetColor(const FLinearColor& InColor);
	void Open();
	/** `bNow`: some sem afundar, para recomeçar a partida. */
	void Close(bool bNow = false);
	/** Alguém deste tamanho atravessou: o vórtice pulsa. */
	void Cross(double Tall);
	/** Aberto de uma vez noutro lugar, para a tela de carregamento. */
	void Preview(const FTransform& At);

	bool IsOpen() const { return bWanted; }
	/** Aberto até o fim: já dá passagem. */
	bool IsReady() const { return bWanted && Share >= 1.0; }
	const FLinearColor& GetColor() const { return Color; }

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPortal, AMindPortal&);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCrossed, AMindPortal&, double /*altura de quem passou*/);
	FOnPortal OnOpened;
	FOnPortal OnClosed;
	FOnCrossed OnCrossed;

private:
	/** Põe o arco, o vórtice e a luz no ponto em que a abertura está. */
	void Place();

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> Arch;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UStaticMeshComponent> Void;

	UPROPERTY(VisibleAnywhere, Category = "Mind")
	TObjectPtr<UPointLightComponent> Lamp;

	FLinearColor Color = FLinearColor::White;
	/** 0 enterrado, 1 aberto. */
	double Share = 0.0;
	bool bWanted = false;
	double Surge = 0.0;
};
