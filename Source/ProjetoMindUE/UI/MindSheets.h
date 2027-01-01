#pragma once

#include "UI/MindMenu.h"

struct FMindCreditLine;

/** O que cada tela de abas oferece: as opções do jogo (scripts/ui/options_menu.gd) e os créditos. O arsenal está em UI/MindArsenal.h. */
namespace MindSheets
{
	TArray<FString> GetOptionTabs();
	/** Vídeo, som, controles ou jogo. Cada linha lê e escreve direto em MindOptions. */
	TArray<FMindMenuItem> MakeOptions(int32 Tab);

	/** A tela de créditos só tem a saída. */
	TArray<FMindMenuItem> MakeCredits();
	/** O texto do original, com o que mudou nesta versão. */
	TArray<FMindCreditLine> GetCredits();

	/** "85%" */
	FString Percent(double Value);
}
