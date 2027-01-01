#pragma once

#include "CoreMinimal.h"
#include "UI/MindRow.h"

/** Telas que param a luta, e a primeira do jogo. */
enum class EMindMenu : uint8 { None, Main, Pause, Gates, Result, Options, Credits, Arsenal };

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
	/** Fecha a tela de cima. */
	Back,
	Options,
	Credits,
	/** Volta à primeira tela. */
	Main,
	/** Todas as opções voltam ao padrão. */
	Restore,
	/** No arsenal: assume esta classe, empunha esta arma, põe ou tira os coldres. */
	Become,
	Equip,
	Holster,
	/** Uma linha de valor: muda sozinha, e quem ouve só fica sabendo. */
	Row
};

struct FMindMenuItem
{
	EMindChoice Choice;
	FString Label;
	/** A dificuldade do portão, ou qual classe ou arma. */
	int32 Value = 0;
	/** As que estão lado a lado têm a mesma linha. */
	int32 Line = 0;
	TSharedPtr<FMindRow> Row;
	/** A marca começa nela ao abrir a aba. */
	bool bFirst = false;
	/** Onde está na tela, para o mouse. Quem desenha escreve. */
	FBox2D Area = FBox2D(ForceInit);
};

/**
 * O que está marcado em cada tela, para onde as setas levam e o que foi escolhido. Não desenha nem conhece o jogo.
 * Portões, opções, créditos e arsenal se abrem por cima da tela que houver: voltar a devolve como estava.
 */
class FMindMenu
{
public:
	using FFill = TFunction<TArray<FMindMenuItem>(int32 /*aba*/)>;

	static constexpr int32 GateCount = 4;
	/** Abaixo dos portões, uma linha para cada. */
	static constexpr int32 ClassRow = GateCount;
	static constexpr int32 WeaponRow = GateCount + 1;
	static constexpr int32 BackRow = GateCount + 2;

	/** A primeira tela, a pausa ou o resultado, sem nada embaixo. `bFight`: a pausa de uma luta tem outras opções que a do treino. */
	void Open(EMindMenu Kind, bool bFight = true);
	/** Por cima da que está aberta, ou sozinha. */
	void OpenGates(int32 Level);
	/** O mesmo, para uma tela com abas: `Fill` monta as opções de cada uma. */
	void OpenTabs(EMindMenu Kind, TArray<FString> Tabs, FFill Fill);
	/** Monta de novo a aba aberta, com a mesma opção marcada. */
	void Refill();
	void Close();

	bool IsOpen() const { return Now.Kind != EMindMenu::None; }
	EMindMenu GetKind() const { return Now.Kind; }
	/** Há outra tela embaixo desta. */
	bool IsOver() const { return !Under.IsEmpty(); }
	TArray<FMindMenuItem>& GetItems() { return Now.Items; }
	const TArray<FMindMenuItem>& GetItems() const { return Now.Items; }
	const FMindMenuItem& GetMarked() const { return Now.Items[Now.Marked]; }
	int32 GetMarkedIndex() const { return Now.Marked; }
	/** O último portão marcado: a descrição dele continua na tela enquanto se escolhem a classe e a arma. */
	int32 GetGate() const { return Gate; }
	const TArray<FString>& GetTabs() const { return Now.Tabs; }
	int32 GetTab() const { return Now.Tab; }
	/** Onde cada aba está na tela. Quem desenha escreve. */
	TArray<FBox2D>& GetTabAreas() { return Now.TabAreas; }

	/** Setas: 1 é para a direita e para baixo. */
	void Move(int32 X, int32 Y);
	/** A aba seguinte ou a anterior. */
	void Turn(int32 Way);
	/** A roda do mouse: 1 é para baixo. */
	void Scroll(int32 Way);
	void Accept();
	void Back();
	/** O mouse andou até aqui, nas medidas da interface. */
	void Point(const FVector2D& At);
	/** Falso se não pegou em nada. */
	bool Click(const FVector2D& At);
	/** O botão do mouse continua preso, e depois solta. */
	void Drag(const FVector2D& At);
	void Drop() { bDragging = false; }
	bool IsDragging() const { return bDragging; }
	/** A opção marcada é um controle deslizante: segurar a seta o leva depressa. */
	bool IsSliding() const { return Now.Items.IsValidIndex(Now.Marked) && GetMarked().Row && GetMarked().Row->Kind == EMindSettingKind::Slider; }

	/** O texto corrido dos créditos: quanto já subiu, nas medidas da interface. Quem desenha sabe até onde ele vai. */
	double GetRolled() const { return Now.Rolled; }
	void Roll(double By) { Now.Rolled = FMath::Max(0.0, Now.Rolled + By); }

	/** Uma linha de tecla espera a próxima. */
	bool IsListening() const { return bListening; }
	void Hear(const FKey& Key);

	TFunction<void(EMindChoice, int32 /*dificuldade, lado ou qual*/)> OnChosen;
	TFunction<void(FName)> OnSound;

private:
	struct FSheet
	{
		EMindMenu Kind = EMindMenu::None;
		TArray<FMindMenuItem> Items;
		int32 Marked = 0;
		/** A última marcada em cada linha: é para ela que se volta. */
		TMap<int32, int32> Last;
		TArray<FString> Tabs;
		TArray<FBox2D> TabAreas;
		int32 Tab = 0;
		FFill Fill;
		double Rolled = 0.0;
	};

	/** Guarda a tela aberta embaixo de uma nova. */
	void Push(EMindMenu Kind);
	void Mark(int32 Index, bool bQuiet = false);
	/** Por onde a marca começa. */
	void MarkFirst();
	void PickTab(int32 Index);
	void Choose(EMindChoice Choice, int32 Value, FName Sound);
	void Nudge(int32 Way);
	void Slide(const FVector2D& At);
	void Listen(bool bOn);
	int32 Find(const FVector2D& At) const;
	int32 FindLine(int32 Line) const;

	FSheet Now;
	TArray<FSheet> Under;
	int32 Gate = 0;
	bool bDragging = false;
	bool bListening = false;
};
