#include "Core/MindVideo.h"

#include "Core/MindOptions.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "LegacyScreenPercentageDriver.h"
#include "Misc/ConfigCacheIni.h"
#include "ProjetoMindUE.h"
#include "RHIGlobals.h"
#include "RHIStats.h"
#include "SceneUtils.h"

namespace
{
	constexpr float Percent = 100.0f;
	/** A resolução dinâmica desce no máximo até esta parte da escolhida. */
	constexpr float LowestShare = 0.55f;
	const FIntPoint WindowSize(1600, 900);

	/** Medida da placa: quadros para a imagem assentar e quadros na conta. */
	constexpr int32 RestFrames = 45;
	constexpr int32 CountFrames = 30;
	/**
	 * Tempo da primeira tela, em ms, acima do qual a qualidade desce um nível. A luta mais cheia pesa 1,25 vez isto, e 1,33 nos piores
	 * quadros: tem de caber em 16,7 ms. Com a resolução dinâmica, cabe com a imagem 3D a 85% do tamanho.
	 */
	constexpr double FixedLimit = 12.5;
	constexpr double DynamicLimit = 15.0;

	bool IsOurs() { return FPlatformProperties::RequiresCookedData() && UGameUserSettings::GetGameUserSettings(); }

	void SetVariable(const TCHAR* Name, double Value)
	{
		IConsoleManager::Get().FindConsoleVariable(Name)->Set(static_cast<float>(Value), ECVF_SetByProjectSetting);
	}

	void LimitDynamicResolution(const UGameUserSettings& Settings)
	{
		const float Chosen = Settings.ScalabilityQuality.ResolutionQuality;
		SetVariable(TEXT("r.DynamicRes.MaxScreenPercentage"), Chosen);
		SetVariable(TEXT("r.DynamicRes.MinScreenPercentage"), Chosen * LowestShare);
		SetVariable(TEXT("r.DynamicRes.FrameTimeBudget"), MindVideo::GetGoal(Settings.GetFrameRateLimit()));
	}

	double CountPixels()
	{
		FVector2D Screen(1920.0, 1080.0);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(Screen);
		}
		return FMath::Max(Screen.X * Screen.Y, 1.0);
	}

	/** Só o que interessa ao vídeo: mexer no volume não refaz a imagem. */
	FString Sign(const FMindSettingsDefaults& Options)
	{
		return FString::Printf(TEXT("%d %d %d %d %d %.3f"), MindVideo::GetLevel(), Options.bVideoFullscreen, Options.bVideoVsync, Options.VideoFpsLimit, Options.bVideoDynamicResolution,
			MindVideo::GetLargestScale(Options.VideoRenderScale, Options.VideoQuality, MindVideo::GetLevel(), CountPixels()));
	}

	struct FMindTuning
	{
		int32 Frames = 0;
		double Total = 0.0;
		bool bRunning = false;
	};
	FMindTuning Tuning;
	FString Applied;
	FDelegateHandle Following;

	/** A versão anterior guardava o vídeo só no arquivo da Unreal: o que foi escolhido lá continua valendo. */
	void Inherit(const UGameUserSettings& Settings)
	{
		bool bChosen = false;
		GConfig->GetBool(TEXT("ProjetoMind.Video"), TEXT("bPadroesAplicados"), bChosen, GGameUserSettingsIni);
		if (bChosen)
		{
			MindOptions::Change([&](FMindSettingsDefaults& Options)
			{
				Options.VideoRenderScale = Settings.ScalabilityQuality.ResolutionQuality / Percent;
				Options.bVideoVsync = Settings.IsVSyncEnabled();
				Options.bVideoFullscreen = Settings.GetFullscreenMode() != EWindowMode::Windowed;
			});
		}
	}
}

void MindVideo::Start(bool bFirstTime)
{
	if (!IsOurs())
	{
		return;
	}
	UGameUserSettings& Settings = *UGameUserSettings::GetGameUserSettings();
	if (!MindOptions::IsKept())
	{
		// ensaio: vale o que já está ligado, e a janela é a de quem mandou ensaiar
		MindOptions::Change([&](FMindSettingsDefaults& Options)
		{
			Options.VideoRenderScale = Settings.ScalabilityQuality.ResolutionQuality / Percent;
			Options.bVideoVsync = Settings.IsVSyncEnabled();
			Options.VideoFpsLimit = FMath::RoundToInt32(Settings.GetFrameRateLimit());
			Options.bVideoDynamicResolution = Settings.IsDynamicResolutionEnabled();
		});
		LimitDynamicResolution(Settings);
		return;
	}
	if (!Following.IsValid())
	{
		Following = MindOptions::OnChanged().AddStatic(&MindVideo::Apply);
	}
	if (bFirstTime)
	{
		Inherit(Settings);
	}
	Applied.Reset();
	Apply();
}

void MindVideo::Apply()
{
	const FMindSettingsDefaults& Options = MindOptions::Get();
	if (!IsOurs() || Tuning.bRunning || Sign(Options) == Applied)
	{
		return;
	}
	UGameUserSettings& Settings = *UGameUserSettings::GetGameUserSettings();
	const EWindowMode::Type Mode = Options.bVideoFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
	const bool bNewWindow = Settings.GetFullscreenMode() != Mode || Settings.GetLastConfirmedFullscreenMode() != Mode;
	if (bNewWindow && MindOptions::IsKept())
	{
		Settings.SetFullscreenMode(Mode);
		Settings.SetScreenResolution(Options.bVideoFullscreen ? Settings.GetDesktopResolution() : WindowSize);
		Settings.ApplyResolutionSettings(false);
	}
	Settings.SetOverallScalabilityLevel(GetLevel());
	// na Baixa, o antisserrilhado mais leve, que a Unreal não deixa pôr na tabela de níveis: 0,6 ms a menos numa RTX 5060, e o dobro ou o triplo numa placa de entrada
	SetVariable(TEXT("r.AntiAliasingMethod"), GetLevel() == 0 ? AAM_TemporalAA : AAM_TSR);
	Settings.ScalabilityQuality.ResolutionQuality = GetLargestScale(Options.VideoRenderScale, Options.VideoQuality, GetLevel(), CountPixels()) * Percent;
	Settings.SetVSyncEnabled(Options.bVideoVsync);
	Settings.SetFrameRateLimit(Options.VideoFpsLimit);
	Settings.SetDynamicResolutionEnabled(Options.bVideoDynamicResolution);
	Settings.ApplyNonResolutionSettings();
	LimitDynamicResolution(Settings);
	if (MindOptions::IsKept())
	{
		// a janela já abre do jeito certo na próxima vez
		Settings.SaveSettings();
	}
	Applied = Sign(Options);
}

void MindVideo::ToggleFullscreen()
{
	MindOptions::Change([](FMindSettingsDefaults& Options) { Options.bVideoFullscreen = !Options.bVideoFullscreen; });
	MindOptions::Save();
}

int32 MindVideo::GetLevel()
{
	const FMindSettingsDefaults& Options = MindOptions::Get();
	return Options.VideoQuality >= 0 ? Options.VideoQuality : Options.VideoAutoLevel >= 0 ? Options.VideoAutoLevel : Highest;
}

bool MindVideo::Tune()
{
	const FMindSettingsDefaults& Options = MindOptions::Get();
	if (!Tuning.bRunning)
	{
		if (!IsOurs() || !MindOptions::IsKept() || Options.VideoQuality >= 0 || (Options.VideoAutoLevel >= 0 && Options.VideoAutoAdapter == GRHIAdapterName))
		{
			return true;
		}
		MindOptions::Change([](FMindSettingsDefaults& Now) { Now.VideoAutoLevel = Highest; });
		Apply();
		// a conta é da imagem inteira, sem a resolução dinâmica esconder o peso
		UGameUserSettings::GetGameUserSettings()->SetDynamicResolutionEnabled(false);
		UGameUserSettings::GetGameUserSettings()->ApplyNonResolutionSettings();
		Tuning = { 0, 0.0, true };
		return false;
	}
	if (++Tuning.Frames <= RestFrames)
	{
		return false;
	}
	Tuning.Total += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	if (Tuning.Frames < RestFrames + CountFrames)
	{
		return false;
	}
	const double Average = Tuning.Total / CountFrames;
	const int32 Level = Options.VideoAutoLevel;
	const bool bHeavy = Average > (Options.bVideoDynamicResolution ? DynamicLimit : FixedLimit);
	UE_LOGF(LogMind, Log, "Qualidade automática: nível %d em %.1f ms na %ls", Level, Average, *GRHIAdapterName);
	Tuning = {};
	MindOptions::Change([&](FMindSettingsDefaults& Now)
	{
		Now.VideoAutoLevel = bHeavy ? FMath::Max(Level - 1, 0) : Level;
		Now.VideoAutoAdapter = GRHIAdapterName;
	});
	Applied.Reset();
	Apply();
	if (!bHeavy || Level <= 1)
	{
		MindOptions::Save();
		return true;
	}
	// mede de novo, um nível abaixo
	UGameUserSettings::GetGameUserSettings()->SetDynamicResolutionEnabled(false);
	UGameUserSettings::GetGameUserSettings()->ApplyNonResolutionSettings();
	Tuning.bRunning = true;
	return false;
}

double MindVideo::GetImageScale()
{
	FDynamicResolutionStateInfos Dynamic;
	GEngine->GetDynamicResolutionCurrentStateInfos(Dynamic);
	if (Dynamic.Status == EDynamicResolutionStatus::Enabled)
	{
		return Dynamic.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction];
	}
	FStaticResolutionFractionHeuristic Fixed;
	Fixed.Settings.PullRunTimeRenderingSettings(EViewStatusForScreenPercentage::Desktop);
	Fixed.TotalDisplayedPixelCount = static_cast<int32>(CountPixels());
	return Fixed.ResolveResolutionFraction();
}

double MindVideo::GetLargestScale(double Chosen, int32 Quality, int32 Level, double Pixels)
{
	if (Quality >= 0)
	{
		return Chosen;
	}
	const double Budget = MindData::Rules().Settings.PixelBudget[Level];
	return FMath::Min(Chosen, FMath::Clamp(FMath::Sqrt(Budget / Pixels), 0.5, 1.0));
}

double MindVideo::GetGoal(double FpsLimit)
{
	constexpr double GoalFps = 60.0;
	return 1000.0 / (FpsLimit > 0.0 ? FMath::Min(FpsLimit, GoalFps) : GoalFps);
}
