#include "Audio/MindAudio.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Core/MindOptions.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundEffectSubmix.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

namespace
{
	/** A Godot soma até 3 dB em quem está perto. A Unreal não passa do volume cheio, então a folga entra no volume. */
	constexpr double Boost = 3.0;

	/** Volume cheio até `Full` cm e metade a cada dobro da distância; além de `Silence` não se ouve. */
	USoundAttenuation* MakeAttenuation(UObject* Outer, double Full, double Silence)
	{
		USoundAttenuation* Result = NewObject<USoundAttenuation>(Outer);
		FSoundAttenuationSettings& Settings = Result->Attenuation;
		Settings.bAttenuate = true;
		Settings.bSpatialize = true;
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector::ZeroVector;
		Settings.FalloffDistance = Silence;
		Settings.DistanceAlgorithm = EAttenuationDistanceModel::Custom;
		FRichCurve& Curve = *Settings.CustomAttenuationCurve.GetRichCurve();
		const double Near = Full * FMath::Pow(10.0, -Boost / 20.0);
		for (double Distance = Near; Distance < Silence * 0.9; Distance *= 1.25)
		{
			Curve.AddKey(Distance / Silence, Near / Distance);
		}
		Curve.AddKey(1.0f, 0.0f);
		// longe, o ar come os agudos
		Settings.bAttenuateWithLPF = true;
		Settings.LPFRadiusMin = 900.0f;
		Settings.LPFRadiusMax = Silence;
		Settings.LPFFrequencyAtMin = 20000.0f;
		Settings.LPFFrequencyAtMax = 5200.0f;
		// quem está colado ao ouvido não salta de um lado para o outro
		Settings.NonSpatializedRadiusStart = 250.0f;
		Settings.NonSpatializedRadiusEnd = 80.0f;
		return Result;
	}
}

void UMindAudio::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	Far = MakeAttenuation(this, 700.0, 7000.0);
	Close = MakeAttenuation(this, 260.0, 1800.0);
	Wide = MakeAttenuation(this, 500.0, 3400.0);
	if (World.GetAudioDevice())
	{
		UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(this, MindData::Catalog(TEXT("Sounds")).Find<USoundEffectSubmixPreset>(TEXT("limiter")));
		Following = MindOptions::OnChanged().AddUObject(this, &UMindAudio::SetVolumes);
		SetVolumes();
	}
}

void UMindAudio::Deinitialize()
{
	MindOptions::OnChanged().Remove(Following);
	Super::Deinitialize();
}

void UMindAudio::SetVolumes() const
{
	const FMindSettingsDefaults& Options = MindOptions::Get();
	// os sons da interface acompanham os efeitos
	const TPair<const TCHAR*, float> Channels[] = { { TEXT("submix_Musica"), Options.AudioMusic }, { TEXT("submix_Ambiente"), Options.AudioAmbience }, { TEXT("submix_Efeitos"), Options.AudioSfx }, { TEXT("submix_Interface"), Options.AudioSfx } };
	for (const auto& [Channel, Slider] : Channels)
	{
		MindData::Catalog(TEXT("Sounds")).Find<USoundSubmix>(Channel)->SetSubmixOutputVolume(this, MindOptions::GetVolume(Options.AudioMaster) * MindOptions::GetVolume(Slider));
	}
}

bool UMindAudio::PlayAt(FName Id, const FVector& At, double Volume, double Pitch)
{
	return Start(Id, &At, Volume, Pitch);
}

bool UMindAudio::Play(FName Id, double Volume, double Pitch)
{
	return Start(Id, nullptr, Volume, Pitch);
}

bool UMindAudio::Start(FName Id, const FVector* At, double Volume, double Pitch)
{
	const FMindSound* Sound = MindData::Rules().Sound.Bank.Find(Id);
	if (!ensureMsgf(Sound, TEXT("som desconhecido: %s"), *Id.ToString()))
	{
		return false;
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	FRecent& Last = Recent.FindOrAdd(Id);
	if (Now - Last.Time < Sound->MinInterval || CountVoices(Id) >= Sound->Voices)
	{
		return false;
	}
	int32 Variation = FMath::RandRange(1, Sound->Variations);
	if (Variation == Last.Variation && Sound->Variations > 1)
	{
		Variation = Variation % Sound->Variations + 1;
	}
	Last = { Now, Variation };
	Voices.RemoveAll([&](const FVoice& Voice) { return Now >= Voice.Until; });

	USoundWave* Wave = MindData::Catalog(TEXT("Sounds")).Find<USoundWave>(*FString::Printf(TEXT("%s_%d"), *Id.ToString(), Variation));
	const float Gain = FMath::Pow(10.0, (Sound->Volume + Volume + (At ? Boost : 0.0)) / 20.0);
	const float Tone = FMath::Max(0.1, Pitch * (1.0 + FMath::FRandRange(-1.0, 1.0) * Sound->PitchVariation));
	FVoice& Voice = Voices.AddDefaulted_GetRef();
	Voice.Id = Id;
	Voice.Until = Now + Wave->Duration / Tone;
	Voice.Sound = At ? UGameplayStatics::SpawnSoundAtLocation(this, Wave, *At, FRotator::ZeroRotator, Gain, Tone, 0.0f, Far) : UGameplayStatics::SpawnSound2D(this, Wave, Gain, Tone);
	return true;
}

UAudioComponent* UMindAudio::Loop(FName Id, double Volume, const FVector* At, bool bWide)
{
	USoundWave* Wave = MindData::Catalog(TEXT("Sounds")).Find<USoundWave>(Id);
	const float Gain = FMath::Pow(10.0, (Volume + (At ? Boost : 0.0)) / 20.0);
	// cada fogueira começa num ponto do som: juntas, não soam como uma só
	const float From = At ? FMath::FRandRange(0.0f, Wave->Duration * 0.9f) : 0.0f;
	return At ? UGameplayStatics::SpawnSoundAtLocation(this, Wave, *At, FRotator::ZeroRotator, Gain, 1.0f, From, bWide ? Wide : Close, nullptr, false) : UGameplayStatics::SpawnSound2D(this, Wave, Gain, 1.0f, From, nullptr, false, false);
}

void UMindAudio::StopAll()
{
	for (const FVoice& Voice : Voices)
	{
		if (Voice.Sound.IsValid())
		{
			Voice.Sound->Stop();
		}
	}
	Voices.Reset();
}

int32 UMindAudio::CountVoices(FName Id) const
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	int32 Count = 0;
	for (const FVoice& Voice : Voices)
	{
		Count += Voice.Id == Id && Now < Voice.Until;
	}
	return Count;
}
