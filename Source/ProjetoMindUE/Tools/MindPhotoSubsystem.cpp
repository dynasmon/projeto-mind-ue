#include "Tools/MindPhotoSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Data/MindUnits.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProjetoMindUE.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "World/MindWeather.h"

#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
	/** As imagens de referência têm esta proporção; a Godot dá o ângulo e a largura na vertical e a Unreal, na horizontal. */
	constexpr double Aspect = 1280.0 / 720.0;

	/** O Lumen, as sombras e o TSR juntam vários quadros até a imagem ficar estável. */
	constexpr int32 FramesToSettle = 150;
	constexpr int32 FramesToMeasure = 60;

	FVector ToVector(const FJsonObject& Object, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>& Values = Object.GetArrayField(Key);
		return FVector(Values[0]->AsNumber(), Values[1]->AsNumber(), Values[2]->AsNumber());
	}
}

bool UMindPhotoSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FCString::Stristr(FCommandLine::Get(), TEXT("-MindFotos=")) != nullptr;
#endif
}

void UMindPhotoSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	FParse::Value(FCommandLine::Get(), TEXT("-MindFotos="), Folder);
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("-MindVista="), Only);

	FString Text;
	TSharedPtr<FJsonObject> Json;
	const FString File = FPaths::ProjectDir() / TEXT("Dados/vistas.json");
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
	{
		UE_LOGF(LogMind, Error, "Fotos: não leu %ls", *File);
		FPlatformMisc::RequestExit(false);
		return;
	}
	for (const auto& Pair : Json->Values)
	{
		const FString Name(Pair.Key);
		if (!Only.IsEmpty() && Name != Only)
		{
			continue;
		}
		const FJsonObject& Data = *Pair.Value->AsObject();
		FView& View = Views.Emplace_GetRef();
		View.Name = Name;
		View.Location = MindUnits::Position(ToVector(Data, TEXT("pos")));
		const FVector Forward = MindUnits::Position(ToVector(Data, TEXT("olhar"))) - View.Location;
		double Degrees = 0.0, Meters = 0.0;
		if (Data.TryGetNumberField(TEXT("orto_m"), Meters))
		{
			// de cima, com o fundo da praça (a catedral, -Y) para o alto da imagem
			View.OrthoWidth = Meters * MindUnits::CmPerMeter * Aspect;
			View.Rotation = FRotationMatrix::MakeFromXZ(Forward, FVector(0.0, -1.0, 0.0)).Rotator();
		}
		else if (Data.TryGetNumberField(TEXT("fov"), Degrees))
		{
			View.Fov = FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Degrees / 2.0)) * Aspect));
			View.Rotation = FRotationMatrix::MakeFromX(Forward).Rotator();
		}
	}
	Camera = InWorld.SpawnActor<ACameraActor>();
	InWorld.GetSubsystem<UMindWeather>()->bStorm = false;
}

void UMindPhotoSubsystem::Place(const FView& View)
{
	UCameraComponent* Lens = Camera->GetCameraComponent();
	Camera->SetActorLocationAndRotation(View.Location, View.Rotation);
	const bool bOrtho = View.OrthoWidth > 0.0;
	Lens->SetProjectionMode(bOrtho ? ECameraProjectionMode::Orthographic : ECameraProjectionMode::Perspective);
	Lens->SetConstraintAspectRatio(bOrtho);  // sem isto, a largura pedida vira a altura na projeção ortogonal
	Lens->SetAspectRatio(float(Aspect));
	if (bOrtho)
	{
		Lens->SetAutoCalculateOrthoPlanes(false);
		Lens->SetUseCameraHeightAsViewTarget(false);  // ligado, desce a câmera até o chão e corta tudo o que está acima dele
		Lens->SetOrthoNearClipPlane(0.0f);
		Lens->SetOrthoFarClipPlane(10000.0f);
		Lens->SetOrthoWidth(View.OrthoWidth);
	}
	else
	{
		Lens->SetFieldOfView(View.Fov);
	}
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
	{
		Player->SetViewTarget(Camera);
		if (Player->PlayerCameraManager)
		{
			Player->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
		if (APawn* Pawn = Player->GetPawn())
		{
			Pawn->SetActorHiddenInGame(true);
		}
		if (AHUD* Panel = Player->GetHUD())
		{
			Panel->bShowHUD = false;
		}
	}
}

void UMindPhotoSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if WITH_EDITOR
	// os materiais compilados pela primeira vez aparecem cinza até ficarem prontos
	if (FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
		Wait = FMath::Max(Wait, FramesToSettle);
		return;
	}
#endif

	if (Wait > 0)
	{
		if (--Wait < FramesToMeasure)
		{
			Milliseconds += DeltaTime * 1000.0;
		}
		return;
	}
	if (!bShot)
	{
		bShot = true;
		Wait = 3;
		UE_LOGF(LogMind, Display, "Fotos: %ls, %.1f ms por quadro", *Views[Current].Name, Milliseconds / FramesToMeasure);
		FScreenshotRequest::RequestScreenshot(Folder / Views[Current].Name + TEXT(".png"), false, false);
		return;
	}
	if (++Current >= Views.Num())
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	Place(Views[Current]);
	bShot = false;
	Milliseconds = 0.0;
	Wait = FramesToSettle;
}

TStatId UMindPhotoSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindPhotoSubsystem, STATGROUP_Tickables);
}
