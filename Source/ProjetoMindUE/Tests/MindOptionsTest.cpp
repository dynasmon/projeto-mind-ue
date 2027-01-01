#include "Tests/MindArena.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/MindCombat.h"
#include "Combat/MindDummy.h"
#include "Core/MindHitStop.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Core/MindRecords.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Fx/MindFx.h"
#include "InputMappingContext.h"
#include "Misc/ScopeExit.h"
#include "Player/MindBindings.h"
#include "Player/MindHero.h"
#include "UI/MindKeys.h"
#include "UI/MindMenu.h"
#include "UI/MindSheets.h"
#include "UObject/UnrealType.h"

namespace
{
	/** Os testes dividem as mesmas opções: cada um começa e termina nos padrões. */
	struct FFresh
	{
		FFresh() { Clean(); }
		~FFresh() { Clean(); }
		static void Clean()
		{
			MindOptions::Forget();
			MindBindings::Rebuild();
		}
	};

	/** Os campos diferentes do padrão. */
	TSet<FString> GetMoved()
	{
		TSet<FString> Moved;
		for (TFieldIterator<FProperty> It(FMindSettingsDefaults::StaticStruct()); It; ++It)
		{
			if (!It->Identical_InContainer(&MindOptions::Get(), &MindData::Rules().Settings.Defaults))
			{
				Moved.Add(It->GetName());
			}
		}
		return Moved;
	}

	FString Name(const TSet<FString>& Fields) { return FString::Join(Fields, TEXT(", ")); }
}

/** Cada linha das opções muda um valor só, avisa uma vez, e não sobra opção sem linha. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindOptionRowsTest, "ProjetoMind.Opcoes.Linhas", MindGameTestFlags)
bool FMindOptionRowsTest::RunTest(const FString&)
{
	const FFresh Fresh;
	int32 Heard = 0;
	const FDelegateHandle Ear = MindOptions::OnChanged().AddLambda([&] { ++Heard; });
	ON_SCOPE_EXIT { MindOptions::OnChanged().Remove(Ear); };
	TSet<FString> Reached;
	int32 Keys = 0;
	for (int32 Tab = 0; Tab < MindSheets::GetOptionTabs().Num(); ++Tab)
	{
		for (const FMindMenuItem& Item : MindSheets::MakeOptions(Tab))
		{
			if (!Item.Row)
			{
				continue;
			}
			const FMindRow& Row = *Item.Row;
			if (Row.Kind == EMindSettingKind::Bind)
			{
				++Keys;
				TestFalse(Item.Label + TEXT(": mostra a tecla"), Row.Show().IsEmpty());
				TestFalse(Item.Label + TEXT(": as setas não mudam a tecla"), Row.Nudge(1));
				continue;
			}
			const double Start = Row.Read();
			const int32 Before = Heard;
			const int32 Way = Row.Kind == EMindSettingKind::Slider && Start >= Row.Most ? -1 : 1;
			TestTrue(Item.Label + TEXT(": anda um passo"), Row.Nudge(Way));
			TestEqual(Item.Label + TEXT(": avisa uma vez"), Heard, Before + 1);
			const TSet<FString> Moved = GetMoved();
			TestEqual(Item.Label + TEXT(": muda uma opção só, e mudou ") + Name(Moved), Moved.Num(), 1);
			Reached.Append(Moved);
			switch (Row.Kind)
			{
			case EMindSettingKind::Toggle:
				Row.Nudge(Way);
				break;
			case EMindSettingKind::Choice:
				for (int32 Left = Row.Names.Num() - 1; Left > 0; --Left)
				{
					Row.Nudge(Way);
				}
				break;
			default:
				Row.Nudge(-Way);
				break;
			}
			TestEqual(Item.Label + TEXT(": e volta"), Row.Read(), Start, 1e-5);
			if (Row.Kind == EMindSettingKind::Slider)
			{
				Row.Place(Row.Most + 10.0);
				TestEqual(Item.Label + TEXT(": não passa do fim"), Row.Read(), Row.Most, 1e-5);
				TestFalse(Item.Label + TEXT(": no fim não há mais para onde ir"), Row.Nudge(1));
				Row.Place(Row.Least - 10.0);
				TestEqual(Item.Label + TEXT(": nem do começo"), Row.Read(), Row.Least, 1e-5);
				TestFalse(Item.Label + TEXT(": mostra o valor"), Row.Show().IsEmpty());
			}
			MindOptions::Restore();
			TestTrue(Item.Label + TEXT(": restaurar volta ao padrão"), GetMoved().IsEmpty());
		}
	}
	TestEqual(TEXT("todas as teclas trocáveis têm linha"), Keys, MindData::Rules().Settings.Rebindable.Num());
	for (TFieldIterator<FProperty> It(FMindSettingsDefaults::StaticStruct()); It; ++It)
	{
		const FString Field = It->GetName();
		// o personagem se muda no arsenal; portão, recordes e o que a placa aguenta, o jogo anota sozinho
		const bool bElsewhere = Field.StartsWith(TEXT("Player")) || Field.StartsWith(TEXT("bPlayer")) || Field.StartsWith(TEXT("Horde")) || Field.StartsWith(TEXT("VideoAuto"));
		TestEqual(Field + TEXT(" tem linha nas opções"), Reached.Contains(Field), !bElsewhere);
	}
	return true;
}

/** O arquivo do jogador volta igual, e um estragado não quebra nada. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindOptionFileTest, "ProjetoMind.Opcoes.Arquivo", MindGameTestFlags)
bool FMindOptionFileTest::RunTest(const FString&)
{
	const FFresh Fresh;
	const FMindSettingsDefaults& Live = MindOptions::Get();
	TestFalse(TEXT("teste não toca no disco"), MindOptions::IsKept());
	TestTrue(TEXT("muda pelo nome"), MindOptions::Set(TEXT("AudioMusic"), TEXT("0.5")) && MindOptions::Set(TEXT("bGameBlood"), TEXT("False")) && MindOptions::Set(TEXT("VideoQuality"), TEXT("2"))
		&& MindOptions::Set(TEXT("PlayerClass"), TEXT("Mage")) && MindOptions::Set(TEXT("PlayerWeapon"), TEXT("sword_heavy")) && MindOptions::Set(TEXT("HordeRecord2"), TEXT("6/1/200.0/40")));
	MindBindings::Rebind(TEXT("dash"), EKeys::F);
	const FString Text = MindOptions::Write();
	const TSet<FString> Moved = GetMoved();
	TestEqual(TEXT("seis mudanças"), Moved.Num(), 6);
	MindOptions::Forget();
	TestTrue(TEXT("esqueceu"), GetMoved().IsEmpty() && MindOptions::GetKeys().IsEmpty());
	MindOptions::Read(Text);
	TestTrue(TEXT("o arquivo devolve tudo"), GetMoved().Num() == Moved.Num() && GetMoved().Includes(Moved) && Live.AudioMusic == 0.5f && Live.PlayerClass == EMindHeroClass::Mage && Live.HordeRecord2 == TEXT("6/1/200.0/40"));
	TestTrue(TEXT("inclusive as teclas"), MindOptions::GetKeys().FindRef(TEXT("dash")) == EKeys::F);
	TestEqual(TEXT("e escreve o mesmo"), MindOptions::Write(), Text);

	// mexido à mão, cortado no meio ou de outra versão
	MindOptions::Read(TEXT("AudioMusic=9\nGameShake=-3\nVideoFov=muito\nVideoQuality=77\nbGameBlood=talvez\nPlayerWeapon=colher\nPlayerFocus=sword_1m\nPlayerHair=peruca\nPlayerClass=Padeiro\nInputSensitivity=nan\nHordeDifficulty=-4\n")
		TEXT("Tecla.dash=Gamepad_FaceButton_Left\nTecla.voar=F\nTecla.jump=TeclaQueNaoExiste\nNaoExiste=1\nsem igual\nHordeRecord1=seis/1\n"));
	TestEqual(TEXT("volume dentro do alcance"), Live.AudioMusic, 1.0f);
	TestEqual(TEXT("tremor também"), Live.GameShake, 0.0f);
	TestEqual(TEXT("qualidade também"), Live.VideoQuality, 3);
	TestEqual(TEXT("dificuldade também"), Live.HordeDifficulty, 0);
	const FMindSettingsDefaults& Defaults = MindData::Rules().Settings.Defaults;
	TestTrue(TEXT("o que não se entende fica no padrão"), Live.VideoFov == Defaults.VideoFov && Live.bGameBlood == Defaults.bGameBlood && Live.PlayerClass == Defaults.PlayerClass && Live.InputSensitivity == Defaults.InputSensitivity);
	TestTrue(TEXT("arma e roupa que não existem também"), Live.PlayerWeapon == Defaults.PlayerWeapon && Live.PlayerFocus == Defaults.PlayerFocus && Live.PlayerHair == Defaults.PlayerHair);
	TestTrue(TEXT("teclas sem sentido são ignoradas"), MindOptions::GetKeys().IsEmpty());
	TestFalse(TEXT("recorde ilegível é portão não desafiado"), MindRecords::Get(1).IsSet());
	TestFalse(TEXT("nome desconhecido é recusado"), MindOptions::Set(TEXT("NaoExiste"), TEXT("1")));
	TestFalse(TEXT("e valor de outro tipo também"), MindOptions::Set(TEXT("VideoFov"), TEXT("largo")));

	// restaurar poupa a história do jogador
	MindOptions::Read(Text);
	MindOptions::Restore();
	TestTrue(TEXT("restaurar guarda personagem e recordes, e só eles: ") + Name(GetMoved()), GetMoved().Num() == 3 && GetMoved().Includes({ TEXT("PlayerClass"), TEXT("PlayerWeapon"), TEXT("HordeRecord2") }));
	TestTrue(TEXT("e devolve as teclas de fábrica"), MindOptions::GetKeys().IsEmpty());
	TestEqual(TEXT("metade do controle é um quarto do volume"), MindOptions::GetVolume(0.5), 0.25, 1e-6);
	return true;
}

/** test_opcoes: remapear e restaurar. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindBindTest, "ProjetoMind.Opcoes.Teclas", MindGameTestFlags)
bool FMindBindTest::RunTest(const FString&)
{
	const FFresh Fresh;
	const auto Label = [](const TCHAR* Action) { return MindKeys::GetLabel(FName(Action), false); };
	const auto CountPad = [] { return MindBindings::GetContext().GetMappings().FilterByPredicate([](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Key.IsGamepadKey(); }).Num(); };
	const auto CountKey = [](const FKey& Key) { return MindBindings::GetContext().GetMappings().FilterByPredicate([&](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Key == Key; }).Num(); };
	const int32 Pad = CountPad();
	const int32 All = MindBindings::GetContext().GetMappings().Num();
	TestTrue(TEXT("o controle tem botões"), Pad > 15);
	TestEqual(TEXT("a esquiva nasce no E"), Label(TEXT("dash")), FString(TEXT("E")));
	TestEqual(TEXT("e no B do controle"), MindKeys::GetLabel(TEXT("dash"), true), FString(TEXT("B")));

	MindBindings::Rebind(TEXT("dash"), EKeys::F);
	TestEqual(TEXT("remapear tecla"), Label(TEXT("dash")), FString(TEXT("F")));
	TestTrue(TEXT("o E fica livre"), CountKey(EKeys::E) == 0 && CountKey(EKeys::F) == 1);
	TestTrue(TEXT("o controle não muda"), CountPad() == Pad && MindKeys::GetLabel(TEXT("dash"), true) == TEXT("B"));
	MindBindings::Rebind(TEXT("dash"), EKeys::E);
	TestTrue(TEXT("de volta à de fábrica, não é mais uma troca"), MindOptions::GetKeys().IsEmpty() && CountKey(EKeys::E) == 1);

	MindBindings::Rebind(TEXT("jump"), EKeys::One);
	TestTrue(TEXT("tecla já usada: as duas ações trocam"), Label(TEXT("jump")) == TEXT("1") && MindBindings::GetKey(TEXT("skill_1")) == EKeys::SpaceBar);
	MindBindings::Rebind(TEXT("attack"), EKeys::MiddleMouseButton);
	TestTrue(TEXT("botão do mouse serve"), MindBindings::GetKey(TEXT("attack")) == EKeys::MiddleMouseButton);
	MindBindings::Rebind(TEXT("move_forward"), EKeys::Up);
	MindBindings::Rebind(TEXT("move_left"), EKeys::Left);
	TestTrue(TEXT("andar troca um lado de cada vez"), MindBindings::GetKey(TEXT("move_forward")) == EKeys::Up && MindBindings::GetKey(TEXT("move_left")) == EKeys::Left && MindBindings::GetKey(TEXT("move_back")) == EKeys::S && MindBindings::GetKey(TEXT("move_right")) == EKeys::D);
	TestEqual(TEXT("e as quatro teclas aparecem na lição"), FString::Join(MindKeys::GetMoveLabels(false), TEXT(" ")), FString(TEXT("CIMA ESQUERDA S D")));
	// nenhuma ação sumiu, e nenhuma tecla faz duas coisas
	TSet<FKey> Seen;
	for (const auto& [Action, Text] : MindData::Rules().Settings.Rebindable)
	{
		const FKey Key = MindBindings::GetKey(Action);
		bool bTwice = false;
		Seen.Add(Key, &bTwice);
		TestTrue(Text.ToString() + TEXT(": tem tecla, e só dela"), Key.IsValid() && !bTwice);
	}

	MindOptions::Restore();
	MindBindings::Rebuild();
	TestEqual(TEXT("restaurar controles"), Label(TEXT("dash")), FString(TEXT("E")));
	TestTrue(TEXT("todas de volta"), MindBindings::GetContext().GetMappings().Num() == All && MindBindings::GetKey(TEXT("jump")) == EKeys::SpaceBar && MindBindings::GetKey(TEXT("move_forward")) == EKeys::W);
	TestFalse(TEXT("o Esc é da pausa"), MindBindings::CanUse(EKeys::Escape));
	TestFalse(TEXT("a roda é das armas"), MindBindings::CanUse(EKeys::MouseScrollUp) || MindBindings::CanUse(EKeys::MouseScrollDown));
	TestFalse(TEXT("o controle não se remapeia"), MindBindings::CanUse(EKeys::Gamepad_FaceButton_Bottom));
	return true;
}

/** test_resultado: o que fica guardado de cada portão. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindRecordTest, "ProjetoMind.Opcoes.Recordes", MindGameTestFlags)
bool FMindRecordTest::RunTest(const FString&)
{
	const FFresh Fresh;
	TestFalse(TEXT("nenhum portão desafiado ainda"), MindRecords::Get(1).IsSet());
	MindRecords::Add(1, { 3, false, 80.0, 20 });
	MindRecords::Add(1, { 2, false, 50.0, 40 });
	FMindRecord Best = *MindRecords::Get(1);
	TestTrue(TEXT("perder: vale a onda mais longe e o maior combo"), Best.Waves == 3 && !Best.bWon && Best.Combo == 40);
	TestEqual(TEXT("com o tempo dela"), Best.Seconds, 80.0, 0.01);
	MindRecords::Add(1, { 6, true, 200.0, 10 });
	MindRecords::Add(1, { 6, true, 240.0, 10 });
	MindRecords::Add(1, { 5, false, 20.0, 12 });
	Best = *MindRecords::Get(1);
	TestTrue(TEXT("vencer: guarda o melhor tempo"), Best.bWon && Best.Waves == 6 && Best.Combo == 40);
	TestEqual(TEXT("o de 200 segundos"), Best.Seconds, 200.0, 0.01);
	TestTrue(TEXT("os outros portões continuam sem recorde"), !MindRecords::Get(0) && !MindRecords::Get(2) && !MindRecords::Get(3));
	return true;
}

/** O que as opções de acessibilidade e de ajuda mudam na luta. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindOptionEffectTest, "ProjetoMind.Opcoes.Efeito", MindGameTestFlags)
bool FMindOptionEffectTest::RunTest(const FString&)
{
	const FFresh Fresh;
	FMindArena Arena(*this, 60.0);
	AMindHero& Hero = *Arena.Hero;
	UMindHitStop& Clock = *Arena.World().GetSubsystem<UMindHitStop>();
	UMindFx& Fx = *Arena.World().GetSubsystem<UMindFx>();

	const auto Lose = [&]
	{
		const double Before = Arena.World().GetTimeSeconds();
		Clock.Stop(0.07);
		Arena.Run(0.2);
		return 0.2 - (Arena.World().GetTimeSeconds() - Before);
	};
	Arena.Check(Lose() > 0.05, TEXT("a pausa de impacto vem ligada"));
	MindOptions::Set(TEXT("bGameHitstop"), TEXT("False"));
	Arena.Near(Lose(), 0.0, 0.002, TEXT("desligada, o tempo não para"));

	const double Side = MindMath::YawOf(Arena.AddDummy(FVector(-90.0, -300.0, 0.0)).GetTarget().GetFeet());
	const auto Slash = [&]
	{
		Arena.Reset(FVector::ZeroVector, -90.0);
		Hero.Combat().PressAttack();
		Arena.Step();
		return FMath::Abs(FMath::FindDeltaAngleDegrees(Hero.GetActorRotation().Yaw, Side));
	};
	Arena.Near(Slash(), 0.0, 3.0, TEXT("a ajuda de mira vira o golpe para o boneco"));
	MindOptions::Set(TEXT("bGameAimAssist"), TEXT("False"));
	Arena.Near(Slash(), FMath::Abs(FMath::FindDeltaAngleDegrees(-90.0, Side)), 0.5, TEXT("desligada, o golpe segue a câmera"));

	const auto Bleed = [&]
	{
		Fx.Clear();
		Arena.Run(0.1);
		const int32 Before = Fx.CountActive();
		Fx.Mark(EMindMark::Blood, FVector(200.0, 0.0, 0.0), 60.0, FLinearColor::Red, 5.0, 0.2);
		return Fx.CountActive() - Before;
	};
	TestEqual(TEXT("o sangue mancha o chão"), Bleed(), 1);
	MindOptions::Set(TEXT("bGameBlood"), TEXT("False"));
	TestEqual(TEXT("desligado, não mancha"), Bleed(), 0);
	return true;
}

#endif
