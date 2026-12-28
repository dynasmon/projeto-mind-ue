#include "UI/MindMenu.h"

namespace
{
	/** Os que mudam de valor para os lados, sem fechar a tela. */
	bool Turns(EMindChoice Choice) { return Choice == EMindChoice::Class || Choice == EMindChoice::Weapon; }
}

void FMindMenu::Open(EMindMenu InKind, bool bFight)
{
	Kind = InKind;
	Under = EMindMenu::None;
	Marked = 0;
	const FMindMenuItem Gates = { EMindChoice::Gates, bFight ? TEXT("Mudar de portão") : TEXT("Escolher o portão") };
	const FMindMenuItem Practice = { EMindChoice::Practice, TEXT("Voltar ao treino") };
	if (Kind == EMindMenu::Result)
	{
		Items = { { EMindChoice::Again, TEXT("Lutar de novo") }, Gates, Practice };
		return;
	}
	Items = { { EMindChoice::Resume, TEXT("Continuar") }, { EMindChoice::Again, bFight ? TEXT("Recomeçar") : TEXT("Reiniciar treino") }, Gates };
	if (bFight)
	{
		Items.Add(Practice);
	}
	Items.Add({ EMindChoice::Quit, TEXT("Sair do jogo") });
}

void FMindMenu::OpenGates(int32 Level)
{
	Under = Kind;
	UnderItems = MoveTemp(Items);
	UnderMarked = Marked;
	Kind = EMindMenu::Gates;
	Items.Reset();
	for (int32 I = 0; I < GateCount; ++I)
	{
		Items.Add({ EMindChoice::Fight, FString(), I });
	}
	Items.Add({ EMindChoice::Class, TEXT("Classe") });
	Items.Add({ EMindChoice::Weapon, TEXT("Arma") });
	Items.Add({ EMindChoice::Back, TEXT("Voltar") });
	Marked = Gate = FMath::Clamp(Level, 0, GateCount - 1);
}

void FMindMenu::Close()
{
	Kind = Under = EMindMenu::None;
	Items.Reset();
	UnderItems.Reset();
	Marked = 0;
}

void FMindMenu::Mark(int32 Index)
{
	if (Index == Marked)
	{
		return;
	}
	Marked = Index;
	Gate = Kind == EMindMenu::Gates && Marked < GateCount ? Marked : Gate;
	OnSound(TEXT("ui_move"));
}

void FMindMenu::Move(int32 X, int32 Y)
{
	const int32 Count = Items.Num();
	if (Kind != EMindMenu::Gates)
	{
		Mark((Marked + Y + Count) % Count);
	}
	else if (Y != 0)
	{
		// a primeira linha são os portões
		constexpr int32 Rows = BackRow - GateCount + 2;
		const int32 Row = FMath::Max(0, Marked - GateCount + 1);
		const int32 Next = (Row + Y + Rows) % Rows;
		Mark(Next == 0 ? Gate : GateCount + Next - 1);
	}
	else if (X != 0 && Marked < GateCount)
	{
		Mark((Marked + X + GateCount) % GateCount);
	}
	else if (X != 0 && Turns(GetMarked().Choice))
	{
		OnChosen(GetMarked().Choice, X);
	}
}

void FMindMenu::Choose(EMindChoice Choice, int32 Value, FName Sound)
{
	OnSound(Sound);
	OnChosen(Choice, Value);
}

void FMindMenu::Accept()
{
	const FMindMenuItem Item = GetMarked();
	switch (Item.Choice)
	{
	case EMindChoice::Class:
	case EMindChoice::Weapon:
		OnChosen(Item.Choice, 1);
		break;
	case EMindChoice::Back:
		Back();
		break;
	default:
		Choose(Item.Choice, Item.Value, Item.Choice == EMindChoice::Fight ? TEXT("ui_start") : TEXT("ui_accept"));
		break;
	}
}

void FMindMenu::Back()
{
	if (Kind == EMindMenu::Pause || (Kind == EMindMenu::Gates && Under == EMindMenu::None))
	{
		Choose(EMindChoice::Resume, 0, TEXT("ui_back"));
	}
	else if (Kind == EMindMenu::Gates)
	{
		Kind = Under;
		Under = EMindMenu::None;
		Items = MoveTemp(UnderItems);
		Marked = UnderMarked;
		OnSound(TEXT("ui_back"));
	}
}

int32 FMindMenu::Find(const FVector2D& At) const
{
	return Items.IndexOfByPredicate([&](const FMindMenuItem& Item) { return Item.Area.bIsValid && Item.Area.IsInside(At); });
}

void FMindMenu::Point(const FVector2D& At)
{
	if (const int32 Index = Find(At); Index != INDEX_NONE)
	{
		Mark(Index);
	}
}

void FMindMenu::Click(const FVector2D& At)
{
	const int32 Index = Find(At);
	if (Index == INDEX_NONE)
	{
		return;
	}
	Mark(Index);
	if (Turns(Items[Index].Choice))
	{
		OnChosen(Items[Index].Choice, At.X < Items[Index].Area.GetCenter().X ? -1 : 1);
	}
	else
	{
		Accept();
	}
}
