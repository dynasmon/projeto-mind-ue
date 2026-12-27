#pragma once

#include "GameFramework/PlayerController.h"
#include "MindPlayerController.generated.h"

class AMindHero;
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

	AMindHero* GetHero() const;

	/** Desenha o contador de quadros e o painel de controles. */
	bool bShowFps = true;
	bool bShowHelp = true;
	bool bShowHud = true;

private:
	bool IsHeld(const UInputAction* Action) const;
	void Look(AMindHero& Hero, double Real);
	void Move(AMindHero& Hero);
	void TogglePause();
	/** Perder o foco pausa a partida: o mouse não fica preso e ninguém apanha sem ver. */
	void HandleFocus(bool bActive);
	void ToggleHelp() { bShowHelp = !bShowHelp; }
	/** Entra na escolha do portão, ou sai dela. */
	void ToggleGates();
	void ToggleLightImage();

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> Actions;
};
