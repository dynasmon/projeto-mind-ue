#include "Player/MindPlayerController.h"

#include "Algo/AnyOf.h"
#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Core/MindHitStop.h"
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
#include "Tools/MindBot.h"
#include "UI/MindHud.h"
#include "UI/MindPainter.h"

namespace
{
	/** A câmera desce até olhar de baixo e sobe até olhar de cima, em graus. */
	constexpr double MinPitch = -54.4;
	constexpr double MaxPitch = 25.8;
	/** No especial a câmera gira sozinha, em graus por segundo. */
	constexpr double CineTurn = 12.6;
	const TCHAR* InputFolder = TEXT("/Game/Mind/Input/");
	/** Segurar uma seta: a primeira repetição demora, as outras não. */
	constexpr double FirstRepeat = 0.42;
	constexpr double NextRepeat = 0.11;
	/** Inclinação que conta como intenção, e não como folga do controle. */
	constexpr double StickPush = 0.5;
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
	if (FSlateApplication::IsInitialized() && !GetWorld()->IsPlayInEditor() && !MindRobot::IsPlaying())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &AMindPlayerController::HandleFocus);
	}
}

AMindHud& AMindPlayerController::Hud() const
{
	return *CastChecked<AMindHud>(GetHUD());
}

void AMindPlayerController::HandleFocus(bool bActive)
{
	if (!bActive)
	{
		Hud().Pause();
	}
}

bool AMindPlayerController::InputKey(const FInputKeyEventArgs& Event)
{
	if (Event.Key.IsGamepadKey())
	{
		bPad = bPad || Event.Event != IE_Axis || FMath::Abs(Event.AmountDepressed) > 0.4f;
	}
	else
	{
		bPad = bPad && Event.Event == IE_Axis && FMath::Abs(Event.AmountDepressed) < 3.0f;
	}
	return Super::InputKey(Event);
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
	Press(TEXT("ToggleFps"), [this] { Hud().bShowFps = !Hud().bShowFps; }, true);
	Press(TEXT("ToggleHud"), [this] { Hud().bShowPanels = !Hud().bShowPanels; }, true);
	Press(TEXT("ToggleFullscreen"), [] { MindVideo::ToggleFullscreen(); }, true);
	Press(TEXT("Pause"), [this] { Hud().PressPause(); }, true);
	// provisório: os menus do original entram na Fase 7
	const auto Shortcut = [this](const FKey& Key, TFunction<void()> Do)
	{
		FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
		Binding.bExecuteWhenPaused = true;
		Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, MoveTemp(Do));
		InputComponent->KeyBindings.Add(MoveTemp(Binding));
	};
	Shortcut(EKeys::F1, [this] { Hud().bShowHelp = !Hud().bShowHelp; });
	Shortcut(EKeys::F4, [] { MindVideo::ToggleLightImage(); });
	Shortcut(EKeys::G, [this] { Hud().PressGates(); });
}

void AMindPlayerController::SetMenuMode(bool bOn)
{
	SetShowMouseCursor(bOn && !bPad);
	if (bOn)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		SetInputMode(Mode);
		GetMousePosition(MouseAt.X, MouseAt.Y);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
	// a tecla que fechou a tela não vira golpe nem pulo
	FlushPressedKeys();
	MenuWay = FIntPoint::ZeroValue;
}

void AMindPlayerController::Steer(FMindMenu& Menu, double Real)
{
	const auto Held = [this](std::initializer_list<FKey> Keys) { return Algo::AnyOf(Keys, [this](const FKey& Key) { return PlayerInput->IsPressed(Key) || PlayerInput->WasJustPressed(Key); }) ? 1 : 0; };
	const auto Struck = [this](std::initializer_list<FKey> Keys) { return Algo::AnyOf(Keys, [this](const FKey& Key) { return PlayerInput->WasJustPressed(Key); }); };
	const auto Push = [this](const FKey& Axis) { const double Lean = PlayerInput->GetKeyValue(Axis); return FMath::Abs(Lean) > StickPush ? FMath::RoundToInt32(FMath::Sign(Lean)) : 0; };
	const FIntPoint Way(
		FMath::Clamp(Held({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right }) - Held({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left }) + Push(EKeys::Gamepad_LeftX), -1, 1),
		FMath::Clamp(Held({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down }) - Held({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up }) - Push(EKeys::Gamepad_LeftY), -1, 1));
	MenuRepeat -= Real;
	if (Way != MenuWay || (Way != FIntPoint::ZeroValue && MenuRepeat <= 0.0))
	{
		MenuRepeat = Way != MenuWay ? FirstRepeat : NextRepeat;
		MenuWay = Way;
		if (Way != FIntPoint::ZeroValue)
		{
			Menu.Move(Way.X, Way.Y);
		}
	}

	SetShowMouseCursor(!bPad);
	FVector2D Mouse;
	int32 Wide, Tall;
	GetViewportSize(Wide, Tall);
	if (!bPad && Tall > 0 && GetMousePosition(Mouse.X, Mouse.Y))
	{
		const FVector2D At = Mouse / FMindPainter::GetUnit(FVector2D(Wide, Tall));
		if (!Mouse.Equals(MouseAt, 0.5))
		{
			MouseAt = Mouse;
			Menu.Point(At);
		}
		if (Struck({ EKeys::LeftMouseButton }))
		{
			Menu.Click(At);
			return;
		}
	}
	if (Struck({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom }))
	{
		Menu.Accept();
	}
	else if (Struck({ EKeys::Gamepad_FaceButton_Right }))
	{
		Menu.Back();
	}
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
	Hero.Combat().bTrigger = IsHeld(Actions[TEXT("Shoot")]);
}
