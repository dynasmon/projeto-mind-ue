#include "Player/MindCameraManager.h"

#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/MindHitStop.h"
#include "Core/MindLighting.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Core/MindStage.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindUnits.h"
#include "Data/MindWeaponData.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"

namespace
{
	/** A câmera nunca desce abaixo disto. */
	constexpr double MinHeight = 32.0;
	/** Quanto a câmera olha à frente do ombro. */
	constexpr double LookAhead = 400.0;
	constexpr double FovMin = 30.0;
	constexpr double FovMax = 110.0;
	/** Atirando, o campo de visão fecha um pouco e a câmera se afasta do ombro. */
	constexpr double AimFov = 4.0;
	constexpr double AimShoulder = 12.0;
	/** No especial: quanto a câmera recua, a inclinação mínima em radianos e quanto o olhar sobe. */
	constexpr double CineDistance = 460.0;
	constexpr double CinePitch = 0.42;
	constexpr double CineRise = 90.0;

	double Noise(double Time, double Offset) { return FMath::PerlinNoise1D(Time + Offset); }

	/** Lugar das luzes de perto, a partir do peito do herói e no rumo da câmera: frente, direita e alto. */
	const FVector KeyOffset(-360.0, -230.0, 200.0);
	const FVector RimOffset(300.0, 240.0, 240.0);
	/** Energia das duas em cada enquadramento, na ordem de EMindCameraMode, na escala do original. */
	constexpr double KeyEnergies[] = { 0.5, 3.4, 1.5 };
	constexpr double RimEnergies[] = { 3.0, 9.0, 4.0 };
	/** Alcance delas, em metros. */
	constexpr double StudioReach = 9.0;
	constexpr double FillLux = 0.50;
	constexpr double BackLux = 1.60;
	/** Campo de visão dos menus, e o rumo das luzes na primeira tela. */
	constexpr double MenuFov = 52.0;
	constexpr double ShowcaseFov = 46.0;
	constexpr double MenuLightYaw = -121.5;
	/** Distância da vitrine, e a folga que um boneco precisa dar. */
	constexpr double ShowcaseArm = 375.0;
	constexpr double ShowcaseRay = 420.0;
	constexpr double ShowcaseDepth = 460.0;
	constexpr double ShowcaseGap = 125.0;
	constexpr int32 ShowcaseSides = 12;

	/** A queda da Godot termina no alcance da luz; o herói está sempre à mesma distância. */
	double GetStudioCandelas(double Energy, const FVector& Offset)
	{
		const double Meters = Offset.Size() / 100.0;
		return MindUnits::Candelas(Energy, 0.7, Meters) * FMath::Square(1.0 - FMath::Pow(Meters / StudioReach, 4.0));
	}

	/** Para onde vão as luzes que alcançam todos os personagens. */
	const FVector FillWay(0.80, 0.45, -0.55);
	const FVector BackWay(-0.85, -0.50, -0.75);

	/** Só toca os personagens: sem sombra, sem neblina e sem clarear a praça. */
	template <typename T>
	T* MakeLight(T& Light, const FColor& Color)
	{
		Light.SetUsingAbsoluteLocation(true);
		Light.SetUsingAbsoluteRotation(true);
		Light.LightColor = Color;
		Light.CastShadows = false;
		Light.bAffectGlobalIllumination = false;
		Light.bAffectReflection = false;
		Light.VolumetricScatteringIntensity = 0.0f;
		MindLighting::MarkCharacterLight(Light);
		return &Light;
	}
}

AMindCameraManager::AMindCameraManager()
{
	bUseClientSideCameraUpdates = false;
	// nasce escondido, e as luzes de um ator escondido não acendem
	SetHidden(false);
	Key = MakeLight(*CreateDefaultSubobject<USpotLightComponent>(TEXT("LuzPrincipal")), FColor(255, 230, 204));
	Rim = MakeLight(*CreateDefaultSubobject<USpotLightComponent>(TEXT("Contraluz")), FColor(128, 173, 255));
	Fill = MakeLight(*CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Preenchimento")), FColor(255, 237, 219));
	Back = MakeLight(*CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Recorte")), FColor(117, 158, 255));
	KeyEnergy = KeyEnergies[0];
	RimEnergy = RimEnergies[0];
	for (const auto& [Light, Energy, Offset] : { TTuple<USpotLightComponent*, double, FVector>(Key, KeyEnergy, KeyOffset), TTuple<USpotLightComponent*, double, FVector>(Rim, RimEnergy, RimOffset) })
	{
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = GetStudioCandelas(Energy, Offset);
		Light->AttenuationRadius = StudioReach * 100.0;
		Light->OuterConeAngle = 26.0f;
		Light->InnerConeAngle = MindUnits::SpotInnerAngle(26.0, 0.8);
		Light->SpecularScale = 0.3f;
	}
	Fill->Intensity = MindUnits::Lux(FillLux);
	Back->Intensity = MindUnits::Lux(BackLux);
	for (UDirectionalLightComponent* Light : { Fill.Get(), Back.Get() })
	{
		// toda luz direcional nasce como sol: coloriria o céu e a neblina
		Light->bAtmosphereSunLight = false;
	}
}

void AMindCameraManager::AddTrauma(double Amount)
{
	Trauma = FMath::Min(1.0, Amount < 0.1 ? FMath::Max(Trauma, Amount) : Trauma * 0.5 + Amount);
}

void AMindCameraManager::KickFov(double Degrees)
{
	FovKick = FMath::Clamp(FovKick + Degrees, -8.0, 12.0);
}

void AMindCameraManager::Snap()
{
	bSnap = true;
	Blend = 1.0;
}

void AMindCameraManager::SetMode(EMindCameraMode Next, double Time)
{
	if (Next == Mode)
	{
		return;
	}
	const FMinimalViewInfo& Now = GetCameraCacheView();
	Origin = FTransform(Now.Rotation, Now.Location);
	Blend = Time > 0.0 ? 0.0 : 1.0;
	BlendTime = FMath::Max(Time, 0.01);
	// quem volta a seguir o herói começa atrás dele, e não de onde o deixou
	bSnap = bSnap || Next == EMindCameraMode::Follow;
	Mode = Next;
	const AMindHero* Hero = PCOwner ? Cast<AMindHero>(PCOwner->GetPawn()) : nullptr;
	if (Mode == EMindCameraMode::Showcase && Hero)
	{
		ShowcaseYaw = FindShowcaseYaw(*Hero);
	}
}

void AMindCameraManager::UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime)
{
	const AMindHero* Hero = Cast<AMindHero>(OutVT.Target);
	if (!Hero)
	{
		Super::UpdateViewTargetInternal(OutVT, DeltaTime);
		return;
	}
	const double Real = UMindHitStop::GetRealDelta(*GetWorld());
	MenuTime += Real;
	switch (Mode)
	{
	case EMindCameraMode::Menu:
		FrameMenu(*Hero, OutVT.POV);
		break;
	case EMindCameraMode::Showcase:
		FrameShowcase(*Hero, OutVT.POV);
		break;
	default:
		Follow(*Hero, DeltaTime, OutVT.POV);
		break;
	}
	if (Blend < 1.0)
	{
		Blend = FMath::Min(1.0, Blend + Real / BlendTime);
		const double Share = Blend < 0.5 ? 0.5 * FMath::Pow(2.0 * Blend, 2.2) : 1.0 - 0.5 * FMath::Pow(2.0 - 2.0 * Blend, 2.2);
		OutVT.POV.Location = FMath::Lerp(Origin.GetLocation(), OutVT.POV.Location, Share);
		OutVT.POV.Rotation = FQuat::Slerp(Origin.GetRotation(), OutVT.POV.Rotation.Quaternion(), Share).Rotator();
	}
	Shake(Real, OutVT.POV);
	UpdateFov(*Hero, Real, OutVT.POV);
	UpdateLights(*Hero, Real);
	UpdateScreen(OutVT.POV);
	if (const double Brightness = MindOptions::Get().VideoBrightness; !FMath::IsNearlyEqual(Brightness, 1.0, 0.001))
	{
		OutVT.POV.PostProcessSettings.bOverride_ColorGain = true;
		OutVT.POV.PostProcessSettings.ColorGain = FVector4(1.0, 1.0, 1.0, FMath::Pow(Brightness, 2.2));
		OutVT.POV.PostProcessBlendWeight = 1.0f;
	}
}

/** O arco do menu ocupa a esquerda: o herói fica no meio e a catedral, à direita. A câmera passeia bem devagar. */
void AMindCameraManager::FrameMenu(const AMindHero& Hero, FMinimalViewInfo& View) const
{
	const double T = MenuTime * 0.055;
	const FVector Feet = Hero.GetFeet();
	const FVector At = MindUnits::Position(FVector(1.35 + 0.42 * FMath::Sin(T), 0.78 + 0.16 * FMath::Sin(T * 1.7), 3.35 + 0.30 * FMath::Cos(T * 1.3)));
	const FVector Look = MindUnits::Position(FVector(-3.05 + 0.25 * FMath::Sin(T * 0.8), 2.55 + 0.12 * FMath::Sin(T * 1.1), -7.0));
	View.Location = Feet + At;
	View.Rotation = (Look - At).Rotation();
}

void AMindCameraManager::FrameShowcase(const AMindHero& Hero, FMinimalViewInfo& View) const
{
	const FRotationMatrix Way(FRotator(0.0, ShowcaseYaw, 0.0));
	const FVector Aside = -Way.GetUnitAxis(EAxis::Y);
	const FVector At = Way.GetUnitAxis(EAxis::X) * ShowcaseArm + FVector(0.0, 0.0, 132.0);
	// o herói fica à esquerda do centro: o painel ocupa a direita
	View.Location = Hero.GetFeet() + At + Aside * 30.0;
	View.Rotation = (Aside * 82.0 + FVector(0.0, 0.0, 98.0) - At).Rotation();
}

double AMindCameraManager::FindShowcaseYaw(const AMindHero& Hero) const
{
	const FVector Feet = Hero.GetFeet();
	const double Front = Hero.GetActorRotation().Yaw;
	double Best = Front;
	double Widest = -1.0;
	for (int32 I = 0; I < ShowcaseSides; ++I)
	{
		const double Yaw = FRotator::NormalizeAxis(Front - (I + 1) / 2 * (I % 2 == 1 ? 1.0 : -1.0) * 360.0 / ShowcaseSides);
		const FVector Way = FRotator(0.0, Yaw, 0.0).Vector();
		const FVector Head = Feet + FVector(0.0, 0.0, 130.0);
		double Free = Sweep(Head, Head + Way * ShowcaseRay);
		for (const UMindTarget* Target : UMindTargets::Alive(*GetWorld()))
		{
			const FVector To = MindMath::Flat(Target->GetFeet() - Feet);
			if (FVector::Dist(To, Way * FMath::Clamp(To | Way, 0.0, ShowcaseDepth)) < ShowcaseGap)
			{
				Free -= 1.0;
				break;
			}
		}
		if (Free > 0.98)
		{
			return Yaw;
		}
		if (Free > Widest)
		{
			Widest = Free;
			Best = Yaw;
		}
	}
	return Best;
}

void AMindCameraManager::UpdateScreen(FMinimalViewInfo& View)
{
	const UMindStage& Stage = UMindStage::Get(*GetWorld());
	const FVector4 Force = Stage.GetScreen();
	if (FMath::Max(FMath::Max3(Force.X, Force.Y, Force.Z), Force.W) < 0.004)
	{
		return;
	}
	if (!Screen)
	{
		Screen = UMaterialInstanceDynamic::Create(MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(TEXT("screen")), this);
	}
	Screen->SetVectorParameterValue(TEXT("Force"), FLinearColor(Force.X, Force.Y, Force.Z, Force.W));
	Screen->SetVectorParameterValue(TEXT("HitColor"), Stage.GetHitColor());
	// a cor que o preto e branco poupa, na escala da tela: o sangue ou o foco do mago
	const AMindHero* Hero = PCOwner ? Cast<AMindHero>(PCOwner->GetPawn()) : nullptr;
	Screen->SetVectorParameterValue(TEXT("Keep"), (Hero && Hero->IsMage() ? Hero->GetWeapon().Color.ToFColorSRGB() : FColor(0xff, 0x15, 0x30)).ReinterpretAsLinear());
	View.PostProcessSettings.AddBlendable(Screen, 1.0f);
	View.PostProcessBlendWeight = 1.0f;
}

double AMindCameraManager::Sweep(const FVector& From, const FVector& To) const
{
	FHitResult Hit;
	const FCollisionShape Ball = FCollisionShape::MakeSphere(MindData::Rules().Camera.Radius);
	return GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Camera, Ball, FCollisionQueryParams(SCENE_QUERY_STAT(MindCamera), false, PCOwner ? PCOwner->GetPawn() : nullptr)) ? Hit.Time : 1.0;
}

void AMindCameraManager::Follow(const AMindHero& Hero, double Delta, FMinimalViewInfo& View)
{
	const FVector Feet = Hero.GetFeet();
	const bool bCrouch = Hero.Movement().GetState() == EMindPlayerState::Crouch;
	const double Cine = UMindStage::Get(*GetWorld()).Cine;
	const double WantArm = (bCrouch ? CrouchDistance : Hero.Combat().IsAiming() ? AimDistance : Distance) + CineDistance * Cine;
	const double WantHeight = bCrouch ? CrouchHeight : StandHeight;
	const double WantSide = Shoulder + (Hero.Combat().IsAiming() ? AimShoulder : 0.0);
	if (bSnap)
	{
		bSnap = false;
		Pivot = LastFeet = Feet;
		Arm = WantArm;
		Height = WantHeight;
		Side = WantSide;
		DipOffset = DipSpeed = FovKick = 0.0;
		Fov = MindOptions::Get().VideoFov;
	}
	const FVector Trail = MindMath::Follow(Pivot, LastFeet, Feet, MindMath::ContinuousRate(FollowResponse), Delta);
	Pivot = FVector(Trail.X, Trail.Y, MindMath::Follow(Pivot.Z, LastFeet.Z, Feet.Z, MindMath::ContinuousRate(VerticalResponse), Delta));
	LastFeet = Feet;
	Height = MindMath::Approach(Height, WantHeight, 10.0, Delta);
	Side = MindMath::Approach(Side, WantSide, 12.0, Delta);

	// amortecimento da aterrissagem, em passos curtos para não mudar com a taxa de quadros
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Delta * 120.0), 1, 12);
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		DipSpeed += (-DipOffset * 180.0 - DipSpeed * 20.0) * Delta / Steps;
		DipOffset = FMath::Clamp(DipOffset + DipSpeed * Delta / Steps, -35.0, 20.0);
	}

	const FRotationMatrix Flat(FRotator(0.0, Hero.View.Yaw, 0.0));
	const FVector Forward = Flat.GetUnitAxis(EAxis::X);
	const FVector Right = Flat.GetUnitAxis(EAxis::Y);
	const FVector Head = Pivot + FVector(0.0, 0.0, Height + DipOffset);
	const FVector Aside = Right * Side;
	const FVector Joint = Head + Aside * Sweep(Head, Head + Aside);
	const double Looking = FMath::DegreesToRadians(-Hero.View.Pitch);
	const double Pitch = FMath::Lerp(Looking, FMath::Max(Looking, CinePitch), Cine);
	const FVector Away = -Forward * FMath::Cos(Pitch) + FVector::UpVector * FMath::Sin(Pitch);
	const double Free = Sweep(Joint, Joint + Away * WantArm) * WantArm;
	// encolhe na hora diante de uma parede e volta devagar
	Arm = FMath::Min(Free, MindMath::Approach(Arm, WantArm, 5.0, Delta));
	View.Location = Joint + Away * Arm;
	View.Location.Z = FMath::Max(View.Location.Z, MinHeight);
	View.Rotation = (Joint + Forward * LookAhead + FVector(0.0, 0.0, CineRise * Cine - Looking * 160.0) - View.Location).Rotation();
}

void AMindCameraManager::Shake(double Real, FMinimalViewInfo& View)
{
	Trauma = FMath::Max(0.0, Trauma - ShakeDecay * Real);
	const double Strength = Trauma * Trauma * MindOptions::Get().GameShake;
	ShakeTime += Real * 26.0;
	SwayTime += Real;
	// respiração sutil da câmera na mão, mais o tremor
	const FVector2D Sway = FVector2D(FMath::Sin(SwayTime * 0.62), FMath::Sin(SwayTime * 0.47 + 1.0)) * 0.0011;
	const FRotator Turn(
		FMath::RadiansToDegrees(Noise(ShakeTime, 3.0) * 0.075 * Strength + Sway.Y),
		FMath::RadiansToDegrees(Noise(ShakeTime, 31.0) * 0.060 * Strength + Sway.X),
		FMath::RadiansToDegrees(Noise(ShakeTime, 67.0) * 0.095 * Strength));
	const FQuat Rotation = View.Rotation.Quaternion() * Turn.Quaternion();
	View.Rotation = Rotation.Rotator();
	View.Location += Rotation.RotateVector(FVector(0.0, Noise(ShakeTime, 101.0), Noise(ShakeTime, 151.0))) * 20.0 * Strength;
}

void AMindCameraManager::UpdateFov(const AMindHero& Hero, double Real, FMinimalViewInfo& View)
{
	const double Speed = Hero.GetVelocity().Size2D() / 100.0;
	const double Want = Mode == EMindCameraMode::Menu ? MenuFov : Mode == EMindCameraMode::Showcase ? ShowcaseFov
		: MindOptions::Get().VideoFov + FMath::Clamp((Speed - 6.0) * 0.9, 0.0, 5.0) - (Hero.Combat().IsAiming() ? AimFov : 0.0);
	Fov = MindMath::Approach(Fov, Want, 6.0, Real);
	FovKick = MindMath::Approach(FovKick, 0.0, 7.0, Real);
	// o original mede o ângulo na vertical; a Unreal, na horizontal
	int32 Width = 16, Tall = 9;
	if (PCOwner)
	{
		PCOwner->GetViewportSize(Width, Tall);
	}
	const double Aspect = Tall > 0 ? static_cast<double>(Width) / Tall : 16.0 / 9.0;
	const double Vertical = FMath::DegreesToRadians(FMath::Clamp(Fov + FovKick, FovMin, FovMax));
	View.FOV = FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(Vertical / 2.0) * Aspect));
	// a Unreal desfaz esta conta com a proporção que estiver aqui; a de fábrica é 4:3
	View.AspectRatio = Aspect;
}

void AMindCameraManager::UpdateLights(const AMindHero& Hero, double Real)
{
	const int32 Index = static_cast<int32>(Mode);
	const bool bPlay = Mode == EMindCameraMode::Follow;
	const auto Near = [&](double& Value, double Want)
	{
		const double Before = Value;
		Value = FMath::IsNearlyEqual(Value, Want, 0.002) ? Want : MindMath::Approach(Value, Want, 4.0, Real);
		return Value != Before;
	};
	if (Near(KeyEnergy, KeyEnergies[Index]))
	{
		Key->SetIntensity(GetStudioCandelas(KeyEnergy, KeyOffset));
	}
	if (Near(RimEnergy, RimEnergies[Index]))
	{
		Rim->SetIntensity(GetStudioCandelas(RimEnergy, RimOffset));
	}
	if (Near(FarShare, bPlay ? 1.0 : 0.0))
	{
		Fill->SetIntensity(MindUnits::Lux(FillLux * FarShare));
		Back->SetIntensity(MindUnits::Lux(BackLux * FarShare));
	}
	// nos menus elas também acendem o chão em volta
	for (USpotLightComponent* Light : { Key.Get(), Rim.Get() })
	{
		if (Light->LightingChannels.bChannel0 == bPlay)
		{
			Light->SetLightingChannels(!bPlay, false, true);
		}
	}
	const FVector Chest = Hero.GetFeet() + FVector(0.0, 0.0, 110.0);
	const FRotator Heading(0.0, bPlay ? Hero.View.Yaw : Mode == EMindCameraMode::Menu ? MenuLightYaw : ShowcaseYaw + 180.0, 0.0);
	for (const auto& [Light, Offset] : { TTuple<USpotLightComponent*, FVector>(Key, KeyOffset), TTuple<USpotLightComponent*, FVector>(Rim, RimOffset) })
	{
		const FVector Turned = Heading.RotateVector(Offset);
		Light->SetWorldLocationAndRotation(Chest + Turned, (-Turned).Rotation());
	}
	Fill->SetWorldRotation(Heading.RotateVector(FillWay).Rotation());
	Back->SetWorldRotation(Heading.RotateVector(BackWay).Rotation());
}
