#pragma once

#include "Fx/MindFx.h"

/** As peças que mostram uma coisa das regras, enquanto ela existir. */
struct FMindShown
{
	TArray<FMindFxHandle, TInlineAllocator<5>> Pieces;
	double Clock = 0.0;
	bool bSeen = false;
};

/** Acompanha uma lista das regras, sem que elas saibam: quem entra na lista ganha peças, quem sai as perde. */
class FMindShownList
{
public:
	/** `Make(Item, Shown)` põe as peças de quem chegou e `Move(Item, Shown)` as leva ao lugar a cada quadro. Os itens têm um `Id` que não se repete. `Fade`: segundos até as peças sumirem. */
	template <typename TItem>
	void Sync(UMindFx& Fx, const TArray<TItem>& Items, TFunctionRef<void(const TItem&, FMindShown&)> Make, TFunctionRef<void(const TItem&, FMindShown&)> Move, double Fade = 0.0)
	{
		for (auto& [Id, Entry] : Shown)
		{
			Entry.bSeen = false;
		}
		for (const TItem& Item : Items)
		{
			FMindShown* Entry = Shown.Find(Item.Id);
			if (!Entry)
			{
				Entry = &Shown.Add(Item.Id);
				Make(Item, *Entry);
			}
			Entry->bSeen = true;
			Move(Item, *Entry);
		}
		for (auto It = Shown.CreateIterator(); It; ++It)
		{
			if (!It.Value().bSeen)
			{
				Release(Fx, It.Value(), Fade);
				It.RemoveCurrent();
			}
		}
	}

	void Clear(UMindFx& Fx, double Fade = 0.0)
	{
		for (auto& [Id, Entry] : Shown)
		{
			Release(Fx, Entry, Fade);
		}
		Shown.Reset();
	}

private:
	static void Release(UMindFx& Fx, FMindShown& Entry, double Fade)
	{
		for (FMindFxHandle& Piece : Entry.Pieces)
		{
			Fx.Release(Piece, Fade);
		}
	}

	TMap<int32, FMindShown> Shown;
};
