#pragma once

#include "CoreMinimal.h"

/** Telas que param a luta. */
enum class EMindMenu : uint8 { None, Pause, Gates, Result };

enum class EMindChoice : uint8
{
	Resume,
	/** O mesmo portão, ou o treino, do começo. */
	Again,
	/** Abre a escolha do portão. */
	Gates,
	Practice,
	Quit,
	/** Luta neste portão. */
	Fight,
	/** Trocam a classe e a arma para o lado pedido. */
	Class,
	Weapon,
	Back
};

struct FMindMenuItem
{
	EMindChoice Choice;
	FString Label;
	/** A dificuldade do portão. */
	int32 Value = 0;
	/** Onde está na tela, para o mouse. Quem desenha escreve. */
	FBox2D Area = FBox2D(ForceInit);
};

/**
 * O que está marcado em cada tela, para onde as setas levam e o que foi escolhido. Não desenha nem conhece o jogo.
 * A escolha do portão se abre por cima da pausa ou do resultado: voltar devolve a tela de baixo como estava.
 */
class FMindMenu
{
public:
	static constexpr int32 GateCount = 4;
	/** Abaixo dos portões, uma linha para cada. */
	static constexpr int32 ClassRow = GateCount;
	static constexpr int32 WeaponRow = GateCount + 1;
	static constexpr int32 BackRow = GateCount + 2;

	/** `bFight`: a pausa de uma luta tem outras opções que a do treino. */
	void Open(EMindMenu Kind, bool bFight = true);
	/** Por cima da que está aberta, ou sozinha. */
	void OpenGates(int32 Level);
	void Close();

	bool IsOpen() const { return Kind != EMindMenu::None; }
	EMindMenu GetKind() const { return Kind; }
	const FMindMenuItem& GetMarked() const { return Items[Marked]; }
	int32 GetMarkedIndex() const { return Marked; }
	/** O último portão marcado: a descrição dele continua na tela enquanto se escolhem a classe e a arma. */
	int32 GetGate() const { return Gate; }

	/** Setas: 1 é para a direita e para baixo. */
	void Move(int32 X, int32 Y);
	void Accept();
	void Back();
	/** O mouse andou até aqui, nas medidas da interface. */
	void Point(const FVector2D& At);
	void Click(const FVector2D& At);

	TArray<FMindMenuItem> Items;
	TFunction<void(EMindChoice, int32 /*dificuldade ou lado*/)> OnChosen;
	TFunction<void(FName)> OnSound;

private:
	void Mark(int32 Index);
	void Choose(EMindChoice Choice, int32 Value, FName Sound);
	int32 Find(const FVector2D& At) const;

	EMindMenu Kind = EMindMenu::None;
	int32 Marked = 0;
	int32 Gate = 0;
	/** A tela que ficou embaixo da escolha do portão. */
	EMindMenu Under = EMindMenu::None;
	TArray<FMindMenuItem> UnderItems;
	int32 UnderMarked = 0;
};
