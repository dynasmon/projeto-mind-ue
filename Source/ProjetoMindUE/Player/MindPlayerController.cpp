#include "Player/MindPlayerController.h"

#include "Algo/AnyOf.h"
#include "Combat/MindCombat.h"
#include "Combat/MindGuns.h"
#include "Core/MindHitStop.h"
#include "Core/MindOptions.h"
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
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"
#include "Player/MindBindings.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "Player/MindPads.h"
#include "Tools/MindBot.h"
#include "UI/MindHud.h"
#include "UI/MindKeys.h"
#include "UI/MindPainter.h"

namespace
{
	/** A câmera desce até olhar de baixo e sobe até olhar de cima, em graus. */
	constexpr double MinPitch = -54.4;
	constexpr double MaxPitch = 25.8;
	/** No especial a câmera gira sozinha, em graus por segundo. */
	constexpr double CineTurn = 12.6;
	const TCHAR* InputFolder = TEXT("/Game/Mind/Input/");
	/** Segurar uma seta: a primeira repetição demora, as outras não. Nos controles deslizantes as duas são mais curtas. */
	constexpr double FirstRepeat = 0.42;
	constexpr double NextRepeat = 0.11;
	constexpr double FirstSlide = 0.35;
	constexpr double NextSlide = 0.045;
	/** Inclinação que conta como intenção, e não como folga do controle. */
	constexpr double StickPush = 0.5;
	/** O herói do arsenal: graus por medida arrastada, aceleração do direcional e quanto do embalo se perde por segundo. */
	constexpr double SpinPerDrag = 0.525;
	constexpr double SpinPush = 1260.0;
	constexpr double SpinDrag = 7.0;
	/** Os créditos com a seta presa, em medidas da interface por segundo. */
	constexpr double CreditSpeed = 900.0;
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
		Input->AddMappingContext(&MindBindings::GetContext(), 0);
	}
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	// no editor a janela perde o foco a toda hora
	if (FSlateApplication::IsInitialized() && !GetWorld()->IsPlayInEditor() && MindRobot::IsPerson())
	{
		WatchFocus();
	}
	Devices = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(this, &AMindPlayerController::HandleDevice);
}

void AMindPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Focus.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(Focus);
	}
	IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(Devices);
	Super::EndPlay(Reason);
}

AMindHud& AMindPlayerController::Hud() const
{
	return *CastChecked<AMindHud>(GetHUD());
}

void AMindPlayerController::WatchFocus()
{
	if (!Focus.IsValid())
	{
		Focus = FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &AMindPlayerController::HandleFocus);
	}
}

void AMindPlayerController::HandleFocus(bool bActive)
{
	if (!bActive)
	{
		Hud().Pause();
	}
}

void AMindPlayerController::HandleDevice(EInputDeviceConnectionState State, FPlatformUserId User, FInputDeviceId Device)
{
	if (State == EInputDeviceConnectionState::Disconnected && bPad && Device == LastPad)
	{
		Hud().Pause();
	}
}

bool AMindPlayerController::InputKey(const FInputKeyEventArgs& Event)
{
	if (Event.Key.IsGamepadKey() && !FSlateApplication::Get().IsActive())
	{
		// com outra janela na frente o controle é dela: para o jogo, ele está largado
		LeftStick = FVector2D::ZeroVector;
		FInputKeyEventArgs Idle = Event;
		Idle.AmountDepressed = 0.0f;
		return (Event.Event != IE_Axis && Event.Event != IE_Released) || Super::InputKey(Idle);
	}
	if (Event.Key.IsGamepadKey())
	{
		if (Event.Key == EKeys::Gamepad_LeftX || Event.Key == EKeys::Gamepad_LeftY)
		{
			(Event.Key == EKeys::Gamepad_LeftX ? LeftStick.X : LeftStick.Y) = Event.AmountDepressed;
		}
		const bool bMeant = Event.Event != IE_Axis || FMath::Abs(Event.AmountDepressed) > 0.4f;
		bPad = bPad || bMeant;
		if (bMeant && Event.InputDevice != LastPad)
		{
			LastPad = Event.InputDevice;
			MindKeys::UsePad(MindPads::Identify(LastPad));
		}
	}
	else
	{
		bPad = bPad && Event.Event == IE_Axis && FMath::Abs(Event.AmountDepressed) < 3.0f;
	}
	AMindHud* Screens = Cast<AMindHud>(GetHUD());
	if (Screens && Screens->GetMenu().IsListening() && (Event.Event == IE_Pressed || Event.Event == IE_DoubleClick || Event.Event == IE_Repeat))
	{
		// a tecla é para a linha que a espera, e não para o jogo
		if (Event.Event != IE_Repeat)
		{
			Screens->Hear(Event.Key == EKeys::Gamepad_FaceButton_Right ? EKeys::Escape : Event.Key);
		}
		return true;
	}
	return Super::InputKey(Event);
}

void AMindPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	for (const TCHAR* Name : { TEXT("Move"), TEXT("Look"), TEXT("Run"), TEXT("Crouch"), TEXT("CrouchToggle"), TEXT("Jump"), TEXT("Dash"), TEXT("Attack"), TEXT("Shoot"), TEXT("Skill1"), TEXT("Skill2"), TEXT("Skill3"), TEXT("SkillQ"), TEXT("Special"), TEXT("WeaponNext"), TEXT("WeaponPrev"), TEXT("Inventory"), TEXT("FootIk"), TEXT("Pause"), TEXT("ToggleFps"), TEXT("ToggleHud"), TEXT("ToggleFullscreen") })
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
	Press(TEXT("FootIk"), [this] { Hud().ToggleFootIk(); });
	Press(TEXT("Inventory"), [this] { Hud().PressArsenal(); }, true);
	Press(TEXT("Pause"), [this] { Hud().PressPause(); }, true);
	Press(TEXT("ToggleHud"), [this] { Hud().bShowPanels = !Hud().bShowPanels; }, true);
	Press(TEXT("ToggleFullscreen"), [] { MindVideo::ToggleFullscreen(); }, true);
	Press(TEXT("ToggleFps"), []
	{
		MindOptions::Change([](FMindSettingsDefaults& Options) { Options.bVideoShowFps = !Options.bVideoShowFps; });
		MindOptions::Save();
	}, true);
}

// --- telas --------------------------------------------------------------------------------------

void AMindPlayerController::SetMenuMode(bool bOn)
{
	SetShowMouseCursor(bOn && !bPad);
	if (bOn)
	{
		bStickFree = false;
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
	bSpinning = false;
	Spin = SpinSpeed = 0.0;
}

void AMindPlayerController::Steer(FMindMenu& Menu, double Real)
{
	const auto Held = [this](std::initializer_list<FKey> Keys) { return Algo::AnyOf(Keys, [this](const FKey& Key) { return PlayerInput->IsPressed(Key) || PlayerInput->WasJustPressed(Key); }) ? 1 : 0; };
	const auto Struck = [this](std::initializer_list<FKey> Keys) { return Algo::AnyOf(Keys, [this](const FKey& Key) { return PlayerInput->WasJustPressed(Key); }); };
	const auto Push = [](double Lean) { return FMath::Abs(Lean) > StickPush ? FMath::RoundToInt32(FMath::Sign(Lean)) : 0; };
	SetShowMouseCursor(!bPad);
	if (Menu.IsListening())
	{
		MenuWay = FIntPoint::ZeroValue;
		return;
	}
	FIntPoint Tilt(Push(LeftStick.X), -Push(LeftStick.Y));
	bStickFree = bStickFree || Tilt == FIntPoint::ZeroValue;
	Tilt = bStickFree ? Tilt : FIntPoint::ZeroValue;
	const FIntPoint Way(
		FMath::Clamp(Held({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right }) - Held({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left }) + Tilt.X, -1, 1),
		FMath::Clamp(Held({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down }) - Held({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up }) + Tilt.Y, -1, 1));
	MenuRepeat -= Real;
	if (Way != MenuWay || (Way != FIntPoint::ZeroValue && MenuRepeat <= 0.0))
	{
		const bool bSlides = Way.Y == 0 && Menu.IsSliding();
		MenuRepeat = Way != MenuWay ? (bSlides ? FirstSlide : FirstRepeat) : bSlides ? NextSlide : NextRepeat;
		MenuWay = Way;
		if (Way != FIntPoint::ZeroValue)
		{
			Menu.Move(Way.X, Way.Y);
		}
	}
	if (Menu.GetKind() == EMindMenu::Credits)
	{
		Menu.Roll(Way.Y * CreditSpeed * Real);
	}
	if (const int32 Tab = (Struck({ EKeys::E, EKeys::Gamepad_RightShoulder }) ? 1 : 0) - (Struck({ EKeys::Q, EKeys::Gamepad_LeftShoulder }) ? 1 : 0))
	{
		Menu.Turn(Tab);
	}
	if (const int32 Wheel = (Struck({ EKeys::MouseScrollDown }) ? 1 : 0) - (Struck({ EKeys::MouseScrollUp }) ? 1 : 0); Wheel && !Menu.IsDragging())
	{
		Menu.Scroll(Wheel);
	}

	FVector2D Moved = FVector2D::ZeroVector;
	FVector2D Mouse;
	int32 Wide, Tall;
	GetViewportSize(Wide, Tall);
	if (!bPad && Tall > 0 && GetMousePosition(Mouse.X, Mouse.Y))
	{
		const double Unit = FMindPainter::GetUnit(FVector2D(Wide, Tall));
		const FVector2D At = Mouse / Unit;
		const bool bHeld = PlayerInput->IsPressed(EKeys::LeftMouseButton);
		if (!Mouse.Equals(MouseAt, 0.5))
		{
			Moved = (Mouse - MouseAt) / Unit;
			MouseAt = Mouse;
			Menu.Point(At);
			Menu.Drag(At);
		}
		if (!bHeld)
		{
			Menu.Drop();
			bSpinning = false;
		}
		if (Struck({ EKeys::LeftMouseButton }))
		{
			// fora das opções, o botão agarra o herói
			bSpinning = !Menu.Click(At) && Menu.GetKind() == EMindMenu::Arsenal;
			return;
		}
	}
	if (Menu.GetKind() == EMindMenu::Arsenal)
	{
		SteerSpin(Moved, Real);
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

void AMindPlayerController::SteerSpin(const FVector2D& Moved, double Real)
{
	if (Real <= 0.0)
	{
		return;
	}
	if (bSpinning)
	{
		const double Turn = -Moved.X * SpinPerDrag;
		Spin += Turn;
		SpinSpeed = Turn / Real;
		return;
	}
	const double Lean = PlayerInput->GetKeyValue(EKeys::Gamepad_RightX);
	SpinSpeed -= FMath::Abs(Lean) > 0.15 ? Lean * SpinPush * Real : 0.0;
	Spin += SpinSpeed * Real;
	SpinSpeed *= FMath::Exp(-SpinDrag * Real);
}

double AMindPlayerController::TakeSpin()
{
	const double Turn = Spin;
	Spin = 0.0;
	return Turn;
}

// --- jogo ---------------------------------------------------------------------------------------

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
	const FMindSettingsDefaults& Options = MindOptions::Get();
	const FVector2D Mouse(Input->GetRawKeyValue(EKeys::MouseX), Input->GetRawKeyValue(EKeys::MouseY));
	// a Unreal entrega a vertical do direcional direito ao contrário (FSceneViewport::OnAnalogValueChanged)
	FVector2D Stick = Input->GetActionValue(Actions[TEXT("Look")]).Get<FVector2D>() * FVector2D(1.0, -1.0);
	Stick *= Stick.Size();
	const FVector2D Turn = (Mouse * Rules.MouseSens + Stick * Rules.StickSpeed * Real) * Options.InputSensitivity;
	Hero.View.Yaw = FRotator::NormalizeAxis(Hero.View.Yaw + Turn.X);
	Hero.View.Pitch = FMath::Clamp(Hero.View.Pitch + Turn.Y * (Options.bInputInvertY ? -1.0 : 1.0), MinPitch, MaxPitch);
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

void AMindPlayerController::Rumble(double Weak, double Strong, double Seconds)
{
	if (!bPad || !MindOptions::Get().bInputVibration)
	{
		return;
	}
	// nos controles de Xbox os canais grandes são o motor grave, e os pequenos o agudo
	if (Strong > 0.0)
	{
		PlayDynamicForceFeedback(Strong, Seconds, true, false, true, false);
	}
	if (Weak > 0.0)
	{
		PlayDynamicForceFeedback(Weak, Seconds, false, true, false, true);
	}
}
