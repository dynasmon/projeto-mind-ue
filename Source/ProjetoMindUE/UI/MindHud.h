#pragma once

#include "GameFramework/HUD.h"
#include "UI/MindMenu.h"
#include "UObject/StrongObjectPtr.h"
#include "MindHud.generated.h"

class AMindHero;
class AMindPlayerController;
class FMindDeck;
class FMindMenuView;
class FMindOverlay;
class FMindPainter;
class SMindScreen;
class UMaterialInstanceDynamic;
class UMindLoading;
enum class EMindScene : uint8;

/**
 * Dona da interface: decide que tela aparece e cumpre o que se escolhe nelas (scripts/ui/game_ui.gd).
 * Tudo é desenhado numa folha do Slate, na resolução da janela. As telas de menu, opções e lições são da Fase 7.
 */
UCLASS()
class PROJETOMINDUE_API AMindHud : public AHUD
{
	GENERATED_BODY()

public:
	AMindHud();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaTime) override;

	/** Esc ou START: para a luta, ou volta uma tela. */
	void PressPause();
	/** Abre a escolha do portão por cima do que houver. */
	void PressGates();
	/** Para a luta se nenhuma tela estiver aberta. */
	void Pause();

	const FMindMenu& GetMenu() const { return Menu; }

	bool bShowFps = true;
	bool bShowHelp = true;
	bool bShowPanels = true;

private:
	AMindHero* GetHero() const;
	AMindPlayerController& GetPlayer() const;
	bool IsReady() const;
	void HandleScene(EMindScene Scene);
	void Choose(EMindChoice Choice, int32 Value);
	/** Solta o mouse e, se pedido, para o mundo. */
	void Hold(bool bStopWorld);
	/** Fecha tudo e devolve a luta. */
	void Release();
	/** Escurece a tela, faz a troca e volta. */
	void Cover(TFunction<void()> Do);

	void AdvanceCurtain(double Real);
	void CountFrames(double Real);
	void Draw(FMindPainter& Painter);
	/** Por baixo da tela de carregamento, uma tela do jogo por quadro: letras, figuras, desfoque e materiais ficam prontos para a primeira vez. */
	void Rehearse(FMindPainter& Painter);
	void DrawLoading(FMindPainter& Painter, const UMindLoading& Loading) const;

	TSharedPtr<SMindScreen> Screen;
	TSharedPtr<FMindDeck> Deck;
	TSharedPtr<FMindOverlay> Overlay;
	TSharedPtr<FMindMenuView> View;
	FMindMenu Menu;
	TStrongObjectPtr<UMaterialInstanceDynamic> Rosace;

	/** O que a cortina faz quando a tela está toda preta, e há quanto tempo ela começou a fechar. */
	TFunction<void()> UnderCurtain;
	double CurtainAge = 0.0;
	double Curtain = 0.0;
	/** Segundos em que a tela aberta ainda não escuta: quem apertava botões na luta não confirma nada sem ver. */
	double Deaf = 0.0;

	int32 Rehearsed = 0;
	int32 Tip = 0;
	/** Quadros do último meio segundo, e o mais lento deles. */
	double FpsTime = 0.0;
	int32 FpsFrames = 0;
	double Fps = 60.0;
	double Slowest = 0.0;
	double SlowestShown = 0.0;
};
