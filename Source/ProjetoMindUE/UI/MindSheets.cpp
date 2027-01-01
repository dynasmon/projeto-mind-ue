#include "UI/MindSheets.h"

#include "Core/MindOptions.h"
#include "Core/MindVideo.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Player/MindBindings.h"
#include "UI/MindKeys.h"

namespace
{
	using FOptions = FMindSettingsDefaults;

	const int32 FpsLimits[] = { 0, 30, 60, 120, 144, 240 };

	FMindMenuItem Line(const TCHAR* Label, FMindRow&& Row)
	{
		return { .Choice = EMindChoice::Row, .Label = Label, .Row = MakeShared<FMindRow>(MoveTemp(Row)) };
	}

	FMindMenuItem Toggle(bool FOptions::* Field, const TCHAR* Label, const TCHAR* Hint = TEXT(""))
	{
		return Line(Label, { .Kind = EMindSettingKind::Toggle, .Hint = Hint, .Read = [Field] { return MindOptions::Get().*Field ? 1.0 : 0.0; },
			.Write = [Field](double Value) { MindOptions::Change([&](FOptions& Options) { Options.*Field = Value > 0.5; }); } });
	}

	FMindMenuItem Slider(float FOptions::* Field, const TCHAR* Label, double Least, double Most, double Step, FString (*Show)(double), const TCHAR* Hint = TEXT(""))
	{
		return Line(Label, { .Kind = EMindSettingKind::Slider, .Hint = Hint, .Least = Least, .Most = Most, .Step = Step, .Read = [Field] { return static_cast<double>(MindOptions::Get().*Field); },
			.Write = [Field](double Value) { MindOptions::Change([&](FOptions& Options) { Options.*Field = Value; }); }, .Show = [Field, Show] { return Show(MindOptions::Get().*Field); } });
	}

	FString Degrees(double Value) { return FString::Printf(TEXT("%d°"), FMath::RoundToInt32(Value)); }

	TArray<FMindMenuItem> MakeVideo()
	{
		const TArray<FText>& Levels = MindData::Rules().Settings.QualityNames;
		TArray<FString> Names = { FString::Printf(TEXT("Automática (%s)"), *Levels[MindOptions::Get().VideoAutoLevel >= 0 ? MindOptions::Get().VideoAutoLevel : MindVideo::Highest].ToString()) };
		for (const FText& Level : Levels)
		{
			Names.Add(Level.ToString());
		}
		TArray<FString> Limits;
		for (const int32 Limit : FpsLimits)
		{
			Limits.Add(Limit > 0 ? FString::FromInt(Limit) : FString(TEXT("Sem limite")));
		}
		return {
			Line(TEXT("Qualidade gráfica"), { .Kind = EMindSettingKind::Choice, .Hint = TEXT("Sombras, reflexos, luz indireta, névoa e efeitos. Automática escolhe pela placa de vídeo."), .Names = Names, .Read = [] { return MindOptions::Get().VideoQuality + 1.0; },
				.Write = [](double Value) { MindOptions::Change([&](FOptions& Options) { Options.VideoQuality = FMath::RoundToInt32(Value) - 1; }); } }),
			Slider(&FOptions::VideoRenderScale, TEXT("Resolução 3D"), 0.5, 1.0, 0.05, MindSheets::Percent, TEXT("Abaixo de 100% a imagem é ampliada com TSR; a interface continua nítida.")),
			Toggle(&FOptions::bVideoDynamicResolution, TEXT("Resolução dinâmica"), TEXT("Reduz a resolução 3D sozinha para manter 60 FPS nos momentos pesados.")),
			Toggle(&FOptions::bVideoFullscreen, TEXT("Tela cheia"), TEXT("Atalho: F11.")),
			Toggle(&FOptions::bVideoVsync, TEXT("Sincronização vertical"), TEXT("Evita cortes na imagem.")),
			Line(TEXT("Limite de FPS"), { .Kind = EMindSettingKind::Choice, .Hint = TEXT("Limitar economiza energia em notebooks."), .Names = Limits, .Read = [] { return static_cast<double>(FMath::Max(0, MakeArrayView(FpsLimits).Find(MindOptions::Get().VideoFpsLimit))); },
				.Write = [](double Value) { MindOptions::Change([&](FOptions& Options) { Options.VideoFpsLimit = FpsLimits[FMath::RoundToInt32(Value)]; }); } }),
			Slider(&FOptions::VideoFov, TEXT("Campo de visão"), 50.0, 90.0, 1.0, Degrees, TEXT("Padrão: 62°.")),
			Slider(&FOptions::VideoBrightness, TEXT("Brilho"), 0.7, 1.5, 0.05, MindSheets::Percent, TEXT("Ajuste até enxergar os detalhes da catedral sem lavar a noite.")),
			Toggle(&FOptions::bVideoShowFps, TEXT("Mostrar desempenho"), TEXT("FPS e tempo de quadro no canto da tela. Atalho: F3.")) };
	}

	TArray<FMindMenuItem> MakeAudio()
	{
		return {
			Slider(&FOptions::AudioMaster, TEXT("Volume geral"), 0.0, 1.0, 0.05, MindSheets::Percent),
			Slider(&FOptions::AudioMusic, TEXT("Música"), 0.0, 1.0, 0.05, MindSheets::Percent, TEXT("Começa lenta e vira rock cada vez mais pesado conforme o combo e o estilo sobem.")),
			Slider(&FOptions::AudioSfx, TEXT("Efeitos"), 0.0, 1.0, 0.05, MindSheets::Percent),
			Slider(&FOptions::AudioAmbience, TEXT("Ambiente"), 0.0, 1.0, 0.05, MindSheets::Percent, TEXT("Chuva, fogo e trovões.")) };
	}

	TArray<FMindMenuItem> MakeControls()
	{
		TArray<FMindMenuItem> Items = {
			Slider(&FOptions::InputSensitivity, TEXT("Sensibilidade"), 0.2, 3.0, 0.05, MindSheets::Percent, TEXT("Vale para mouse e controle.")),
			Toggle(&FOptions::bInputInvertY, TEXT("Inverter eixo vertical")),
			Toggle(&FOptions::bInputVibration, TEXT("Vibração do controle")) };
		for (const auto& [Action, Label] : MindData::Rules().Settings.Rebindable)
		{
			Items.Add(Line(*Label.ToString(), { .Kind = EMindSettingKind::Bind, .Hint = TEXT("Enter ou clique para trocar. Esc cancela."), .Show = [Action] { return MindKeys::GetLabel(MindBindings::GetKey(Action)); },
				.Bind = [Action](const FKey& Key) { MindBindings::Rebind(Action, Key); } }));
		}
		return Items;
	}

	TArray<FMindMenuItem> MakeGame()
	{
		return {
			Toggle(&FOptions::bGameTraining, TEXT("Lista de treino"), TEXT("Mostra as lições no canto da tela.")),
			Toggle(&FOptions::bGameAimAssist, TEXT("Ajuda de mira nos golpes"), TEXT("Vira o personagem até 40° para o alvo mais próximo da câmera.")),
			Toggle(&FOptions::bGameDamageNumbers, TEXT("Números de dano")),
			Toggle(&FOptions::bGameBlood, TEXT("Sangue"), TEXT("Desligado, os golpes soltam sombra em vez de sangue.")),
			Toggle(&FOptions::bGameHitstop, TEXT("Pausa de impacto"), TEXT("Congela a ação por alguns centésimos em golpes fortes.")),
			Slider(&FOptions::GameShake, TEXT("Tremor de câmera"), 0.0, 1.5, 0.1, MindSheets::Percent, TEXT("Zero desliga por completo.")),
			Toggle(&FOptions::bGameScreenFx, TEXT("Efeitos de tela"), TEXT("Aberração cromática, linhas de velocidade e a tela que se estilhaça nos especiais.")),
			Toggle(&FOptions::bGameFlashes, TEXT("Relâmpagos fortes"), TEXT("Desligue se tiver sensibilidade à luz.")) };
	}
}

FString MindSheets::Percent(double Value)
{
	return FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(Value * 100.0));
}

TArray<FString> MindSheets::GetOptionTabs()
{
	return { TEXT("Vídeo"), TEXT("Som"), TEXT("Controles"), TEXT("Jogo") };
}

TArray<FMindMenuItem> MindSheets::MakeOptions(int32 Tab)
{
	TArray<FMindMenuItem> Items = Tab == 0 ? MakeVideo() : Tab == 1 ? MakeAudio() : Tab == 2 ? MakeControls() : MakeGame();
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		Items[I].Line = I;
	}
	const int32 Foot = Items.Num();
	Items.Add({ EMindChoice::Back, TEXT("Voltar"), 0, Foot });
	Items.Add({ EMindChoice::Restore, TEXT("Restaurar padrão"), 0, Foot });
	return Items;
}

TArray<FMindMenuItem> MindSheets::MakeCredits()
{
	return { { EMindChoice::Back, TEXT("Voltar") } };
}

TArray<FMindCreditLine> MindSheets::GetCredits()
{
	TArray<FMindCreditLine> Lines = MindData::Rules().Credits.Text;
	// o que falava da Godot; o aviso da Epic é pedido pela licença da Unreal
	Lines[1].Text = INVTEXT("Demo de ação em terceira pessoa, refeita na Unreal Engine 5 a partir da versão em Godot e do protótipo original em Three.js.");
	Lines.Last().Text = INVTEXT("Projeto Mind uses the Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.");
	Lines.Add({ FString(), INVTEXT("Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.") });
	Lines.Add({ FString(), INVTEXT("Blender (GPL, usado só como ferramenta)") });
	return Lines;
}
