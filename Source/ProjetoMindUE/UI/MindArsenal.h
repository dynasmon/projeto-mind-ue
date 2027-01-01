#pragma once

#include "UI/MindMenu.h"

class AMindHero;
class UMindWeaponData;

/** O que o arsenal diz da opção marcada. */
struct FMindArsenalNote
{
	FString Title;
	FString Text;
	/** Dano, alcance, velocidade e impacto, de 0 a 1. */
	TArray<double> Bars;
	/** De quem são as quatro habilidades embaixo. Nada nas pistolas. */
	const UMindWeaponData* Spells = nullptr;
};

/** As folhas do arsenal: o que há para escolher e o que se sabe de cada coisa (scripts/ui/inventory_menu.gd). */
namespace MindArsenal
{
	inline const TCHAR* const BarNames[] = { TEXT("Dano"), TEXT("Alcance"), TEXT("Velocidade"), TEXT("Impacto") };

	TArray<FString> GetTabs();
	/** Classe e armas, ou aparência. O `Value` de uma classe é o dela; o de uma arma, o lugar em `AMindHero::GetArsenal`. */
	TArray<FMindMenuItem> Make(AMindHero& Hero, int32 Tab);
	TArray<double> GetBars(const UMindWeaponData& Weapon);
	/** Nada para as opções que não são classe nem arma. */
	TOptional<FMindArsenalNote> Describe(const AMindHero& Hero, const FMindMenuItem& Item);

	/** Nome e ícone de uma das quatro habilidades: as do Guerreiro são sempre as mesmas, e as do Mago vêm do foco. */
	FString GetSkillName(const UMindWeaponData& Weapon, int32 Index);
	FName GetSkillIcon(const UMindWeaponData& Weapon, int32 Index);
}
