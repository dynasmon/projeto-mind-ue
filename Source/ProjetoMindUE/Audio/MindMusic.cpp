#include "Audio/MindMusic.h"

#include "Audio/MindAudio.h"
#include "Combat/MindCombat.h"
#include "Components/AudioComponent.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindScore.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "MetasoundOutputSubsystem.h"
#include "MetasoundTime.h"
#include "Player/MindHero.h"
#include "Sound/SoundMix.h"
#include "Sound/SoundWave.h"

namespace
{
	const FName MenuTrack(TEXT("menu"));
	const FName FightTrack(TEXT("combo"));
	/** Segundos até a música nova chegar ao volume dela. */
	constexpr double MenuFade = 2.5;
	constexpr double FightFade = 2.0;
	/** De onde ela sobe e até onde a antiga desce, em dB. A antiga demora um pouco mais. */
	constexpr double Hidden = -40.0;
	constexpr double Gone = -60.0;
	constexpr double LeaveStretch = 1.2;
	/** Do relógio lido até o som novo sair da mesa passam uns 30 ms, medidos na gravação da saída: o maestro se adianta nisso, e o impacto cai em cima da batida. */
	constexpr double Lead = 0.03;
	/** Deste nível em diante, quem chega são os pratos, o bumbo e o subgrave. */
	constexpr int32 HeavyLevel = 3;

	double ToGain(double Decibels)
	{
		return FMath::Pow(10.0, Decibels / 20.0);
	}
}

void UMindMusic::Follow(const AMindHero& InHero)
{
	Hero = &InHero;
	Door = MindData::Catalog(TEXT("Sounds")).Find<USoundMix>(TEXT("porta"));
	Duration = MindData::Catalog(TEXT("Sounds")).Find<USoundWave>(TEXT("combo_0"))->Duration;
	Conductor.OnSurged.BindWeakLambda(this, [this](int32 Level)
	{
		GetWorld()->GetSubsystem<UMindAudio>()->Play(Level < HeavyLevel ? TEXT("swell") : TEXT("surge"));
	});
	UMindMatch& Match = UMindMatch::Get(*GetWorld());
	Match.OnScene.AddUObject(this, &UMindMusic::HandleScene);
	// quem abre direto na praça só ganha música quando a cortina sobe
	GetWorld()->GetSubsystem<UMindLoading>()->OnOver.AddWeakLambda(this, [this, &Match]
	{
		if (Playing.IsNone())
		{
			HandleScene(Match.GetScene());
		}
	});
}

void UMindMusic::HandleScene(EMindScene Scene)
{
	if (Scene == EMindScene::Menu)
	{
		Play(MenuTrack, MenuFade);
	}
	else if (Scene != EMindScene::Result && Playing == FightTrack)
	{
		Conductor.Relax();
	}
	else if (Scene != EMindScene::Result)
	{
		Play(FightTrack, FightFade);
	}
}

void UMindMusic::Play(FName Id, double Fade)
{
	if (Id == Playing)
	{
		return;
	}
	Playing = Id;
	FMindMusicVoice& Old = Voices[Current];
	Old = { Old.Sound, Old.Volume, Gone, Old.Volume, 0.0, Fade * LeaveStretch, true };
	if (Id.IsNone())
	{
		return;
	}
	Current = 1 - Current;
	FMindMusicVoice& New = Voices[Current];
	if (New.Sound)
	{
		New.Sound->Stop();
	}
	New = { nullptr, Hidden, MindData::Rules().Sound.Music[Id], Hidden, 0.0, Fade, false };
	New.Sound = UGameplayStatics::SpawnSound2D(this, MindData::Catalog(TEXT("Sounds")).Find<USoundBase>(Id), ToGain(Hidden), 1.0f, 0.0f, nullptr, false, false);
	if (Id == FightTrack)
	{
		Conductor.Reset();
		Sent.Reset();
		Clock = Position = Counted = 0.0;
		if (New.Sound)
		{
			GetWorld()->GetSubsystem<UMetaSoundOutputSubsystem>()->WatchOutput(New.Sound, TEXT("Posicao"), FOnMetasoundOutputValueChangedNative::CreateUObject(this, &UMindMusic::HandlePosition));
		}
		Send();
	}
}

void UMindMusic::Muffle(bool bOn)
{
	if (bOn != bMuffled && Door)
	{
		bMuffled = bOn;
		bOn ? UGameplayStatics::PushSoundMixModifier(this, Door) : UGameplayStatics::PopSoundMixModifier(this, Door);
	}
}

int32 UMindMusic::GetLevel() const
{
	return Playing == FightTrack ? Conductor.GetLevel() : 0;
}

double UMindMusic::GetPulse() const
{
	const FMindConductorRules& Rules = MindData::Rules().Conductor;
	return Playing == FightTrack ? FMath::Exp(-8.0 * FMath::Frac(Clock / Rules.Beat)) * Conductor.GetLevel() / (Rules.Levels - 1.0) : 0.0;
}

void UMindMusic::HandlePosition(FName, const FMetaSoundOutput& Output)
{
	Metasound::FTime Time;
	if (Output.Get(Time))
	{
		Position = Time.GetSeconds();
	}
}

void UMindMusic::AdvanceFades(double Real)
{
	for (FMindMusicVoice& Voice : Voices)
	{
		if (Voice.Age >= Voice.Length)
		{
			continue;
		}
		Voice.Age += Real;
		const double Way = FMath::Min(1.0, Voice.Age / Voice.Length);
		// a nova chega depressa e assenta; a antiga demora a ceder
		Voice.Volume = FMath::Lerp(Voice.From, Voice.To, Voice.bLeaving ? FMath::Cube(Way) : 1.0 - FMath::Cube(1.0 - Way));
		if (!Voice.Sound)
		{
			continue;
		}
		if (Way >= 1.0 && Voice.bLeaving)
		{
			Voice.Sound->Stop();
			Voice.Sound = nullptr;
		}
		else
		{
			Voice.Sound->SetVolumeMultiplier(ToGain(Voice.Volume));
		}
	}
}

void UMindMusic::AdvanceClock(double Real)
{
	if (!Voices[Current].Sound)
	{
		// sem aparelho de som, a música anda pelo relógio do jogo
		Clock += Real;
		return;
	}
	const double Passed = FMath::Fmod(Position - Counted + Duration, Duration);
	// um recuo minúsculo não conta como uma volta inteira
	if (Passed < Duration * 0.5)
	{
		Clock += Passed;
		Counted = Position;
	}
}

void UMindMusic::Send()
{
	UAudioComponent* Sound = Voices[Current].Sound;
	Sent.SetNumZeroed(Conductor.GetParts().Num());
	for (int32 I = 0; I < Sent.Num(); ++I)
	{
		const double Volume = Conductor.GetVolume(I);
		if (Sound && Volume != Sent[I])
		{
			Sound->SetFloatParameter(*FString::Printf(TEXT("Volume%d"), I), Volume);
		}
		Sent[I] = Volume;
	}
}

void UMindMusic::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Real = GetWorld()->DeltaRealTimeSeconds;
	AdvanceFades(Real);
	if (Playing == FightTrack)
	{
		AdvanceClock(Real);
		Conductor.Advance(Clock + Lead, UMindScore::Get(*GetWorld()).GetIntensity(Hero->Combat().GetCombo()), Real);
		Send();
	}
}

TStatId UMindMusic::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindMusic, STATGROUP_Tickables);
}
