#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "GenericPlatform/IInputInterface.h"
#include "GenericPlatform/InputDeviceMappingPolicy.h"
#include "GenericPlatform/InputDeviceRegistry.h"
#include "InputCoreTypes.h"
#include "Misc/Crc.h"
#include "Misc/ScopeExit.h"
#include "Player/MindPads.h"
#include "Tools/MindFakePad.h"
#include "UI/MindKeys.h"

namespace
{
	constexpr uint32 Bit(int32 Button) { return 1u << Button; }

	/** Uma mensagem parada: direcionais no meio, nenhum botão. `Sticks`, `Triggers` e `Buttons` são os lugares de cada parte. */
	struct FReport
	{
		EMindPad Model;
		bool bWireless;
		TArray<uint8> Head;
		int32 Size;
		int32 Sticks;
		int32 Triggers;
		int32 Buttons;
		const TCHAR* Name;

		TArray<uint8> Rest() const
		{
			TArray<uint8> Bytes = Head;
			Bytes.SetNumZeroed(Size);
			for (int32 I = 0; I < 4; ++I)
			{
				Bytes[Sticks + I] = 0x80;
			}
			Bytes[Buttons] = 0x08;
			return Bytes;
		}
	};

	/** Os lugares de cada parte, conforme o que o controle manda por cabo, por Bluetooth e no modo simples do Bluetooth. */
	const TArray<FReport>& Reports()
	{
		static const TArray<FReport> All = {
			{ EMindPad::DualSense, false, { 0x01 }, 64, 1, 5, 8, TEXT("DualSense por cabo") },
			{ EMindPad::DualSense, true, { 0x31, 0x10 }, 78, 2, 6, 9, TEXT("DualSense sem fio") },
			{ EMindPad::DualSense, true, { 0x01 }, 78, 1, 8, 5, TEXT("DualSense sem fio, simples") },
			{ EMindPad::DualShock4, false, { 0x01 }, 64, 1, 8, 5, TEXT("DualShock 4 por cabo") },
			{ EMindPad::DualShock4, true, { 0x11, 0xC0, 0x00 }, 547, 3, 10, 7, TEXT("DualShock 4 sem fio") },
			{ EMindPad::DualShock4, true, { 0x01 }, 547, 1, 8, 5, TEXT("DualShock 4 sem fio, simples") } };
		return All;
	}

	/** Anota o que chega ao jogo. */
	class FEar final : public FGenericApplicationMessageHandler
	{
	public:
		virtual bool OnControllerAnalog(FGamepadKeyNames::Type Key, FPlatformUserId User, FInputDeviceId Device, float Value) override
		{
			Axes.Add(Key, Value);
			++Leans;
			return true;
		}
		virtual bool OnControllerButtonPressed(FGamepadKeyNames::Type Key, FPlatformUserId User, FInputDeviceId Device, bool bRepeat) override
		{
			Said += TEXT("+") + Key.ToString().RightChop(8) + TEXT(" ");
			LastDevice = Device;
			LastUser = User;
			return true;
		}
		virtual bool OnControllerButtonReleased(FGamepadKeyNames::Type Key, FPlatformUserId User, FInputDeviceId Device, bool bRepeat) override
		{
			Said += TEXT("-") + Key.ToString().RightChop(8) + TEXT(" ");
			return true;
		}
		FString Take() { return MoveTemp(Said).TrimEnd(); }

		TMap<FName, float> Axes;
		int32 Leans = 0;
		FInputDeviceId LastDevice;
		FPlatformUserId LastUser;

	private:
		FString Said;
	};
}

/** Cada bit de cada mensagem vira a tecla certa, e só ela. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPadReportTest, "ProjetoMind.Controle.Mensagens", MindGameTestFlags)
bool FMindPadReportTest::RunTest(const FString&)
{
	// a ordem de MindPads::GetButtons
	enum { Cross, Circle, Square, Triangle, L1, R1, L2, R2, Small, Options, L3, R3, Up, Down, Left, Right };
	TestEqual(TEXT("dezesseis teclas"), MindPads::GetButtons().Num(), static_cast<int32>(Right) + 1);
	for (const FName Key : MindPads::GetButtons())
	{
		TestTrue(Key.ToString() + TEXT(" é tecla de controle"), FKey(Key).IsGamepadKey());
	}
	for (const FReport& Report : Reports())
	{
		const auto Read = [&](const TArray<uint8>& Bytes)
		{
			FMindPadState State;
			TestTrue(FString(Report.Name) + TEXT(": a mensagem é entendida"), MindPads::Read(Report.Model, Report.bWireless, Bytes, State));
			return State;
		};
		const auto With = [&](int32 At, uint8 Value)
		{
			TArray<uint8> Bytes = Report.Rest();
			Bytes[At] = Value;
			return Read(Bytes);
		};
		const auto Say = [&](const TCHAR* What) { return FString(Report.Name) + TEXT(": ") + What; };

		const FMindPadState Rest = Read(Report.Rest());
		TestTrue(Say(TEXT("parado, nada")), Rest.Buttons == 0 && FMath::Abs(Rest.Axes[0]) < 0.01f && FMath::Abs(Rest.Axes[3]) < 0.01f && Rest.Axes[4] == 0.0f);

		const uint32 First[] = { Bit(Square), Bit(Cross), Bit(Circle), Bit(Triangle) };
		const uint32 Second[] = { Bit(L1), Bit(R1), 0, 0, Bit(Small), Bit(Options), Bit(L3), Bit(R3) };
		const uint32 Third[] = { 0, Bit(Small), 0, 0, 0, 0, 0, 0 };
		for (int32 I = 0; I < 4; ++I)
		{
			TestEqual(Say(TEXT("botões da frente")), With(Report.Buttons, 0x08 | 0x10 << I).Buttons, First[I]);
		}
		for (int32 I = 0; I < 8; ++I)
		{
			TestEqual(Say(TEXT("ombros, botões pequenos e direcionais apertados")), With(Report.Buttons + 1, 1 << I).Buttons, Second[I]);
			TestEqual(Say(TEXT("só o painel de toque, no último byte")), With(Report.Buttons + 2, 1 << I).Buttons, Third[I]);
		}
		const uint32 Arrows[] = { Bit(Up), Bit(Up) | Bit(Right), Bit(Right), Bit(Right) | Bit(Down), Bit(Down), Bit(Down) | Bit(Left), Bit(Left), Bit(Left) | Bit(Up), 0, 0, 0, 0, 0, 0, 0, 0 };
		for (int32 I = 0; I < 16; ++I)
		{
			TestEqual(Say(TEXT("setas")), With(Report.Buttons, I).Buttons, Arrows[I]);
		}
		// para a direita e para cima são positivos; o controle conta de cima para baixo
		for (int32 I = 0; I < 4; ++I)
		{
			const float Sign = I % 2 ? -1.0f : 1.0f;
			const FMindPadState Low = With(Report.Sticks + I, 0x00);
			const FMindPadState High = With(Report.Sticks + I, 0xFF);
			TestTrue(Say(TEXT("direcionais de ponta a ponta")), Low.Axes[I] == -Sign && High.Axes[I] == Sign && Low.Buttons == 0);
			TestTrue(Say(TEXT("um direcional não mexe no outro")), FMath::Abs(High.Axes[(I + 1) % 4]) < 0.01f && FMath::Abs(High.Axes[(I + 2) % 4]) < 0.01f);
		}
		TestTrue(Say(TEXT("gatilho esquerdo no fundo")), With(Report.Triggers, 0xFF).Axes[4] == 1.0f && With(Report.Triggers, 0xFF).Buttons == Bit(L2));
		TestTrue(Say(TEXT("gatilho direito no fundo")), With(Report.Triggers + 1, 0xFF).Axes[5] == 1.0f && With(Report.Triggers + 1, 0xFF).Buttons == Bit(R2));
		TestTrue(Say(TEXT("encostar no gatilho não atira")), With(Report.Triggers + 1, 20).Buttons == 0);

		FMindPadState Kept;
		Kept.Buttons = 77;
		TArray<uint8> Short = Report.Rest();
		Short.SetNum(Report.Sticks + 8);
		TestFalse(Say(TEXT("mensagem cortada")), MindPads::Read(Report.Model, Report.bWireless, Short, Kept));
		TArray<uint8> Other = Report.Rest();
		Other[0] = 0x05;
		TestFalse(Say(TEXT("outro tipo de mensagem")), MindPads::Read(Report.Model, Report.bWireless, Other, Kept));
		TestTrue(Say(TEXT("o que não se entende não muda nada")), Kept.Buttons == 77);
	}
	FMindPadState Nothing;
	TestFalse(TEXT("mensagem vazia"), MindPads::Read(EMindPad::DualSense, false, {}, Nothing));

	TestTrue(TEXT("os modelos conhecidos"), MindPads::Identify(0x054C, 0x0CE6) == EMindPad::DualSense && MindPads::Identify(0x054C, 0x0DF2) == EMindPad::DualSense && MindPads::Identify(0x054C, 0x05C4) == EMindPad::DualShock4 && MindPads::Identify(0x054C, 0x09CC) == EMindPad::DualShock4);
	TestTrue(TEXT("os outros, não"), MindPads::Identify(0x054C, 0x0268) == EMindPad::None && MindPads::Identify(0x045E, 0x0CE6) == EMindPad::None);
	return true;
}

/** A mensagem que faz tremer: o lugar dos motores, os avisos que os ligam e a soma do Bluetooth. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPadShakeTest, "ProjetoMind.Controle.Tremor", MindGameTestFlags)
bool FMindPadShakeTest::RunTest(const FString&)
{
	// a soma usada pelo controle é a CRC-32 comum
	TestEqual(TEXT("CRC-32 de 123456789"), FCrc::MemCrc32("123456789", 9), 0xCBF43926u);
	struct FWanted
	{
		EMindPad Model;
		bool bWireless;
		int32 Size;
		uint8 Id;
		int32 Enable;
		uint8 Flags;
		int32 Weak;
		uint8 Most;
	};
	for (const FWanted& Want : { FWanted{ EMindPad::DualSense, false, 48, 0x02, 1, 0x03, 3, 127 }, FWanted{ EMindPad::DualSense, true, 78, 0x31, 2, 0x03, 4, 127 }, FWanted{ EMindPad::DualShock4, false, 32, 0x05, 1, 0x01, 4, 255 }, FWanted{ EMindPad::DualShock4, true, 78, 0x11, 3, 0x01, 6, 255 } })
	{
		const TArray<uint8> Full = MindPads::Shake(Want.Model, Want.bWireless, 1.0, 0.5);
		const TArray<uint8> Still = MindPads::Shake(Want.Model, Want.bWireless, 0.0, 0.0);
		TestTrue(TEXT("tamanho e tipo"), Full.Num() == Want.Size && Full[0] == Want.Id);
		TestTrue(TEXT("liga os motores, e só eles"), Full[Want.Enable] == Want.Flags && Full[Want.Enable + 1] == 0);
		TestTrue(TEXT("primeiro o agudo, depois o grave"), FMath::Abs(Full[Want.Weak] - Want.Most / 2) <= 1 && Full[Want.Weak + 1] == Want.Most);
		TestTrue(TEXT("parar também é uma ordem"), Still[Want.Enable] == Want.Flags && Still[Want.Weak] == 0 && Still[Want.Weak + 1] == 0);
		if (Want.bWireless)
		{
			TArray<uint8> Whole = { 0xA2 };
			Whole.Append(Full.GetData(), Full.Num() - 4);
			const uint32 Sum = FCrc::MemCrc32(Whole.GetData(), Whole.Num());
			TestTrue(TEXT("a soma fecha a mensagem"), FMemory::Memcmp(&Sum, &Full[Full.Num() - 4], 4) == 0);
		}
	}
	TestTrue(TEXT("força demais não dá a volta"), MindPads::Shake(EMindPad::DualShock4, false, 9.0, -3.0)[5] == 255 && MindPads::Shake(EMindPad::DualShock4, false, 9.0, -3.0)[4] == 0);
	return true;
}

/** Do controle ao jogo: apertar, soltar, tirar da tomada, tremer e calar quando o mesmo controle também aparece como um de Xbox. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPadDeviceTest, "ProjetoMind.Controle.Aparelho", MindGameTestFlags)
bool FMindPadDeviceTest::RunTest(const FString&)
{
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	const TSharedRef<FEar> Ear = MakeShared<FEar>();
	const TSharedRef<FMindFakePadWire> Wire = MakeShared<FMindFakePadWire>();
	FMindPads Pads(Ear, false);
	const FReport& Report = Reports()[0];
	const auto Send = [&](uint8 Front, uint8 Side = 0, uint8 StickY = 0x80)
	{
		TArray<uint8>& Bytes = Wire->Incoming.Add_GetRef(Report.Rest());
		Bytes[Report.Buttons] = 0x08 | Front;
		Bytes[Report.Buttons + 1] = Side;
		Bytes[Report.Sticks + 1] = StickY;
	};
	const auto Frame = [&] { Pads.Tick(0.016f); Pads.SendControllerEvents(); return Ear->Take(); };

	TestTrue(TEXT("todo controle é do mesmo jogador, e não só o primeiro (Config/Windows/WindowsInput.ini)"), Mapper.GetCurrentDeviceMappingPolicy() == EInputDeviceMappingPolicy::MapAllDevicesToPrimaryUser);
	TestFalse(TEXT("sem controle"), Pads.IsGamepadAttached());
	Pads.Connect(MakeUnique<FMindFakePad>(Wire));
	TestTrue(TEXT("controle ligado"), Pads.IsGamepadAttached());
	Send(0);
	TestEqual(TEXT("parado, nada chega"), Frame(), FString());

	Send(0x20);
	TestEqual(TEXT("aperta a cruz"), Frame(), FString(TEXT("+FaceButton_Bottom")));
	TestTrue(TEXT("o jogador é o primeiro e o modelo é conhecido"), Ear->LastUser == Mapper.GetPrimaryPlatformUser() && MindPads::Identify(Ear->LastDevice) == EMindPad::DualSense);
	TestEqual(TEXT("segurar não repete"), Frame(), FString());
	Send(0x20, 0x01);
	TestEqual(TEXT("mais o L1"), Frame(), FString(TEXT("+LeftShoulder")));
	Send(0);
	TestEqual(TEXT("solta os dois"), Frame(), FString(TEXT("-FaceButton_Bottom -LeftShoulder")));
	Send(0x40);
	Send(0);
	TestEqual(TEXT("um toque inteiro entre dois quadros não se perde"), Frame(), FString(TEXT("+FaceButton_Right -FaceButton_Right")));

	Send(0, 0, 0x00);
	Frame();
	TestTrue(TEXT("para cima é positivo"), Ear->Axes.FindRef(FGamepadKeyNames::LeftAnalogY) == 1.0f);
	const int32 Before = Ear->Leans;
	Frame();
	TestEqual(TEXT("inclinado, repete a cada quadro"), Ear->Leans, Before + 1);

	FForceFeedbackValues Force;
	Force.LeftLarge = 1.0f;
	Pads.SetChannelValues(0, Force);
	Frame();
	Frame();
	TestTrue(TEXT("treme com uma mensagem só"), Wire->Sent.Num() == 1 && Wire->Sent[0] == MindPads::Shake(EMindPad::DualSense, false, 1.0, 0.0));

	// o mesmo controle, apresentado também como um de Xbox por outro programa
	const FInputDeviceId Rival = Mapper.AllocateNewInputDeviceId();
	Mapper.Internal_MapInputDeviceToUser(Rival, Mapper.GetPrimaryPlatformUser(), EInputDeviceConnectionState::Connected);
	Send(0x10);
	Send(0);
	TestEqual(TEXT("outro aparelho qualquer não incomoda"), Frame(), FString(TEXT("+FaceButton_Left -FaceButton_Left")));
	FInputDeviceDescriptor Xbox;
	Xbox.HardwareDeviceHandle = Rival;
	Xbox.InputDeviceName = TEXT("XInputInterface");
	FInputDeviceRegistry::RegisterDevice(Xbox);
	Send(0x20, 0, 0x00);
	TestEqual(TEXT("com o outro ligado, este se cala"), Frame(), FString());
	TestTrue(TEXT("larga o direcional e para de tremer"), Ear->Axes.FindRef(FGamepadKeyNames::LeftAnalogY) < 0.01f && Wire->Sent.Num() == 2 && Wire->Sent[1] == MindPads::Shake(EMindPad::DualSense, false, 0.0, 0.0));
	Mapper.Internal_MapInputDeviceToUser(Rival, Mapper.GetUserForUnpairedInputDevices(), EInputDeviceConnectionState::Disconnected);
	Send(0x10, 0, 0x00);
	TestEqual(TEXT("o outro saiu: volta a falar"), Frame(), FString(TEXT("+FaceButton_Left")));

	Wire->bAlive = false;
	TestEqual(TEXT("fora da tomada, solta tudo"), Frame(), FString(TEXT("-FaceButton_Left")));
	TestTrue(TEXT("e o direcional volta ao meio"), Ear->Axes.FindRef(FGamepadKeyNames::LeftAnalogY) == 0.0f && !Pads.IsGamepadAttached());

	const FInputDeviceId Old = Ear->LastDevice;
	const TSharedRef<FMindFakePadWire> Again = MakeShared<FMindFakePadWire>();
	Pads.Connect(MakeUnique<FMindFakePad>(Again));
	TArray<uint8>& Bytes = Again->Incoming.Add_GetRef(Report.Rest());
	Bytes[Report.Buttons] = 0x28;
	TestTrue(TEXT("de volta à mesma tomada, é o mesmo aparelho"), Frame() == TEXT("+FaceButton_Bottom") && Ear->LastDevice == Old);

	// outra vez a mesma tomada, antes de o jogo notar que o controle tinha saído
	Again->bAlive = false;
	const TSharedRef<FMindFakePadWire> Third = MakeShared<FMindFakePadWire>();
	Pads.Connect(MakeUnique<FMindFakePad>(Third));
	TestTrue(TEXT("o antigo solta tudo, e o novo tem dono"), Frame() == TEXT("-FaceButton_Bottom") && Pads.IsGamepadAttached() && Mapper.GetUserForInputDevice(Old) == Mapper.GetPrimaryPlatformUser());
	Third->bAlive = false;
	Frame();
	return true;
}

/** Com um controle de PlayStation na mão, a tela fala a língua dele. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPadNamesTest, "ProjetoMind.Controle.Nomes", MindGameTestFlags)
bool FMindPadNamesTest::RunTest(const FString&)
{
	ON_SCOPE_EXIT { MindKeys::UsePad(EMindPad::None); };
	const auto Say = []
	{
		FString All;
		for (const FKey& Key : { EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_LeftTriggerAxis, EKeys::Gamepad_RightTriggerAxis, EKeys::Gamepad_Special_Left, EKeys::Gamepad_Special_Right, EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_DPad_Up, EKeys::E })
		{
			All += MindKeys::GetLabel(Key) + TEXT(" ");
		}
		return All.TrimEnd();
	};
	MindKeys::UsePad(EMindPad::None);
	TestEqual(TEXT("os de Xbox"), Say(), FString(TEXT("A B X Y LB RB LT RT BACK START L3 ↑ E")));
	MindKeys::UsePad(EMindPad::DualSense);
	TestEqual(TEXT("os do DualSense"), Say(), FString(TEXT("✕ ○ □ △ L1 R1 L2 R2 CREATE OPTIONS L3 ↑ E")));
	MindKeys::UsePad(EMindPad::DualShock4);
	TestEqual(TEXT("os do DualShock 4"), Say(), FString(TEXT("✕ ○ □ △ L1 R1 L2 R2 SHARE OPTIONS L3 ↑ E")));
	return true;
}

#endif
