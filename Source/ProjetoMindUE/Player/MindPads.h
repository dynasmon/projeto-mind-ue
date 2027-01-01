#pragma once

#include "CoreMinimal.h"
#include "IInputDevice.h"

/** Controles que o jogo lê por conta própria. */
enum class EMindPad : uint8 { None, DualShock4, DualSense };

/** O que o controle diz num instante. */
struct FMindPadState
{
	/** Na ordem de `MindPads::GetAxes`: direcionais de -1 a 1, com o Y para cima, e gatilhos de 0 a 1. */
	TStaticArray<float, 6> Axes = TStaticArray<float, 6>(InPlace, 0.0f);
	/** Um bit por tecla, na ordem de `MindPads::GetButtons`. */
	uint32 Buttons = 0;
};

/**
 * Controles de PlayStation. A Unreal só lê de fábrica os do padrão Xbox, e o original aceitava os dois. Aqui eles são lidos direto do
 * Windows, por cabo ou Bluetooth, e chegam ao jogo com as teclas de um controle comum.
 */
namespace MindPads
{
	TConstArrayView<FName> GetButtons();
	TConstArrayView<FName> GetAxes();

	/** O modelo, pelos números de fabricante e de produto do USB. */
	PROJETOMINDUE_API EMindPad Identify(uint16 Vendor, uint16 Product);
	/** O modelo deste aparelho da Unreal. `None` para teclado, mouse e controles do padrão Xbox. */
	PROJETOMINDUE_API EMindPad Identify(FInputDeviceId Device);
	/** Traduz uma mensagem do controle. Falso se ela não é das que trazem os botões. */
	PROJETOMINDUE_API bool Read(EMindPad Model, bool bWireless, TConstArrayView<uint8> Report, FMindPadState& Out);
	/** A mensagem que faz o controle tremer. Os motores vão de 0 a 1: o forte é o grave, o fraco o agudo. */
	PROJETOMINDUE_API TArray<uint8> Shake(EMindPad Model, bool bWireless, double Strong, double Weak);

	/** Passam a oferecer os controles à Unreal, e deixam de oferecer. */
	void Register();
	void Unregister();
}

/** Por onde as mensagens de um controle vão e vêm: o Windows, ou um teste. */
class IMindPadLink
{
public:
	virtual ~IMindPadLink() = default;
	virtual EMindPad GetModel() const = 0;
	virtual bool IsWireless() const = 0;
	/** O endereço do aparelho: o mesmo controle na mesma porta volta com o mesmo. */
	virtual FString GetName() const = 0;
	/** A próxima mensagem que chegou. Falso se não há nenhuma à espera. */
	virtual bool Receive(TArray<uint8>& Report) = 0;
	virtual void Send(TConstArrayView<uint8> Report) = 0;
	/** Falso depois de tirado da tomada, desligado ou sem bateria. */
	virtual bool IsAlive() const = 0;
};

class PROJETOMINDUE_API FMindPads : public IInputDevice
{
public:
	/** Com `bSearch`, procura os controles ligados ao computador; sem isso, só tem os que lhe derem. */
	FMindPads(const TSharedRef<FGenericApplicationMessageHandler>& InHandler, bool bSearch);
	virtual ~FMindPads() override;

	/** O que está em uso pelo jogo, ou nada. */
	static FMindPads* Get();

	void Connect(TUniquePtr<IMindPadLink> Link);

	virtual void Tick(float DeltaTime) override;
	virtual void SendControllerEvents() override;
	virtual void SetMessageHandler(const TSharedRef<FGenericApplicationMessageHandler>& InHandler) override { Handler = InHandler; }
	virtual bool Exec(UWorld* World, const TCHAR* Command, FOutputDevice& Out) override { return false; }
	virtual void SetChannelValue(int32 ControllerId, FForceFeedbackChannelType Channel, float Value) override;
	virtual void SetChannelValues(int32 ControllerId, const FForceFeedbackValues& Values) override;
	/** É por aqui que a Unreal avisa que o Windows viu um aparelho chegar ou sair. */
	virtual void SetDeviceProperty(int32 ControllerId, const FInputDeviceProperty* Property) override;
	virtual bool IsGamepadAttached() const override { return !Pads.IsEmpty(); }

private:
	struct FPad
	{
		TUniquePtr<IMindPadLink> Link;
		FInputDeviceId Id;
		FMindPadState State;
		/** Os motores como o controle os tem agora. */
		FVector2f Motors = FVector2f::ZeroVector;
	};

	void Press(FPad& Pad, uint32 Buttons);
	void Lean(FPad& Pad, const TStaticArray<float, 6>& Axes);
	void Disconnect(FPad& Pad);
	/**
	 * Há um controle do padrão Xbox ligado. Programas como o DS4Windows e o Steam apresentam o de PlayStation também como um desses,
	 * e cada botão valeria duas vezes: nesse caso fala só o outro.
	 */
	bool HasRival() const;

	TSharedRef<FGenericApplicationMessageHandler> Handler;
	TArray<FPad> Pads;
	TMap<FString, FInputDeviceId> Ids;
	FVector2f Motors = FVector2f::ZeroVector;

	/** A procura demora alguns milésimos e por isso anda fora do quadro. */
	TFuture<TArray<TUniquePtr<IMindPadLink>>> Search;
	int32 SearchesLeft = 0;
	double NextSearch = 0.0;
};
