#pragma once

#include "Player/MindPads.h"

/** O cabo de um controle de mentira: numa ponta, quem ensaia ou testa; na outra, o jogo. */
struct FMindFakePadWire
{
	EMindPad Model = EMindPad::DualSense;
	/** O que o controle ainda vai dizer, por ordem. */
	TArray<TArray<uint8>> Incoming;
	/** O que o jogo mandou a ele. */
	TArray<TArray<uint8>> Sent;
	bool bAlive = true;
};

class FMindFakePad final : public IMindPadLink
{
public:
	explicit FMindFakePad(const TSharedRef<FMindFakePadWire>& InWire)
		: Wire(InWire)
	{
	}

	virtual EMindPad GetModel() const override { return Wire->Model; }
	virtual bool IsWireless() const override { return false; }
	virtual FString GetName() const override { return Wire->Model == EMindPad::DualSense ? TEXT("DualSense de mentira") : TEXT("DualShock 4 de mentira"); }
	virtual bool IsAlive() const override { return Wire->bAlive; }
	virtual void Send(TConstArrayView<uint8> Report) override { Wire->Sent.Emplace(Report); }
	virtual bool Receive(TArray<uint8>& Report) override
	{
		if (Wire->Incoming.IsEmpty())
		{
			return false;
		}
		Report = MoveTemp(Wire->Incoming[0]);
		Wire->Incoming.RemoveAt(0);
		return true;
	}

private:
	TSharedRef<FMindFakePadWire> Wire;
};
