#pragma once

#include "GameFramework/PlayerController.h"
#include "MindPlayerController.generated.h"

class AMindHero;
class AMindHud;
class FMindMenu;
class UInputAction;
struct FInputActionValue;

/** Leva teclado, mouse e controle aos pedidos do herói. Os mapeamentos vêm de `Dados/controles.json`. */
UCLASS()
class PROJETOMINDUE_API AMindPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMindPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual bool InputKey(const FInputKeyEventArgs& Event) override;

	AMindHero* GetHero() const;
	/** O último aparelho usado foi um controle: a interface mostra os botões dele. */
	bool IsPad() const { return bPad; }

	/** O mouse sai da câmera e passa a apontar as opções. */
	void SetMenuMode(bool bOn);
	/** Leva setas, controle e mouse às telas, inclusive com o mundo parado. */
	void Steer(FMindMenu& Menu, double Real);

private:
	bool IsHeld(const UInputAction* Action) const;
	void Look(AMindHero& Hero, double Real);
	void Move(AMindHero& Hero);
	/** Perder o foco pausa a partida: o mouse não fica preso e ninguém apanha sem ver. */
	void HandleFocus(bool bActive);
	AMindHud& Hud() const;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> Actions;

	bool bPad = false;
	/** A direção que as telas estão recebendo, e o tempo até ela se repetir. */
	FIntPoint MenuWay = FIntPoint::ZeroValue;
	double MenuRepeat = 0.0;
	/** Parado, o mouse não tira a marca de onde as setas a puseram. */
	FVector2D MouseAt = FVector2D::ZeroVector;
};
