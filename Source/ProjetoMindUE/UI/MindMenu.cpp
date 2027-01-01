#include "UI/MindMenu.h"

#include "Algo/Count.h"

namespace
{
	/** Os que mudam de valor para os lados, sem fechar a tela. */
	bool Turns(EMindChoice Choice) { return Choice == EMindChoice::Class || Choice == EMindChoice::Weapon; }

	/** Quanto cada passo da roda sobe os créditos. */
	constexpr double WheelRoll = 120.0;

	/** Uma opção embaixo da outra. */
	TArray<FMindMenuItem> Column(std::initializer_list<FMindMenuItem> Items)
	{
		TArray<FMindMenuItem> Out(Items);
		for (int32 I = 0; I < Out.Num(); ++I)
		{
			Out[I].Line = I;
		}
		return Out;
	}
}

// --- abrir e fechar -----------------------------------------------------------------------------

void FMindMenu::Open(EMindMenu Kind, bool bFight)
{
	Close();
	Now.Kind = Kind;
	const FMindMenuItem Gates = { EMindChoice::Gates, TEXT("Mudar de portão") };
	const FMindMenuItem Options = { EMindChoice::Options, TEXT("Opções") };
	const FMindMenuItem Main = { EMindChoice::Main, TEXT("Menu principal") };
	const FMindMenuItem Quit = { EMindChoice::Quit, TEXT("Sair do jogo") };
	switch (Kind)
	{
	case EMindMenu::Main:
		Now.Items = Column({ { EMindChoice::Gates, TEXT("Jogar") }, { EMindChoice::Practice, TEXT("Treino") }, Options, { EMindChoice::Credits, TEXT("Créditos") }, { EMindChoice::Quit, TEXT("Sair") } });
		break;
	case EMindMenu::Result:
		Now.Items = Column({ { EMindChoice::Again, TEXT("Lutar de novo") }, Gates, Main });
		break;
	default:
		Now.Items = Column({ { EMindChoice::Resume, TEXT("Continuar") }, Options, { EMindChoice::Again, bFight ? TEXT("Recomeçar") : TEXT("Reiniciar treino") }, Main, Quit });
		break;
	}
}

void FMindMenu::Push(EMindMenu Kind)
{
	if (IsOpen())
	{
		Under.Add(MoveTemp(Now));
	}
	Now = {};
	Now.Kind = Kind;
	bDragging = bListening = false;
}

void FMindMenu::OpenGates(int32 Level)
{
	Push(EMindMenu::Gates);
	for (int32 I = 0; I < GateCount; ++I)
	{
		Now.Items.Add({ EMindChoice::Fight, FString(), I });
	}
	Now.Items.Add({ EMindChoice::Class, TEXT("Classe"), 0, 1 });
	Now.Items.Add({ EMindChoice::Weapon, TEXT("Arma"), 0, 2 });
	Now.Items.Add({ EMindChoice::Back, TEXT("Voltar"), 0, 3 });
	Gate = FMath::Clamp(Level, 0, GateCount - 1);
	Mark(Gate, true);
}

void FMindMenu::OpenTabs(EMindMenu Kind, TArray<FString> Tabs, FFill Fill)
{
	Push(Kind);
	Now.Tabs = MoveTemp(Tabs);
	Now.TabAreas.Init(FBox2D(ForceInit), Now.Tabs.Num());
	Now.Fill = MoveTemp(Fill);
	Now.Items = Now.Fill(0);
	MarkFirst();
}

void FMindMenu::Refill()
{
	if (Now.Fill)
	{
		const int32 Kept = Now.Marked;
		TArray<FMindMenuItem> Before = MoveTemp(Now.Items);
		Now.Items = Now.Fill(Now.Tab);
		for (int32 I = 0; I < FMath::Min(Before.Num(), Now.Items.Num()); ++I)
		{
			Now.Items[I].Area = Before[I].Area;
		}
		Now.Last.Reset();
		Mark(FMath::Clamp(Kept, 0, Now.Items.Num() - 1), true);
	}
}

void FMindMenu::Close()
{
	Now = {};
	Under.Reset();
	bDragging = bListening = false;
}

// --- marcar -------------------------------------------------------------------------------------

void FMindMenu::Mark(int32 Index, bool bQuiet)
{
	const bool bNew = Index != Now.Marked;
	Now.Marked = Index;
	Now.Last.Add(Now.Items[Index].Line, Index);
	Gate = Now.Kind == EMindMenu::Gates && Index < GateCount ? Index : Gate;
	if (bNew && !bQuiet)
	{
		OnSound(TEXT("ui_move"));
	}
}

void FMindMenu::MarkFirst()
{
	Now.Last.Reset();
	Mark(FMath::Max(0, Now.Items.IndexOfByPredicate([](const FMindMenuItem& Item) { return Item.bFirst; })), true);
}

int32 FMindMenu::FindLine(int32 Line) const
{
	return Now.Items.IndexOfByPredicate([&](const FMindMenuItem& Item) { return Item.Line == Line; });
}

void FMindMenu::Move(int32 X, int32 Y)
{
	if (bListening || Now.Items.IsEmpty())
	{
		return;
	}
	const int32 Line = GetMarked().Line;
	if (Y != 0)
	{
		const int32 Lines = Now.Items.Last().Line + 1;
		const int32 Next = (Line + Y + Lines) % Lines;
		const int32* Before = Now.Last.Find(Next);
		Mark(Before ? *Before : FindLine(Next));
		return;
	}
	if (X == 0)
	{
		return;
	}
	if (GetMarked().Row)
	{
		if (GetMarked().Row->Kind != EMindSettingKind::Bind)
		{
			Nudge(X);
		}
	}
	else if (Turns(GetMarked().Choice))
	{
		OnChosen(GetMarked().Choice, X);
	}
	else
	{
		const int32 First = FindLine(Line);
		const int32 Count = Algo::CountIf(Now.Items, [&](const FMindMenuItem& Item) { return Item.Line == Line; });
		Mark(First + (Now.Marked - First + X + Count) % Count);
	}
}

void FMindMenu::Turn(int32 Way)
{
	if (!Now.Tabs.IsEmpty() && !bListening)
	{
		PickTab((Now.Tab + Way + Now.Tabs.Num()) % Now.Tabs.Num());
	}
}

void FMindMenu::Scroll(int32 Way)
{
	if (Now.Kind == EMindMenu::Credits)
	{
		Roll(Way * WheelRoll);
	}
	else
	{
		Move(0, Way);
	}
}

void FMindMenu::PickTab(int32 Index)
{
	if (Index != Now.Tab)
	{
		Now.Tab = Index;
		Now.Items = Now.Fill(Index);
		MarkFirst();
		OnSound(TEXT("ui_move"));
	}
}

// --- escolher -----------------------------------------------------------------------------------

void FMindMenu::Choose(EMindChoice Choice, int32 Value, FName Sound)
{
	OnSound(Sound);
	OnChosen(Choice, Value);
}

void FMindMenu::Nudge(int32 Way)
{
	const TSharedPtr<FMindRow> Row = GetMarked().Row;
	if (Row->Nudge(Way))
	{
		Choose(EMindChoice::Row, 0, Row->Kind == EMindSettingKind::Slider ? TEXT("ui_move") : TEXT("ui_accept"));
	}
}

void FMindMenu::Accept()
{
	if (bListening || Now.Items.IsEmpty())
	{
		return;
	}
	const FMindMenuItem Item = GetMarked();
	if (Item.Row)
	{
		if (Item.Row->Kind == EMindSettingKind::Bind)
		{
			Listen(true);
		}
		else if (Item.Row->Kind != EMindSettingKind::Slider)
		{
			Nudge(1);
		}
		return;
	}
	switch (Item.Choice)
	{
	case EMindChoice::Class:
	case EMindChoice::Weapon:
		OnChosen(Item.Choice, 1);
		break;
	case EMindChoice::Back:
		Back();
		break;
	case EMindChoice::Equip:
	case EMindChoice::Become:
		// quem empunha a arma já faz o som dela
		OnChosen(Item.Choice, Item.Value);
		break;
	case EMindChoice::Holster:
		Choose(Item.Choice, Item.Value, TEXT("ui_equip"));
		break;
	default:
		Choose(Item.Choice, Item.Value, Item.Choice == EMindChoice::Fight || (Item.Choice == EMindChoice::Practice && Now.Kind == EMindMenu::Main) ? TEXT("ui_start") : TEXT("ui_accept"));
		break;
	}
}

void FMindMenu::Back()
{
	if (bListening)
	{
		Hear(EKeys::Escape);
	}
	else if (IsOver())
	{
		Now = Under.Pop();
		bDragging = false;
		Choose(EMindChoice::Back, 0, TEXT("ui_back"));
	}
	else if (Now.Kind == EMindMenu::Pause || Now.Kind == EMindMenu::Arsenal || Now.Kind == EMindMenu::Gates)
	{
		Choose(EMindChoice::Resume, 0, TEXT("ui_back"));
	}
}

// --- remapear -----------------------------------------------------------------------------------

void FMindMenu::Listen(bool bOn)
{
	bListening = bOn;
	OnSound(bOn ? TEXT("ui_accept") : TEXT("ui_back"));
}

void FMindMenu::Hear(const FKey& Key)
{
	if (!bListening)
	{
		return;
	}
	if (Key == EKeys::Escape)
	{
		Listen(false);
		return;
	}
	bListening = false;
	GetMarked().Row->Bind(Key);
	Choose(EMindChoice::Row, 0, TEXT("ui_equip"));
}

// --- mouse --------------------------------------------------------------------------------------

int32 FMindMenu::Find(const FVector2D& At) const
{
	return Now.Items.IndexOfByPredicate([&](const FMindMenuItem& Item) { return Item.Area.bIsValid && Item.Area.IsInside(At); });
}

void FMindMenu::Point(const FVector2D& At)
{
	if (const int32 Index = Find(At); Index != INDEX_NONE && !bListening && !bDragging)
	{
		Mark(Index);
	}
}

void FMindMenu::Slide(const FVector2D& At)
{
	const FMindMenuItem& Item = GetMarked();
	const double Share = (At.X - (Item.Area.Max.X - FMindRow::Track - FMindRow::TrackEnd)) / FMindRow::Track;
	if (Item.Row->Place(FMath::Lerp(Item.Row->Least, Item.Row->Most, FMath::Clamp(Share, 0.0, 1.0))))
	{
		OnChosen(EMindChoice::Row, 0);
	}
}

void FMindMenu::Drag(const FVector2D& At)
{
	if (bDragging)
	{
		Slide(At);
	}
}

bool FMindMenu::Click(const FVector2D& At)
{
	if (bListening)
	{
		return true;
	}
	if (const int32 Tab = Now.TabAreas.IndexOfByPredicate([&](const FBox2D& Area) { return Area.bIsValid && Area.IsInside(At); }); Tab != INDEX_NONE)
	{
		PickTab(Tab);
		return true;
	}
	const int32 Index = Find(At);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Mark(Index);
	const FMindMenuItem& Item = Now.Items[Index];
	if (Item.Row && Item.Row->Kind == EMindSettingKind::Slider)
	{
		bDragging = true;
		Slide(At);
	}
	else if (Item.Row && Item.Row->Kind == EMindSettingKind::Choice)
	{
		// na metade esquerda da lista, volta um
		const double FromEnd = Item.Area.Max.X - At.X;
		Nudge(FromEnd > FMindRow::Track * 0.5 + 22.0 && FromEnd < FMindRow::Track + 40.0 ? -1 : 1);
	}
	else if (Turns(Item.Choice))
	{
		OnChosen(Item.Choice, At.X < Item.Area.GetCenter().X ? -1 : 1);
	}
	else
	{
		Accept();
	}
	return true;
}
