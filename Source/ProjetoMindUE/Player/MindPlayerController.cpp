#include "Player/MindPlayerController.h"

#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Core/MindHitStop.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindStage.h"
#include "Core/MindVideo.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindHeroMovement.h"
#include "Tools/MindRehearsal.h"

namespace
{
	/** A câmera desce até olhar de baixo e sobe até olhar de cima, em graus. */
	constexpr double MinPitch = -54.4;
	constexpr double MaxPitch = 25.8;
	/** No especial a câmera gira sozinha, em graus por segundo. */
	constexpr double CineTurn = 12.6;
	const TCHAR* InputFolder = TEXT("/Game/Mind/Input/");
}

AMindPlayerController::AMindPlayerController()
{
	PlayerCameraManagerClass = AMindCameraManager::StaticClass();
	bAutoManageActiveCameraTarget = true;
}

AMindHero* AMindPlayerController::GetHero() const
{
	return Cast<AMindHero>(GetPawn());
}

void AMindPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (UEnhancedInputLocalPlayerSubsystem* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Input->AddMappingContext(LoadObject<UInputMappingContext>(nullptr, *(FString(InputFolder) + TEXT("IMC_Mind.IMC_Mind"))), 0);
	}
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	MindVideo::Start();
	// no editor e nos ensaios a janela perde o foco a toda hora
	if (FSlateApplication::IsInitialized() && !GetWorld()->IsPlayInEditor() && !GetWorld()->GetSubsystem<UMindRehearsal>())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &AMindPlayerController::HandleFocus);
	}
}

void AMindPlayerController::HandleFocus(bool bActive)
{
	if (!bActive && !IsPaused())
	{
		TogglePause();
	}
}

void AMindPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	for (const TCHAR* Name : { TEXT("Move"), TEXT("Look"), TEXT("Run"), TEXT("Crouch"), TEXT("CrouchToggle"), TEXT("Jump"), TEXT("Dash"), TEXT("Attack"), TEXT("Shoot"), TEXT("Skill1"), TEXT("Skill2"), TEXT("Skill3"), TEXT("SkillQ"), TEXT("Special"), TEXT("WeaponNext"), TEXT("WeaponPrev"), TEXT("FootIk"), TEXT("Pause"), TEXT("ToggleFps"), TEXT("ToggleHud"), TEXT("ToggleFullscreen") })
	{
		Actions.Add(Name, LoadObject<UInputAction>(nullptr, *FString::Printf(TEXT("%sIA_%s.IA_%s"), InputFolder, Name, Name)));
	}
	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(InputComponent);
	const auto Press = [&](const TCHAR* Name, TFunction<void()> Do, bool bWhenPaused = false)
	{
		Actions[Name]->bTriggerWhenPaused = bWhenPaused;
		Input->BindActionValueLambda(Actions[Name], ETriggerEvent::Started, [Do = MoveTemp(Do)](const FInputActionValue&) { Do(); });
	};
	const auto WithHero = [this](void (*Do)(AMindHero&)) { return [this, Do] { if (AMindHero* Hero = GetHero()) { Do(*Hero); } }; };
	Press(TEXT("Jump"), WithHero([](AMindHero& Hero) { Hero.PressJump(); }));
	Press(TEXT("Dash"), WithHero([](AMindHero& Hero) { Hero.PressDash(); }));
	Press(TEXT("Attack"), WithHero([](AMindHero& Hero) { Hero.Combat().PressAttack(); }));
	Press(TEXT("Skill1"), WithHero([](AMindHero& Hero) { Hero.Combat().PressSkill(EMindSkill::Launcher); }));
	Press(TEXT("Skill2"), WithHero([](AMindHero& Hero) { Hero.Combat().PressSkill(EMindSkill::Spin); }));
	Press(TEXT("Skill3"), WithHero([](AMindHero& Hero) { Hero.Combat().PressSkill(EMindSkill::Barrage); }));
	Press(TEXT("SkillQ"), WithHero([](AMindHero& Hero) { Hero.Combat().PressSkill(EMindSkill::Wave); }));
	Press(TEXT("Special"), WithHero([](AMindHero& Hero) { Hero.Combat().PressSkill(EMindSkill::Special); }));
	Press(TEXT("WeaponNext"), WithHero([](AMindHero& Hero) { Hero.CycleWeapon(1); }));
	Press(TEXT("WeaponPrev"), WithHero([](AMindHero& Hero) { Hero.CycleWeapon(-1); }));
	Press(TEXT("CrouchToggle"), WithHero([](AMindHero& Hero) { if (Hero.bControlEnabled) { Hero.Movement().ToggleCrouch(); } }));
	Press(TEXT("FootIk"), WithHero([](AMindHero& Hero) { Hero.Anim()->bFootIk = !Hero.Anim()->bFootIk; }));
	Press(TEXT("ToggleFps"), [this] { bShowFps = !bShowFps; }, true);
	Press(TEXT("ToggleHud"), [this] { bShowHud = !bShowHud; }, true);
	Press(TEXT("ToggleFullscreen"), [] { MindVideo::ToggleFullscreen(); }, true);
	Press(TEXT("Pause"), [this] { TogglePause(); }, true);
	InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &AMindPlayerController::ToggleHelp);
	InputComponent->BindKey(EKeys::F4, IE_Pressed, this, &AMindPlayerController::ToggleLightImage);
	// provisório: os menus do original entram na Fase 7
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &AMindPlayerController::ToggleGates);
}

bool AMindPlayerController::IsHeld(const UInputAction* Action) const
{
	const UEnhancedPlayerInput* Input = Cast<UEnhancedPlayerInput>(PlayerInput);
	return Input && Input->GetActionValue(Action).Get<bool>();
}

void AMindPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (AMindHero* Hero = GetHero())
	{
		Look(*Hero, UMindHitStop::GetRealDelta(*GetWorld()));
		Move(*Hero);
	}
}

void AMindPlayerController::Look(AMindHero& Hero, double Real)
{
	Hero.View.Yaw = FRotator::NormalizeAxis(Hero.View.Yaw + CineTurn * UMindStage::Get(*GetWorld()).Cine * Real);
	const UEnhancedPlayerInput* Input = Cast<UEnhancedPlayerInput>(PlayerInput);
	if (!Input || !Hero.bControlEnabled)
	{
		return;
	}
	const FMindCameraRules& Rules = MindData::Rules().Camera;
	const FMindSettingsDefaults& Settings = MindData::Rules().Settings.Defaults;
	const FVector2D Mouse(Input->GetRawKeyValue(EKeys::MouseX), Input->GetRawKeyValue(EKeys::MouseY));
	FVector2D Stick = Input->GetActionValue(Actions[TEXT("Look")]).Get<FVector2D>();
	Stick *= Stick.Size();
	const FVector2D Turn = (Mouse * Rules.MouseSens + Stick * Rules.StickSpeed * Real) * Settings.InputSensitivity;
	Hero.View.Yaw = FRotator::NormalizeAxis(Hero.View.Yaw + Turn.X);
	Hero.View.Pitch = FMath::Clamp(Hero.View.Pitch + Turn.Y * (Settings.bInputInvertY ? -1.0 : 1.0), MinPitch, MaxPitch);
}

void AMindPlayerController::Move(AMindHero& Hero)
{
	UMindHeroMovement& Movement = Hero.Movement();
	const UEnhancedPlayerInput* Input = Cast<UEnhancedPlayerInput>(PlayerInput);
	const FVector2D Wish = Input && Hero.bControlEnabled ? Input->GetActionValue(Actions[TEXT("Move")]).Get<FVector2D>().GetClampedToMaxSize(1.0) : FVector2D::ZeroVector;
	Movement.WishDir = FRotator(0.0, Hero.View.Yaw, 0.0).RotateVector(FVector(Wish.Y, Wish.X, 0.0));
	Movement.bWishRun = IsHeld(Actions[TEXT("Run")]);
	Movement.bWishCrouch = IsHeld(Actions[TEXT("Crouch")]);
	Hero.Guns().bTrigger = IsHeld(Actions[TEXT("Shoot")]);
}

void AMindPlayerController::ToggleGates()
{
	UMindMatch& Match = UMindMatch::Get(*GetWorld());
	if (!GetWorld()->GetSubsystem<UMindLoading>()->IsOver())
	{
		return;
	}
	if (Match.GetScene() == EMindScene::Practice)
	{
		Match.ChooseGate();
	}
	else if (Match.GetScene() == EMindScene::Gates)
	{
		Match.Practice();
	}
}

void AMindPlayerController::TogglePause()
{
	if (!GetWorld()->GetSubsystem<UMindLoading>()->IsOver())
	{
		return;
	}
	SetPause(!IsPaused());
	const bool bPaused = IsPaused();
	SetShowMouseCursor(bPaused);
	if (bPaused)
	{
		SetInputMode(FInputModeGameAndUI());
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void AMindPlayerController::ToggleLightImage()
{
	MindVideo::ToggleLightImage();
}
