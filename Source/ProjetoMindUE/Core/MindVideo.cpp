#include "Core/MindVideo.h"

#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "LegacyScreenPercentageDriver.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	constexpr float FullImage = 100.0f;
	constexpr float LightImage = 70.0f;
	/** A resolução dinâmica desce no máximo até esta parte da escolhida. */
	constexpr float LowestShare = 0.55f;

	void SetVariable(const TCHAR* Name, double Value)
	{
		IConsoleManager::Get().FindConsoleVariable(Name)->Set(static_cast<float>(Value), ECVF_SetByGameSetting);
	}

	void LimitDynamicResolution(const UGameUserSettings& Settings)
	{
		const float Chosen = Settings.ScalabilityQuality.ResolutionQuality;
		SetVariable(TEXT("r.DynamicRes.MaxScreenPercentage"), Chosen);
		SetVariable(TEXT("r.DynamicRes.MinScreenPercentage"), Chosen * LowestShare);
		SetVariable(TEXT("r.DynamicRes.FrameTimeBudget"), MindVideo::GetGoal(Settings.GetFrameRateLimit()));
	}

	void UseDefaults(UGameUserSettings& Settings)
	{
		const FMindSettingsDefaults& Defaults = MindData::Rules().Settings.Defaults;
		Settings.SetFullscreenMode(Defaults.bVideoFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		Settings.SetVSyncEnabled(Defaults.bVideoVsync);
		Settings.SetFrameRateLimit(Defaults.VideoFpsLimit);
		Settings.SetDynamicResolutionEnabled(Defaults.bVideoDynamicResolution);
		Settings.ScalabilityQuality.ResolutionQuality = Defaults.VideoRenderScale * FullImage;
		Settings.ApplySettings(true);
	}
}

void MindVideo::Start()
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (!FPlatformProperties::RequiresCookedData() || !Settings)
	{
		return;
	}
	const TCHAR* Section = TEXT("ProjetoMind.Video");
	const TCHAR* Done = TEXT("bPadroesAplicados");
	bool bDone = false;
	GConfig->GetBool(Section, Done, bDone, GGameUserSettingsIni);
	if (!bDone)
	{
		UseDefaults(*Settings);
		GConfig->SetBool(Section, Done, true, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	LimitDynamicResolution(*Settings);
}

void MindVideo::ToggleFullscreen()
{
	if (UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings())
	{
		const bool bWindowed = Settings->GetFullscreenMode() == EWindowMode::Windowed;
		Settings->SetFullscreenMode(bWindowed ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		Settings->SetScreenResolution(bWindowed ? Settings->GetDesktopResolution() : FIntPoint(1600, 900));
		Settings->ApplyResolutionSettings(false);
		Settings->SaveSettings();
	}
}

void MindVideo::ToggleLightImage()
{
	if (UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings())
	{
		float& Chosen = Settings->ScalabilityQuality.ResolutionQuality;
		Chosen = Chosen == LightImage ? FullImage : LightImage;
		Settings->ApplyNonResolutionSettings();
		LimitDynamicResolution(*Settings);
		Settings->SaveSettings();
	}
}

double MindVideo::GetImageScale()
{
	FDynamicResolutionStateInfos Dynamic;
	GEngine->GetDynamicResolutionCurrentStateInfos(Dynamic);
	if (Dynamic.Status == EDynamicResolutionStatus::Enabled)
	{
		return Dynamic.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction];
	}
	FVector2D Screen;
	GEngine->GameViewport->GetViewportSize(Screen);
	FStaticResolutionFractionHeuristic Fixed;
	Fixed.Settings.PullRunTimeRenderingSettings(EViewStatusForScreenPercentage::Desktop);
	Fixed.TotalDisplayedPixelCount = static_cast<int32>(Screen.X * Screen.Y);
	return Fixed.ResolveResolutionFraction();
}

double MindVideo::GetGoal(double FpsLimit)
{
	constexpr double GoalFps = 60.0;
	return 1000.0 / (FpsLimit > 0.0 ? FMath::Min(FpsLimit, GoalFps) : GoalFps);
}
