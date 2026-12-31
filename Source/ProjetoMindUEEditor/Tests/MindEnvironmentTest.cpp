#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/MindUnits.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Import/MindJson.h"
#include "Materials/MaterialInterface.h"
#include "Tests/MindCheck.h"
#include "Tests/MindPlaza.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags MindEnvironmentFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** Valores de ambiente.json que aqui se resolvem de outro jeito, e como. */
	const TMap<FString, FString> SolvedOtherwise = {
		{ TEXT("fog_height"), TEXT("engrossa a neblina em menos de 4%, só rente ao chão") },
		{ TEXT("fog_height_density"), TEXT("engrossa a neblina em menos de 4%, só rente ao chão") },
		{ TEXT("glow_bloom"), TEXT("aqui só brilha o que passa do limiar; no original, 4% do resto também") },
		{ TEXT("ssao_enabled"), TEXT("o Lumen já escurece os cantos") },
		{ TEXT("ssao_intensity"), TEXT("o Lumen já escurece os cantos") },
		{ TEXT("ssao_radius"), TEXT("o Lumen já escurece os cantos") },
		{ TEXT("ssr_enabled"), TEXT("o Lumen já calcula os reflexos") },
		{ TEXT("ssr_fade_in"), TEXT("o Lumen já calcula os reflexos") },
		{ TEXT("ssr_max_steps"), TEXT("o Lumen já calcula os reflexos") },
	};

	/** Partes de iluminacao.json que o teste dos objetos confere, luz por luz. */
	bool IsAboutLights(const FString& Key)
	{
		return Key == TEXT("sobre") || Key.StartsWith(TEXT("referencia_m.")) || Key.StartsWith(TEXT("queda_suave.")) || Key.StartsWith(TEXT("reforco_na_neblina.")) || Key.StartsWith(TEXT("sombra_a_mais_e_tamanho_cm.")) || Key.StartsWith(TEXT("brilho_no_molhado."));
	}

	/** Compara o céu, a neblina e o tratamento da imagem com ambiente.json e iluminacao.json. */
	class FEnvironmentCheck : public FMindCheck
	{
	public:
		explicit FEnvironmentCheck(const UWorld* World) : Actors(MindPlaza::Actors(World, Errors)) {}

		FMindLeaves Data() const { return Load(TEXT("ambiente.json")); }
		FMindLeaves Choices() const { return Load(TEXT("iluminacao.json")); }

		void Check(FMindLeaves Data, FMindLeaves Choices)
		{
			Name = TEXT("ambiente");
			// as duas neblinas do original, por metro: a de cor constante e a que recebe as luzes
			const double Plain = Data.Number(TEXT("fog_density"));
			const double Lit = Data.Number(TEXT("volumetric_fog_density"));
			const double Reach = Data.Number(TEXT("volumetric_fog_length"));
			Sky(Data, Plain, Reach);
			Fog(Data, Choices, Plain, Lit, Reach);
			Image(Data, Choices);
			for (const FString& Key : Data.Keys())
			{
				NumSkipped += SolvedOtherwise.Contains(Key) ? Data.Drop(Key) : 0;
			}
			for (const FString& Key : Choices.Keys())
			{
				NumSkipped += IsAboutLights(Key) ? Choices.Drop(Key) : 0;
			}
			Finish(Data);
			Finish(Choices);
		}

	private:
		static FMindLeaves Load(const TCHAR* File) { return FMindLeaves(MakeShared<FJsonValueObject>(FMindJson::Load(File))); }

		template <typename T>
		const T* Find(const TCHAR* Key)
		{
			const T* Actor = Cast<T>(Actors.FindRef(FString(TEXT("Ambiente/")) + Key));
			True(FString(TEXT("falta no nível: ")) + Key, Actor != nullptr);
			return Actor;
		}

		void Sky(FMindLeaves& Data, double Plain, double Reach)
		{
			const AStaticMeshActor* Dome = Find<AStaticMeshActor>(TEXT("Ceu"));
			const ASkyLight* Actor = Find<ASkyLight>(TEXT("LuzDoCeu"));
			if (!Dome || !Actor)
			{
				return;
			}
			const UStaticMeshComponent* Component = Dome->GetStaticMeshComponent();
			const UMaterialInterface* Material = Component->GetMaterial(0);
			Same(TEXT("material do céu"), GetNameSafe(Material), TEXT("MI_sky"));
			True(TEXT("céu à vista, sem sombra e sem colisão"), !Dome->IsHidden() && !Component->CastShadow && Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);

			// 2 e 3 são, na Godot, a opção "céu" de cada uma destas escolhas
			Near(TEXT("o fundo é o céu"), Data.Number(TEXT("background_mode")), 2.0, 0.0);
			Near(TEXT("a luz ambiente vem do céu"), Data.Number(TEXT("ambient_light_source")), 3.0, 0.0);
			Near(TEXT("os reflexos vêm do céu"), Data.Number(TEXT("reflected_light_source")), 2.0, 0.0);
			const USkyLightComponent* Light = Actor->GetLightComponent();
			True(TEXT("luz do céu capturada em tempo real, sem mudar força nem cor"), Light->bRealTimeCapture && Light->Mobility == EComponentMobility::Movable && Light->Intensity == 1.0f && Light->LightColor == FColor::White);
			Near(TEXT("luz do céu na neblina"), Light->VolumetricScatteringIntensity, Data.Number(TEXT("volumetric_fog_ambient_inject")), 1e-5);

			// a mistura com a cor ambiente fixa é feita no próprio material, só na captura
			Near(TEXT("cor ambiente"), Vector(Material, TEXT("AmbientColor")), Read(Data, TEXT("ambient_light_color")), 1e-5);
			Near(TEXT("força da luz ambiente"), Scalar(Material, TEXT("AmbientEnergy")), Data.Number(TEXT("ambient_light_energy")), 1e-5);
			Near(TEXT("parte do céu na luz ambiente"), Scalar(Material, TEXT("SkyContribution")), Data.Number(TEXT("ambient_light_sky_contribution")), 1e-5);
			// no original, só esta parte da neblina constante cobre o céu
			Near(TEXT("céu através da neblina"), Scalar(Material, TEXT("ThroughFog")), (1.0 - Data.Number(TEXT("fog_sky_affect"))) * FMath::Exp(Plain * Reach), 1e-4);
		}

		void Fog(FMindLeaves& Data, FMindLeaves& Choices, double Plain, double Lit, double Reach)
		{
			const AExponentialHeightFog* Actor = Find<AExponentialHeightFog>(TEXT("Neblina"));
			if (!Actor)
			{
				return;
			}
			const UExponentialHeightFogComponent* Component = Actor->GetComponent();
			True(TEXT("neblina ligada"), Data.Bool(TEXT("fog_enabled")) == Component->IsVisible());
			True(TEXT("neblina que recebe luz ligada"), Data.Bool(TEXT("volumetric_fog_enabled")) == Component->bEnableVolumetricFog);

			// quanto a neblina apaga por metro. De longe vale a analítica, em potência de 2; de perto, a volumétrica, com metade da densidade
			const double PerMeter = Component->FogDensity / 1000.0 * MindUnits::CmPerMeter;
			Near(TEXT("neblina de longe"), PerMeter * FMath::Loge(2.0), Plain, 1e-7);
			Near(TEXT("neblina de perto"), PerMeter * 0.5 * Component->VolumetricFogExtinctionScale, Plain + Lit, 1e-7);
			Near(TEXT("até onde ela recebe luz"), Component->VolumetricFogDistance, Reach * MindUnits::CmPerMeter, 0.01);
			Near(TEXT("espalhamento para a frente"), Component->VolumetricFogScatteringDistribution, Data.Number(TEXT("volumetric_fog_anisotropy")), 1e-5);

			const FLinearColor Color = Read(Data, TEXT("fog_light_color")) * Data.Number(TEXT("fog_light_energy"));
			Near(TEXT("cor da neblina"), Opaque(Component->FogInscatteringLuminance), Opaque(Color), 1e-6);
			const FLinearColor Emission = Read(Data, TEXT("volumetric_fog_emission"));
			Near(TEXT("brilho próprio, por 100 m"), Opaque(Component->VolumetricFogEmissive), Opaque((Color * Plain + Emission * Lit) * 100.0f), 1e-6);
			// só a parte volumétrica espalha luz; o campo guarda 8 bits por canal
			const FLinearColor Albedo = Read(Data, TEXT("volumetric_fog_albedo"));
			const FColor Expected = (Albedo * (Lit / (Plain + Lit))).ToFColor(true);
			const FColor& Actual = Component->VolumetricFogAlbedo;
			Near(TEXT("cor que ela espalha"), FVector(Actual.R, Actual.G, Actual.B), FVector(Expected.R, Expected.G, Expected.B), 1.0);

			Near(TEXT("queda com a altura"), Component->FogHeightFalloff, Choices.Number(TEXT("neblina.queda_com_altura")), 1e-6);
			Near(TEXT("onde ela acaba"), Component->FogCutoffDistance, Choices.Number(TEXT("neblina.sem_neblina_depois_de_m")) * MindUnits::CmPerMeter, 0.01);
		}

		void Image(FMindLeaves& Data, FMindLeaves& Choices)
		{
			const APostProcessVolume* Actor = Find<APostProcessVolume>(TEXT("Imagem"));
			if (!Actor)
			{
				return;
			}
			const FPostProcessSettings& Settings = Actor->Settings;
			True(TEXT("vale no nível inteiro"), Actor->bUnbound && Actor->bEnabled && Actor->BlendWeight == 1.0f);
			True(TEXT("exposição fixa"), Settings.bOverride_AutoExposureMethod && Settings.AutoExposureMethod == AEM_Manual && Settings.bOverride_AutoExposureApplyPhysicalCameraExposure && !Settings.AutoExposureApplyPhysicalCameraExposure);
			// a exposição da Unreal divide por 1,2
			Near(TEXT("exposição"), Setting(Settings, TEXT("AutoExposureBias")), FMath::Log2(1.2 * Data.Number(TEXT("tonemap_exposure"))), 1e-5);
			True(TEXT("brilho ligado"), Data.Bool(TEXT("glow_enabled")));
			Near(TEXT("brilho"), Setting(Settings, TEXT("BloomIntensity")), Data.Number(TEXT("glow_intensity")), 1e-5);
			Near(TEXT("a partir de quanto brilha"), Setting(Settings, TEXT("BloomThreshold")), Data.Number(TEXT("glow_hdr_threshold")), 1e-5);
			True(TEXT("ajustes de cor ligados"), Data.Bool(TEXT("adjustment_enabled")) && Settings.bOverride_ColorSaturation && Settings.bOverride_ColorContrast);
			const double Saturation = Data.Number(TEXT("adjustment_saturation"));
			const double Contrast = Data.Number(TEXT("adjustment_contrast"));
			True(TEXT("saturação"), Settings.ColorSaturation.Equals(FVector4(Saturation, Saturation, Saturation, 1.0), 1e-5));
			True(TEXT("contraste"), Settings.ColorContrast.Equals(FVector4(Contrast, Contrast, Contrast, 1.0), 1e-5));
			// 4 é a curva AgX; a curva do filme em iluminacao.json foi ajustada para dar as mesmas cores
			Near(TEXT("curva de tons do original"), Data.Number(TEXT("tonemap_mode")), 4.0, 0.0);
			for (const FString& Key : Choices.Keys())
			{
				FString Group, Field, Channel;
				Key.Split(TEXT("."), &Group, &Field);
				if (Group == TEXT("curva_de_tons") || Group == TEXT("imagem_final"))
				{
					Near(Key, Setting(Settings, Field.Replace(TEXT("_"), TEXT(""))), Choices.Number(Key), 1e-5);
				}
				else if (Group == TEXT("cores_finais") && Field.Split(TEXT("."), &Field, &Channel))
				{
					Near(Key, Tint(Settings, Field.Replace(TEXT("_"), TEXT("")))[FCString::Atoi(*Channel)], Choices.Number(Key), 1e-5);
				}
			}
			for (const TCHAR* Off : { TEXT("MotionBlurAmount"), TEXT("LensFlareIntensity"), TEXT("SceneFringeIntensity") })
			{
				Near(FString(Off) + TEXT(", que o original não tem"), Setting(Settings, Off), 0.0, 0.0);
			}
		}

		/** Um ajuste da imagem pelo nome; os nomes de campos não diferenciam maiúsculas. */
		double Setting(const FPostProcessSettings& Settings, const FString& Field)
		{
			const FFloatProperty* Value = FindFProperty<FFloatProperty>(FPostProcessSettings::StaticStruct(), *Field);
			const FBoolProperty* Override = FindFProperty<FBoolProperty>(FPostProcessSettings::StaticStruct(), *(TEXT("bOverride_") + Field));
			True(Field + TEXT(": ajuste ligado"), Value && Override && Override->GetPropertyValue_InContainer(&Settings));
			return Value ? Value->GetPropertyValue_InContainer(&Settings) : 0.0;
		}

		/** Um ajuste de cor da imagem pelo nome, com os quatro canais. */
		FVector4 Tint(const FPostProcessSettings& Settings, const FString& Field)
		{
			const FStructProperty* Value = FindFProperty<FStructProperty>(FPostProcessSettings::StaticStruct(), *Field);
			const FBoolProperty* Override = FindFProperty<FBoolProperty>(FPostProcessSettings::StaticStruct(), *(TEXT("bOverride_") + Field));
			const bool bFound = Value && Value->Struct == TBaseStructure<FVector4>::Get() && Override && Override->GetPropertyValue_InContainer(&Settings);
			True(Field + TEXT(": ajuste de cor ligado"), bFound);
			return bFound ? *Value->ContainerPtrToValuePtr<FVector4>(&Settings) : FVector4(ForceInitToZero);
		}

		double Scalar(const UMaterialInterface* Material, const TCHAR* Parameter)
		{
			float Value = 0.0f;
			True(FString(TEXT("material do céu sem ")) + Parameter, Material && Material->GetScalarParameterValue(FName(Parameter), Value));
			return Value;
		}

		FLinearColor Vector(const UMaterialInterface* Material, const TCHAR* Parameter)
		{
			FLinearColor Value(ForceInitToZero);
			True(FString(TEXT("material do céu sem ")) + Parameter, Material && Material->GetVectorParameterValue(FName(Parameter), Value));
			return Value;
		}

		/** Cor do original, em linear. Todas são opacas. */
		FLinearColor Read(FMindLeaves& Data, const TCHAR* Key)
		{
			const FLinearColor Color = Data.Color(Key);
			Near(FString(Key) + TEXT(" é opaca"), Color.A, 1.0, 0.0);
			return MindUnits::Color(Color);
		}

		static FLinearColor Opaque(const FLinearColor& Color) { return FLinearColor(Color.R, Color.G, Color.B, 1.0f); }

		TMap<FString, AActor*> Actors;
	};
}

/** Céu, neblina, exposição, brilho e curva de tons: ambiente.json (o env_night.tres do original) e iluminacao.json (escolhas nossas). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaEnvironmentTest, "ProjetoMind.Praca.Ambiente", MindEnvironmentFlags)
bool FMindPlazaEnvironmentTest::RunTest(const FString&)
{
	FEnvironmentCheck Check(MindPlaza::Open(*this));
	const int32 Expected = Check.Data().Num() + Check.Choices().Num();
	Check.Check(Check.Data(), Check.Choices());
	Check.Report(*this);
	TestEqual(TEXT("valores conferidos mais os que se resolvem de outro jeito"), Check.NumValues + Check.NumSkipped, Expected);
	AddInfo(FString::Printf(TEXT("%d valores conferidos, %d resolvidos de outro jeito ou no teste dos objetos"), Check.NumValues, Check.NumSkipped));
	return true;
}

/** Teste do teste: com um único valor trocado por vez, a comparação tem de reclamar todas as vezes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindPlazaEnvironmentSensitivityTest, "ProjetoMind.Praca.PercebeCadaValorDoAmbiente", MindEnvironmentFlags)
bool FMindPlazaEnvironmentSensitivityTest::RunTest(const FString&)
{
	FEnvironmentCheck Check(MindPlaza::Open(*this));
	const FMindLeaves Data = Check.Data(), Choices = Check.Choices();
	int32 Changed = Check.TryEachValue(*this, TEXT("ambiente.json"), Data, [&](const FMindLeaves& Wrong) { Check.Check(Wrong, Choices); }, [](const FString& Key) { return SolvedOtherwise.Contains(Key); });
	Changed += Check.TryEachValue(*this, TEXT("iluminacao.json"), Choices, [&](const FMindLeaves& Wrong) { Check.Check(Data, Wrong); }, &IsAboutLights);
	AddInfo(FString::Printf(TEXT("%d valores trocados, um por vez"), Changed));
	return true;
}

#endif
