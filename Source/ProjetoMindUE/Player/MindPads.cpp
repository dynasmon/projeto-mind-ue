#include "Player/MindPads.h"

#include "Algo/Transform.h"
#include "Async/Async.h"
#include "Features/IModularFeatures.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "GenericPlatform/IInputInterface.h"
#include "GenericPlatform/InputDeviceRegistry.h"
#include "IInputDeviceModule.h"
#include "Misc/Crc.h"
#include "ProjetoMindUE.h"

#include "Windows/AllowWindowsPlatformTypes.h"
#include <cfgmgr32.h>
#include <hidsdi.h>
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
	constexpr uint16 Sony = 0x054C;
	/** A mensagem com tudo, por cabo; por Bluetooth, a mesma letra traz uma versão curta. */
	constexpr uint8 PlainReport = 0x01;
	constexpr int32 CableReportSize = 64;
	/** As mensagens por Bluetooth terminam com uma soma de conferência, que conta também este byte do protocolo. */
	constexpr int32 WirelessReportSize = 78;
	constexpr uint8 WirelessSeed = 0xA2;
	/** Dali em diante o gatilho conta como tecla apertada, e o direcional como fora do centro. Os do XInput. */
	constexpr float TriggerPress = 30.0f / 255.0f;
	constexpr float StickRest = 0.24f;
	/** O Windows avisa antes de o controle estar pronto para ser aberto: procura agora e mais duas vezes. */
	constexpr int32 SearchesPerNotice = 3;
	constexpr double SearchPause = 0.8;

	/** Ordem das teclas em `FMindPadState::Buttons`. */
	enum EButton { Cross, Circle, Square, Triangle, L1, R1, L2, R2, Share, Options, L3, R3, Up, Down, Left, Right };

	struct FBit
	{
		EButton Button;
		int32 Byte;
		uint8 Mask;
	};
	/** Os três bytes de botões são iguais nos dois modelos. O toque no painel vale como o botão pequeno ao lado dele. */
	constexpr FBit Bits[] = {
		{ Square, 0, 0x10 }, { Cross, 0, 0x20 }, { Circle, 0, 0x40 }, { Triangle, 0, 0x80 },
		{ L1, 1, 0x01 }, { R1, 1, 0x02 }, { Share, 1, 0x10 }, { Options, 1, 0x20 }, { L3, 1, 0x40 }, { R3, 1, 0x80 },
		{ Share, 2, 0x02 } };

	const TCHAR* const ModelNames[] = { TEXT(""), TEXT("DualShock 4"), TEXT("DualSense") };
	const FName InterfaceName(TEXT("MindPads"));
	/** Como a Unreal anota os controles de Xbox, de verdade ou imitados por outro programa. */
	const FName XboxName(TEXT("XInputInterface"));
	FMindPads* Current = nullptr;

	constexpr uint32 Flag(EButton Button) { return 1u << Button; }

	// --- o aparelho, pelo Windows ---

	class FHidLink final : public IMindPadLink
	{
	public:
		/** Nada, se o endereço não é de um controle conhecido ou se outro programa o tomou só para si. */
		static TUniquePtr<IMindPadLink> Open(const FString& Path)
		{
			const HANDLE Device = CreateFileW(*Path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
			if (Device == INVALID_HANDLE_VALUE)
			{
				return nullptr;
			}
			TUniquePtr<FHidLink> Link(new FHidLink(Device, Path));
			HIDD_ATTRIBUTES Attributes = { sizeof(HIDD_ATTRIBUTES) };
			PHIDP_PREPARSED_DATA Layout = nullptr;
			if (HidD_GetAttributes(Device, &Attributes) && HidD_GetPreparsedData(Device, &Layout))
			{
				HIDP_CAPS Caps = {};
				if (HidP_GetCaps(Layout, &Caps) == HIDP_STATUS_SUCCESS && Caps.UsagePage == HID_USAGE_PAGE_GENERIC && (Caps.Usage == HID_USAGE_GENERIC_GAMEPAD || Caps.Usage == HID_USAGE_GENERIC_JOYSTICK))
				{
					Link->Model = MindPads::Identify(Attributes.VendorID, Attributes.ProductID);
					Link->Incoming.SetNumZeroed(Caps.InputReportByteLength);
					Link->OutgoingSize = Caps.OutputReportByteLength;
				}
				HidD_FreePreparsedData(Layout);
			}
			if (Link->Model == EMindPad::None || Link->Incoming.IsEmpty())
			{
				return nullptr;
			}
			// o controle fala até mil vezes por segundo: um quadro longo não pode perder botão
			HidD_SetNumInputBuffers(Device, 64);
			return Link;
		}

		virtual ~FHidLink() override
		{
			// a última mensagem manda os motores pararem: dá tempo a ela
			Pump();
			if (bWriting)
			{
				WaitForSingleObject(Writing.hEvent, 100);
			}
			CancelIoEx(Device, nullptr);
			DWORD Size = 0;
			if (bReading)
			{
				GetOverlappedResult(Device, &Reading, &Size, true);
			}
			if (bWriting)
			{
				GetOverlappedResult(Device, &Writing, &Size, true);
			}
			CloseHandle(Reading.hEvent);
			CloseHandle(Writing.hEvent);
			CloseHandle(Device);
		}

		virtual EMindPad GetModel() const override { return Model; }
		virtual bool IsWireless() const override { return Incoming.Num() != CableReportSize; }
		virtual FString GetName() const override { return Path; }
		virtual bool IsAlive() const override { return bAlive; }

		virtual bool Receive(TArray<uint8>& Report) override
		{
			Pump();
			if (!bReading && bAlive)
			{
				ResetEvent(Reading.hEvent);
				bReading = ReadFile(Device, Incoming.GetData(), Incoming.Num(), nullptr, &Reading) || GetLastError() == ERROR_IO_PENDING;
				bAlive = bReading;
			}
			DWORD Size = 0;
			if (!bReading || !GetOverlappedResult(Device, &Reading, &Size, false))
			{
				if (bReading && GetLastError() != ERROR_IO_INCOMPLETE)
				{
					bReading = bAlive = false;
				}
				return false;
			}
			bReading = false;
			Report.Reset();
			Report.Append(Incoming.GetData(), Size);
			return true;
		}

		virtual void Send(TConstArrayView<uint8> Report) override
		{
			// só a mais nova interessa, e o Windows quer todas do tamanho da maior
			Waiting = Report;
			Waiting.SetNumZeroed(FMath::Max(Waiting.Num(), OutgoingSize));
			Pump();
		}

	private:
		FHidLink(HANDLE InDevice, const FString& InPath)
			: Device(InDevice), Path(InPath)
		{
			Reading.hEvent = CreateEventW(nullptr, true, false, nullptr);
			Writing.hEvent = CreateEventW(nullptr, true, false, nullptr);
		}

		/** Escreve sem esperar o controle: uma mensagem por vez. */
		void Pump()
		{
			DWORD Size = 0;
			if (bWriting && (GetOverlappedResult(Device, &Writing, &Size, false) || GetLastError() != ERROR_IO_INCOMPLETE))
			{
				bWriting = false;
			}
			if (!bWriting && !Waiting.IsEmpty() && bAlive)
			{
				Outgoing = MoveTemp(Waiting);
				Waiting.Reset();
				ResetEvent(Writing.hEvent);
				bWriting = WriteFile(Device, Outgoing.GetData(), Outgoing.Num(), nullptr, &Writing) || GetLastError() == ERROR_IO_PENDING;
			}
		}

		HANDLE Device;
		FString Path;
		EMindPad Model = EMindPad::None;
		OVERLAPPED Reading = {};
		OVERLAPPED Writing = {};
		TArray<uint8> Incoming;
		TArray<uint8> Outgoing;
		TArray<uint8> Waiting;
		int32 OutgoingSize = 0;
		bool bReading = false;
		bool bWriting = false;
		bool bAlive = true;
	};

	/** Os controles que estão ligados e ainda não são `Known`. Abre só os do fabricante, pelo endereço: mouse e teclado ficam em paz. */
	TArray<TUniquePtr<IMindPadLink>> FindPads(const TArray<FString>& Known)
	{
		TArray<TUniquePtr<IMindPadLink>> Found;
		GUID Kind;
		HidD_GetHidGuid(&Kind);
		ULONG Length = 0;
		TArray<WCHAR> Paths;
		if (CM_Get_Device_Interface_List_SizeW(&Length, &Kind, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || Length == 0)
		{
			return Found;
		}
		Paths.SetNumZeroed(Length);
		if (CM_Get_Device_Interface_ListW(&Kind, nullptr, Paths.GetData(), Length, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS)
		{
			return Found;
		}
		const FString Maker = FString::Printf(TEXT("%04X"), Sony);
		for (const WCHAR* Path = Paths.GetData(); *Path; Path += FCString::Strlen(Path) + 1)
		{
			const FString Name(Path);
			if (Name.Contains(Maker) && !Known.Contains(Name))
			{
				if (TUniquePtr<IMindPadLink> Link = FHidLink::Open(Name))
				{
					Found.Add(MoveTemp(Link));
				}
			}
		}
		return Found;
	}

	class FPadModule final : public IInputDeviceModule
	{
	public:
		virtual TSharedPtr<IInputDevice> CreateInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& Handler) override { return MakeShared<FMindPads>(Handler, true); }
	};
	FPadModule Module;
}

// --- mensagens ----------------------------------------------------------------------------------

TConstArrayView<FName> MindPads::GetButtons()
{
	static const FName Names[] = {
		FGamepadKeyNames::FaceButtonBottom, FGamepadKeyNames::FaceButtonRight, FGamepadKeyNames::FaceButtonLeft, FGamepadKeyNames::FaceButtonTop,
		FGamepadKeyNames::LeftShoulder, FGamepadKeyNames::RightShoulder, FGamepadKeyNames::LeftTriggerThreshold, FGamepadKeyNames::RightTriggerThreshold,
		FGamepadKeyNames::SpecialLeft, FGamepadKeyNames::SpecialRight, FGamepadKeyNames::LeftThumb, FGamepadKeyNames::RightThumb,
		FGamepadKeyNames::DPadUp, FGamepadKeyNames::DPadDown, FGamepadKeyNames::DPadLeft, FGamepadKeyNames::DPadRight };
	return Names;
}

TConstArrayView<FName> MindPads::GetAxes()
{
	static const FName Names[] = { FGamepadKeyNames::LeftAnalogX, FGamepadKeyNames::LeftAnalogY, FGamepadKeyNames::RightAnalogX, FGamepadKeyNames::RightAnalogY, FGamepadKeyNames::LeftTriggerAnalog, FGamepadKeyNames::RightTriggerAnalog };
	return Names;
}

EMindPad MindPads::Identify(uint16 Vendor, uint16 Product)
{
	if (Vendor != Sony)
	{
		return EMindPad::None;
	}
	switch (Product)
	{
	case 0x05C4: // o primeiro
	case 0x09CC: // o da barra de luz no painel
	case 0x0BA0: // qualquer um dos dois, pelo adaptador sem fio
		return EMindPad::DualShock4;
	case 0x0CE6:
	case 0x0DF2: // Edge
		return EMindPad::DualSense;
	default:
		return EMindPad::None;
	}
}

EMindPad MindPads::Identify(FInputDeviceId Device)
{
	const TOptional<FInputDeviceDescriptor> Descriptor = FInputDeviceRegistry::FindDescriptor(Device);
	if (Descriptor && Descriptor->InputDeviceName == InterfaceName)
	{
		for (const EMindPad Model : { EMindPad::DualShock4, EMindPad::DualSense })
		{
			if (Descriptor->HardwareDeviceIdentifier == ModelNames[static_cast<int32>(Model)])
			{
				return Model;
			}
		}
	}
	return EMindPad::None;
}

bool MindPads::Read(EMindPad Model, bool bWireless, TConstArrayView<uint8> Report, FMindPadState& Out)
{
	const uint8 Id = Report.IsEmpty() ? 0 : Report[0];
	// onde começam os direcionais. Na mensagem inteira do DualSense, os gatilhos vêm antes dos botões; nas outras, depois
	int32 First = INDEX_NONE;
	bool bTriggersFirst = false;
	if (Id == PlainReport)
	{
		First = 1;
		bTriggersFirst = Model == EMindPad::DualSense && !bWireless;
	}
	else if (Model == EMindPad::DualSense && Id == 0x31)
	{
		First = 2;
		bTriggersFirst = true;
	}
	else if (Model == EMindPad::DualShock4 && Id >= 0x11 && Id <= 0x19 && Report.Num() > 1 && (Report[1] & 0x80))
	{
		First = 3;
	}
	if (First == INDEX_NONE || Report.Num() < First + 9)
	{
		return false;
	}
	const uint8* Sticks = &Report[First];
	const uint8* Triggers = Sticks + (bTriggersFirst ? 4 : 7);
	const uint8* Buttons = Sticks + (bTriggersFirst ? 7 : 4);

	FMindPadState State;
	for (int32 I = 0; I < 4; ++I)
	{
		// o controle conta de cima para baixo
		State.Axes[I] = (Sticks[I] - 127.5f) / 127.5f * (I % 2 ? -1.0f : 1.0f);
	}
	for (int32 I = 0; I < 2; ++I)
	{
		State.Axes[4 + I] = Triggers[I] / 255.0f;
		State.Buttons |= State.Axes[4 + I] > TriggerPress ? Flag(I ? R2 : L2) : 0;
	}
	for (const FBit& Bit : Bits)
	{
		State.Buttons |= Buttons[Bit.Byte] & Bit.Mask ? Flag(Bit.Button) : 0;
	}
	// as setas vêm como um ponteiro de relógio de oito posições, a partir de cima; do 8 em diante, nenhuma
	constexpr uint32 Arrows[] = { Flag(Up), Flag(Up) | Flag(Right), Flag(Right), Flag(Right) | Flag(Down), Flag(Down), Flag(Down) | Flag(Left), Flag(Left), Flag(Left) | Flag(Up) };
	const int32 Hat = Buttons[0] & 0x0F;
	State.Buttons |= Hat < UE_ARRAY_COUNT(Arrows) ? Arrows[Hat] : 0;
	Out = State;
	return true;
}

TArray<uint8> MindPads::Shake(EMindPad Model, bool bWireless, double Strong, double Weak)
{
	const auto Force = [](double Value, double Most) { return static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(Value, 0.0, 1.0) * Most)); };
	TArray<uint8> Report;
	int32 Enable, Motors;
	double Most = 255.0;
	uint8 Flags = 0x01;
	if (Model == EMindPad::DualSense)
	{
		Report.SetNumZeroed(bWireless ? WirelessReportSize : 48);
		Report[0] = bWireless ? 0x31 : 0x02;
		if (bWireless)
		{
			Report[1] = 0x02;
		}
		Enable = bWireless ? 2 : 1;
		Motors = Enable + 2;
		// motores comuns no lugar do som que faz o controle vibrar. Neste modo ele treme o dobro dos outros
		Flags = 0x03;
		Most = 127.0;
	}
	else
	{
		Report.SetNumZeroed(bWireless ? WirelessReportSize : 32);
		Report[0] = bWireless ? 0x11 : 0x05;
		if (bWireless)
		{
			// com soma de conferência, e uma mensagem do controle a cada 4 ms
			Report[1] = 0xC4;
		}
		Enable = bWireless ? 3 : 1;
		Motors = Enable + 3;
	}
	Report[Enable] = Flags;
	Report[Motors] = Force(Weak, Most);
	Report[Motors + 1] = Force(Strong, Most);
	if (bWireless)
	{
		const uint32 Sum = FCrc::MemCrc32(Report.GetData(), Report.Num() - 4, FCrc::MemCrc32(&WirelessSeed, 1));
		FMemory::Memcpy(&Report[Report.Num() - 4], &Sum, 4);
	}
	return Report;
}

void MindPads::Register()
{
	IModularFeatures::Get().RegisterModularFeature(IInputDeviceModule::GetModularFeatureName(), &Module);
}

void MindPads::Unregister()
{
	IModularFeatures::Get().UnregisterModularFeature(IInputDeviceModule::GetModularFeatureName(), &Module);
}

// --- aparelhos ----------------------------------------------------------------------------------

FMindPads::FMindPads(const TSharedRef<FGenericApplicationMessageHandler>& InHandler, bool bSearch)
	: Handler(InHandler)
{
	if (bSearch)
	{
		SearchesLeft = 1;
		Current = this;
	}
}

FMindPads::~FMindPads()
{
	if (Current == this)
	{
		Current = nullptr;
	}
	if (Search.IsValid())
	{
		Search.Wait();
	}
	for (FPad& Pad : Pads)
	{
		if (!Pad.Motors.IsZero())
		{
			Pad.Link->Send(MindPads::Shake(Pad.Link->GetModel(), Pad.Link->IsWireless(), 0.0, 0.0));
		}
	}
}

FMindPads* FMindPads::Get()
{
	return Current;
}

void FMindPads::Connect(TUniquePtr<IMindPadLink> Link)
{
	// de volta antes de o jogo notar que ele saiu: primeiro o antigo solta tudo
	const int32 Old = Pads.IndexOfByPredicate([&](const FPad& Pad) { return Pad.Link->GetName() == Link->GetName(); });
	if (Old != INDEX_NONE)
	{
		Disconnect(Pads[Old]);
		Pads.RemoveAt(Old);
	}
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	const TCHAR* Model = ModelNames[static_cast<int32>(Link->GetModel())];
	FInputDeviceId& Id = Ids.FindOrAdd(Link->GetName(), INPUTDEVICEID_NONE);
	if (!Id.IsValid())
	{
		Id = Mapper.AllocateNewInputDeviceId();
	}
	FInputDeviceDescriptor Descriptor;
	Descriptor.HardwareDeviceHandle = Id;
	Descriptor.InputDeviceName = InterfaceName;
	Descriptor.HardwareDeviceIdentifier = Model;
	FInputDeviceRegistry::RegisterDevice(Descriptor);
	Mapper.Internal_MapInputDeviceToUser(Id, Mapper.GetPrimaryPlatformUser(), EInputDeviceConnectionState::Connected);
	UE_LOGF(LogMind, Display, "Controle ligado: %ls, %ls", Model, Link->IsWireless() ? TEXT("sem fio") : TEXT("por cabo"));
	FPad& Pad = Pads.AddDefaulted_GetRef();
	Pad.Id = Id;
	Pad.Link = MoveTemp(Link);
}

void FMindPads::Disconnect(FPad& Pad)
{
	// nada fica preso: quem saiu da tomada solta tudo
	Press(Pad, 0);
	Lean(Pad, FMindPadState().Axes);
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	Mapper.Internal_MapInputDeviceToUser(Pad.Id, Mapper.GetUserForUnpairedInputDevices(), EInputDeviceConnectionState::Disconnected);
	UE_LOGF(LogMind, Display, "Controle desligado: %ls", ModelNames[static_cast<int32>(Pad.Link->GetModel())]);
}

bool FMindPads::HasRival() const
{
	TArray<FInputDeviceId> Devices;
	IPlatformInputDeviceMapper::Get().GetAllConnectedInputDevices(Devices);
	return Devices.ContainsByPredicate([](const FInputDeviceId& Id)
	{
		const TOptional<FInputDeviceDescriptor> Descriptor = FInputDeviceRegistry::FindDescriptor(Id);
		return Descriptor && Descriptor->InputDeviceName == XboxName;
	});
}

void FMindPads::Press(FPad& Pad, uint32 Buttons)
{
	const TConstArrayView<FName> Names = MindPads::GetButtons();
	const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	const uint32 Changed = Buttons ^ Pad.State.Buttons;
	Pad.State.Buttons = Buttons;
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		if (Changed & Buttons & 1u << I)
		{
			Handler->OnControllerButtonPressed(Names[I], User, Pad.Id, false);
		}
		else if (Changed & 1u << I)
		{
			Handler->OnControllerButtonReleased(Names[I], User, Pad.Id, false);
		}
	}
}

void FMindPads::Lean(FPad& Pad, const TStaticArray<float, 6>& Axes)
{
	const TConstArrayView<FName> Names = MindPads::GetAxes();
	const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		// inclinado, repete a cada quadro, como os outros controles
		if (Axes[I] != Pad.State.Axes[I] || FMath::Abs(Axes[I]) > StickRest)
		{
			Handler->OnControllerAnalog(Names[I], User, Pad.Id, Axes[I]);
		}
	}
	Pad.State.Axes = Axes;
}

void FMindPads::Tick(float DeltaTime)
{
	if (Search.IsReady())
	{
		for (TUniquePtr<IMindPadLink>& Link : Search.Consume())
		{
			Connect(MoveTemp(Link));
		}
	}
	const double Now = FPlatformTime::Seconds();
	if (!Search.IsValid() && SearchesLeft > 0 && Now >= NextSearch)
	{
		--SearchesLeft;
		NextSearch = Now + SearchPause;
		TArray<FString> Known;
		Algo::Transform(Pads, Known, [](const FPad& Pad) { return Pad.Link->GetName(); });
		Search = Async(EAsyncExecution::ThreadPool, [Known = MoveTemp(Known)] { return FindPads(Known); });
	}
}

void FMindPads::SendControllerEvents()
{
	const bool bSilent = !Pads.IsEmpty() && HasRival();
	for (FPad& Pad : Pads)
	{
		TArray<uint8> Report;
		FMindPadState Now = Pad.State;
		while (Pad.Link->Receive(Report))
		{
			// cada mensagem conta: um toque rápido pode caber inteiro entre dois quadros
			if (MindPads::Read(Pad.Link->GetModel(), Pad.Link->IsWireless(), Report, Now) && !bSilent)
			{
				Press(Pad, Now.Buttons);
			}
		}
		if (bSilent)
		{
			Now = FMindPadState();
			Press(Pad, 0);
		}
		Lean(Pad, Now.Axes);

		const FVector2f Wanted = bSilent ? FVector2f::ZeroVector : Motors;
		if (Wanted != Pad.Motors)
		{
			Pad.Motors = Wanted;
			Pad.Link->Send(MindPads::Shake(Pad.Link->GetModel(), Pad.Link->IsWireless(), Wanted.X, Wanted.Y));
		}
	}
	for (int32 I = Pads.Num() - 1; I >= 0; --I)
	{
		if (!Pads[I].Link->IsAlive())
		{
			Disconnect(Pads[I]);
			Pads.RemoveAt(I);
		}
	}
}

void FMindPads::SetChannelValue(int32 ControllerId, FForceFeedbackChannelType Channel, float Value)
{
	const bool bStrong = Channel == FForceFeedbackChannelType::LEFT_LARGE || Channel == FForceFeedbackChannelType::RIGHT_LARGE;
	(bStrong ? Motors.X : Motors.Y) = Value;
}

void FMindPads::SetChannelValues(int32 ControllerId, const FForceFeedbackValues& Values)
{
	Motors = FVector2f(FMath::Max(Values.LeftLarge, Values.RightLarge), FMath::Max(Values.LeftSmall, Values.RightSmall));
}

void FMindPads::SetDeviceProperty(int32 ControllerId, const FInputDeviceProperty* Property)
{
	if (Property && Property->Name == TEXT("Request_Device_Update") && Current == this)
	{
		SearchesLeft = SearchesPerNotice;
		NextSearch = FPlatformTime::Seconds() + 0.2;
	}
}
