#include "UI/MindHud.h"

#include "Audio/MindAudio.h"
#include "Audio/MindMusic.h"
#include "Core/MindLessons.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Core/MindVideo.h"
#include "Data/MindCatalog.h"
#include "Data/MindWeaponData.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fx/MindEffects.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Player/MindBindings.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroAnim.h"
#include "Player/MindPlayerController.h"
#include "UI/MindArsenal.h"
#include "UI/MindDeck.h"
#include "UI/MindInk.h"
#include "UI/MindLessonBoard.h"
#include "UI/MindMenuView.h"
#include "UI/MindOverlay.h"
#include "UI/MindPainter.h"
#include "UI/MindScreen.h"
#include "UI/MindSheets.h"

using namespace MindInk;

namespace
{
	/** Acima do que o motor puser na tela. */
	constexpr int32 ScreenOrder = 10;
	/** A cortina: fecha, segura e abre. */
	constexpr double CurtainShut = 0.32;
	constexpr double CurtainHold = 0.12;
	constexpr double CurtainOpen = 0.5;
	/** O resultado abre sozinho, no meio dos golpes. */
	constexpr double ResultDeaf = 0.8;
	/** A primeira tela se apaga; depois os painéis da luta esperam a câmera chegar e aparecem. */
	constexpr double LeaveTime = 0.45;
	constexpr double PanelWait = 0.7;
	constexpr double PanelFade = 0.8;
	/** O aviso fica e some. */
	constexpr double ToastHold = 1.1;
	constexpr double ToastFade = 0.4;
}

AMindHud::AMindHud()
{
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShowHUD = false;
	Menu.OnChosen = [this](EMindChoice Choice, int32 Value) { Choose(Choice, Value); };
	Menu.OnSound = [this](FName Sound) { GetWorld()->GetSubsystem<UMindAudio>()->Play(Sound); };
}

void AMindHud::BeginPlay()
{
	Super::BeginPlay();
	Tip = FMath::RandHelper(MindData::Rules().Loading.Tips.Num());
	// com o mundo parado a imagem continua se acumulando de um quadro para o outro; sem isto o arsenal fica granulado
	GetWorld()->bIsCameraMoveableWhenPaused = true;
	Rosace.Reset(UMaterialInstanceDynamic::Create(MindData::Catalog(TEXT("Fx")).Find<UMaterialInterface>(TEXT("rosace")), nullptr));
	UMindMatch::Get(*GetWorld()).OnScene.AddUObject(this, &AMindHud::HandleScene);
	if (UGameViewportClient* Window = GetWorld()->GetGameViewport())
	{
		Screen = SNew(SMindScreen).Draw([this](FMindPainter& Painter) { Draw(Painter); });
		Window->AddViewportWidgetContent(Screen.ToSharedRef(), ScreenOrder);
	}
}

void AMindHud::EndPlay(const EEndPlayReason::Type Reason)
{
	MindOptions::Save();
	if (UGameViewportClient* Window = GetWorld()->GetGameViewport(); Window && Screen)
	{
		Window->RemoveViewportWidgetContent(Screen.ToSharedRef());
	}
	Screen.Reset();
	View.Reset();
	Overlay.Reset();
	Board.Reset();
	Deck.Reset();
	Super::EndPlay(Reason);
}

AMindPlayerController& AMindHud::GetPlayer() const
{
	return *CastChecked<AMindPlayerController>(PlayerOwner);
}

AMindHero* AMindHud::GetHero() const
{
	return GetPlayer().GetHero();
}

AMindCameraManager& AMindHud::GetCamera() const
{
	return *CastChecked<AMindCameraManager>(GetPlayer().PlayerCameraManager);
}

bool AMindHud::IsReady() const
{
	return Deck && !UnderCurtain && GetWorld()->GetSubsystem<UMindLoading>()->IsOver();
}

// --- telas --------------------------------------------------------------------------------------

void AMindHud::HandleScene(EMindScene Scene)
{
	if (Scene == EMindScene::Menu)
	{
		Menu.Open(EMindMenu::Main);
		Hold(false);
	}
	else if (Scene == EMindScene::Result)
	{
		Menu.Open(EMindMenu::Result);
		Deaf = ResultDeaf;
		Hold(false);
	}
	else if (Menu.IsOpen() && Leaving <= 0.0)
	{
		// a partida começou por fora das telas, como nos ensaios
		Release();
	}
}

void AMindHud::HandleEquipped(const UMindWeaponData& Weapon)
{
	MindOptions::Change([&](FMindSettingsDefaults& Options)
	{
		Options.PlayerClass = Weapon.HeroClass;
		(Weapon.HeroClass == EMindHeroClass::Mage ? Options.PlayerFocus : Options.PlayerWeapon) = Weapon.Id;
	});
	if (!Menu.IsOpen())
	{
		Toast(Weapon.DisplayName.ToString());
	}
}

void AMindHud::Hold(bool bStopWorld)
{
	GetPlayer().SetPause(bStopWorld);
	GetPlayer().SetMenuMode(true);
}

void AMindHud::Release()
{
	Menu.Close();
	GetPlayer().SetPause(false);
	GetPlayer().SetMenuMode(false);
}

void AMindHud::Pause()
{
	if (Leaving > 0.0)
	{
		Leaving = 0.0;
		Menu.Close();
	}
	if (IsReady() && !Menu.IsOpen())
	{
		Menu.Open(EMindMenu::Pause, UMindMatch::Get(*GetWorld()).GetScene() == EMindScene::Fight);
		Hold(true);
		Menu.OnSound(TEXT("ui_open"));
	}
}

// --- arsenal ---

void AMindHud::PressArsenal()
{
	if (Menu.GetKind() == EMindMenu::Arsenal && IsReady())
	{
		Menu.Back();
	}
	else if (!Menu.IsOpen() && IsReady() && GetHero()->IsCalm())
	{
		OpenArsenal();
	}
}

/** O mundo espera, mas o herói continua vivo: a câmera vem para a frente dele e ele mostra a arma e a roupa. */
void AMindHud::OpenArsenal()
{
	AMindHero& Hero = *GetHero();
	Hero.bControlEnabled = false;
	Hero.SetShowcase(true, true);
	GetCamera().SetMode(EMindCameraMode::Showcase);
	// começa de frente para a câmera
	Hero.ShowcaseTurn = FMath::FindDeltaAngleDegrees(Hero.GetActorRotation().Yaw, GetCamera().GetShowcaseYaw());
	GetPlayer().RunInPause(true);
	Menu.OpenTabs(EMindMenu::Arsenal, MindArsenal::GetTabs(), [&Hero](int32 Tab) { return MindArsenal::Make(Hero, Tab); });
	Hold(true);
	Menu.OnSound(TEXT("ui_open"));
}

void AMindHud::CloseArsenal()
{
	GetHero()->SetShowcase(false);
	GetCamera().SetMode(EMindCameraMode::Follow);
	GetPlayer().RunInPause(false);
	Release();
	MindOptions::Save();
	// a tecla que fechou a tela não vira golpe
	GiveBack = 2;
}

void AMindHud::AdvanceArsenal(double Real)
{
	AMindHero& Hero = *GetHero();
	if (Menu.GetKind() == EMindMenu::Arsenal)
	{
		Hero.bShowcaseArmed = Menu.GetTab() == 0;
		Hero.ShowcaseTurn += GetPlayer().TakeSpin();
		Hero.AdvanceShowcase(Real);
	}
	else if (GiveBack > 0 && --GiveBack == 0)
	{
		Hero.bControlEnabled = true;
	}
}

// --- pedidos de quem controla ---

void AMindHud::Hear(const FKey& Key)
{
	if (Key == EKeys::Escape || MindBindings::CanUse(Key))
	{
		Menu.Hear(Key);
	}
}

void AMindHud::ToggleFootIk()
{
	if (UMindHeroAnim* Anim = !Menu.IsOpen() && GetHero() ? GetHero()->Anim() : nullptr)
	{
		Anim->bFootIk = !Anim->bFootIk;
		Toast(Anim->bFootIk ? TEXT("Apoio dos pés: ligado") : TEXT("Apoio dos pés: desligado"));
	}
}

void AMindHud::Toast(const FString& Text)
{
	ToastText = Text;
	ToastAge = 0.0;
}

void AMindHud::PressPause()
{
	if (Menu.IsOpen() && IsReady() && Leaving <= 0.0)
	{
		Menu.Back();
	}
	else
	{
		Pause();
	}
}

void AMindHud::Choose(EMindChoice Choice, int32 Value)
{
	UMindMatch& Match = UMindMatch::Get(*GetWorld());
	switch (Choice)
	{
	case EMindChoice::Resume:
		GetHero()->IsShowcase() ? CloseArsenal() : Release();
		break;
	case EMindChoice::Again:
		Cover([&Match] { Match.GetScene() == EMindScene::Practice ? Match.Practice() : Match.FightAgain(); });
		break;
	case EMindChoice::Gates:
		Menu.OpenGates(Match.Level);
		break;
	case EMindChoice::Practice:
		Start([&Match] { Match.Practice(); });
		break;
	case EMindChoice::Fight:
		MindOptions::Change([&](FMindSettingsDefaults& Options) { Options.HordeDifficulty = Value; });
		MindOptions::Save();
		Start([&Match, Value] { Match.Fight(Value); });
		break;
	case EMindChoice::Main:
		Cover([&Match] { Match.Menu(); });
		break;
	case EMindChoice::Options:
		Menu.OpenTabs(EMindMenu::Options, MindSheets::GetOptionTabs(), MindSheets::MakeOptions);
		break;
	case EMindChoice::Credits:
		Menu.OpenTabs(EMindMenu::Credits, {}, [](int32) { return MindSheets::MakeCredits(); });
		break;
	case EMindChoice::Restore:
		MindOptions::Restore();
		MindBindings::Rebuild();
		Menu.Refill();
		break;
	case EMindChoice::Back:
		MindOptions::Save();
		break;
	case EMindChoice::Become:
		GetHero()->SetHeroClass(static_cast<EMindHeroClass>(Value));
		Menu.Refill();
		break;
	case EMindChoice::Equip:
		GetHero()->Pick(GetHero()->GetArsenal()[Value]);
		break;
	case EMindChoice::Holster:
	{
		FMindLook Look = GetHero()->GetLook();
		Look.bHolster = !Look.bHolster;
		GetHero()->Wear(Look);
		MindOptions::Change([&](FMindSettingsDefaults& Options) { Options.bPlayerHolster = Look.bHolster; });
		break;
	}
	case EMindChoice::Class:
		GetHero()->SetHeroClass(GetHero()->IsMage() ? EMindHeroClass::Warrior : EMindHeroClass::Mage);
		break;
	case EMindChoice::Weapon:
		GetHero()->SwapWeapon(Value);
		break;
	case EMindChoice::Quit:
		Cover([this] { UKismetSystemLibrary::QuitGame(this, PlayerOwner, EQuitPreference::Quit, false); });
		break;
	default:
		break;
	}
}

void AMindHud::Cover(TFunction<void()> Do)
{
	UnderCurtain = MoveTemp(Do);
	CurtainAge = 0.0;
}

void AMindHud::Start(TFunction<void()> Do)
{
	if (UMindMatch::Get(*GetWorld()).GetScene() != EMindScene::Menu)
	{
		Cover(MoveTemp(Do));
		return;
	}
	Leaving = LeaveTime;
	PanelAge = 0.0;
	GetPlayer().SetMenuMode(false);
	Do();
}

// --- a cada quadro ------------------------------------------------------------------------------

void AMindHud::AdvanceCurtain(double Real)
{
	CurtainAge += Real;
	if (UnderCurtain)
	{
		Curtain = FMath::Min(CurtainAge / CurtainShut, 1.0);
		if (Curtain >= 1.0)
		{
			const TFunction<void()> Do = MoveTemp(UnderCurtain);
			UnderCurtain = nullptr;
			CurtainAge = 0.0;
			Release();
			Do();
		}
	}
	else
	{
		Curtain = FMath::Clamp(1.0 - (CurtainAge - CurtainHold) / CurtainOpen, 0.0, FMath::Min(Curtain, 1.0));
	}
}

void AMindHud::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Real = FApp::GetDeltaTime();
	const UMindLoading& Loading = *GetWorld()->GetSubsystem<UMindLoading>();
	CountFrames(Real);
	Rosace->SetVectorParameterValue(TEXT("Look"), FLinearColor(Loading.GetProgress(), 1.25f, 1.0f, 0.0f));
	AMindHero* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	if (!Deck)
	{
		Deck = MakeShared<FMindDeck>(*Hero);
		Deck->Listen();
		Board = MakeShared<FMindLessonBoard>(*Hero);
		Board->Listen();
		UMindLessons& Lessons = UMindLessons::Get(*GetWorld());
		Lessons.OnDone.AddWeakLambda(this, [this, &Lessons](FName)
		{
			if (Lessons.CountDone() == Lessons.GetTasks().Num())
			{
				Toast(TEXT("Treino completo"));
			}
		});
		Overlay = MakeShared<FMindOverlay>(*Hero);
		Overlay->Listen();
		View = MakeShared<FMindMenuView>(*Hero, Menu);
		Hero->OnEquipped.AddUObject(this, &AMindHud::HandleEquipped);
	}
	Deck->bPad = Board->bPad = View->bPad = GetPlayer().IsPad();
	View->Fps = Fps;
	AdvanceCurtain(Real);
	if (!Loading.IsOver())
	{
		return;
	}
	if (Menu.IsOpen() && Leaving <= 0.0)
	{
		Deaf -= Real;
		if (IsReady() && Deaf <= 0.0)
		{
			GetPlayer().Steer(Menu, Real);
		}
	}
	else
	{
		PanelAge += Real;
		ToastAge += Real;
		Deck->Advance(Real);
		Board->Advance(Real);
		Overlay->Advance(Real);
	}
	if (Leaving > 0.0 && (Leaving -= Real) <= 0.0)
	{
		Menu.Close();
	}
	UMindMusic::Get(*GetWorld()).Muffle(Menu.IsOpen() && Leaving <= 0.0 && UMindMatch::Get(*GetWorld()).GetScene() != EMindScene::Menu);
	View->Presence = Leaving > 0.0 ? Leaving / LeaveTime : 1.0;
	View->Advance(Real);
	AdvanceArsenal(Real);
}

void AMindHud::CountFrames(double Real)
{
	FpsTime += Real;
	++FpsFrames;
	Slowest = FMath::Max(Slowest, Real);
	if (FpsTime >= 0.5)
	{
		Fps = FpsFrames / FpsTime;
		SlowestShown = Slowest;
		FpsTime = Slowest = 0.0;
		FpsFrames = 0;
	}
}

// --- desenho ------------------------------------------------------------------------------------

void AMindHud::Draw(FMindPainter& Painter)
{
	const UMindLoading& Loading = *GetWorld()->GetSubsystem<UMindLoading>();
	const FVector2D Whole(Painter.GetWide(), Painter.GetTall());
	if (Loading.GetCover() < 1.0 && Deck)
	{
		if (bShowPanels && (!Menu.IsOpen() || Leaving > 0.0))
		{
			Painter.Alpha = FMath::Clamp((PanelAge - PanelWait) / PanelFade, 0.0, 1.0);
			Overlay->Draw(Painter, FMindLens(GetPlayer(), Painter.GetPixels()));
			Deck->Draw(Painter);
			Board->Draw(Painter);
			Painter.Alpha = 1.0;
		}
		if (const double Seen = FMath::Min((ToastHold + ToastFade - ToastAge) / ToastFade, 1.0); Seen > 0.0 && !Menu.IsOpen())
		{
			Painter.Write(ToastText, { Whole.X * 0.5, Whole.Y - 252.0 }, { .Font = EMindFont::Strong, .Size = 36.0, .Color = Clear(Kit().Ivory, Seen), .Outline = 2.0, .OutlineColor = Black(0.5), .Anchor = 0.5 });
		}
		if (Menu.IsOpen())
		{
			View->Draw(Painter);
		}
		Painter.Fill(FVector2D::ZeroVector, Whole, Black(Curtain));
	}
	if (Loading.GetCover() > 0.0)
	{
		if (Deck && Loading.IsShowing())
		{
			Rehearse(Painter);
		}
		DrawLoading(Painter, Loading);
	}
	else if (MindOptions::Get().bVideoShowFps)
	{
		Painter.Write(FString::Printf(TEXT("%.0f FPS  ·  %s ms  ·  pior %s ms  ·  3D %.0f%%"), Fps, *Decimal(1000.0 / Fps), *Decimal(SlowestShown * 1000.0), MindVideo::GetImageScale() * 100.0), { 12.0, 24.0 },
			{ .Font = EMindFont::Bold, .Size = 22.0, .Color = Kit().Gold, .Outline = 1.0, .OutlineColor = Black(0.7) });
	}
}

void AMindHud::Rehearse(FMindPainter& Painter)
{
	AMindHero& Hero = *GetHero();
	const auto Turn = [this](int32 Tabs)
	{
		for (int32 I = 0; I < Tabs; ++I)
		{
			Menu.Turn(1);
		}
	};
	const TFunction<void(FName)> Sound = MoveTemp(Menu.OnSound);
	Menu.OnSound = [](FName) {};
	switch (const int32 Which = Rehearsed++)
	{
	case 0:
		Overlay->Draw(Painter, FMindLens(GetPlayer(), Painter.GetPixels()));
		Deck->Draw(Painter);
		Board->Advance(10.0);
		Board->Draw(Painter);
		break;
	case 1:
		Menu.Open(EMindMenu::Main);
		break;
	case 2:
		Menu.Open(EMindMenu::Pause);
		break;
	case 3:
		Menu.Open(EMindMenu::Result);
		break;
	case 4:
		Menu.OpenGates(0);
		break;
	case 5:
	case 6:
	case 7:
	case 8:
		Menu.OpenTabs(EMindMenu::Options, MindSheets::GetOptionTabs(), MindSheets::MakeOptions);
		Turn(Which - 5);
		break;
	case 9:
		Menu.OpenTabs(EMindMenu::Credits, {}, [](int32) { return MindSheets::MakeCredits(); });
		break;
	case 10:
	case 11:
		Menu.OpenTabs(EMindMenu::Arsenal, MindArsenal::GetTabs(), [&Hero](int32 Tab) { return MindArsenal::Make(Hero, Tab); });
		Turn(Which - 10);
		break;
	default:
		break;
	}
	Menu.OnSound = Sound;
	if (!Menu.IsOpen())
	{
		return;
	}
	// já aberta de todo: transparente, nada seria desenhado
	View->Advance(10.0);
	View->Draw(Painter);
	Menu.Close();
}

/** As doze pétalas da rosácea acendem conforme o carregamento avança. */
void AMindHud::DrawLoading(FMindPainter& Painter, const UMindLoading& Loading) const
{
	Painter.Alpha = Loading.GetCover();
	const FVector2D Whole(Painter.GetWide(), Painter.GetTall());
	const double Middle = Whole.X * 0.5;
	Painter.Fill(FVector2D::ZeroVector, Whole, MindEffects::Hex(TEXT("080406")));
	// a imagem cobre a tela inteira, sem deformar
	const FVector2D Size = Painter.GetSize(TEXT("plaza"));
	const FVector2D Grown = Size * FMath::Max(Whole.X / Size.X, Whole.Y / Size.Y);
	Painter.Picture(TEXT("plaza"), (Whole - Grown) * 0.5, Grown, MindEffects::Hex(TEXT("7c6a70")));
	Painter.Fill({ 0.0, Whole.Y * 0.35 }, { Whole.X, Whole.Y * 0.65 }, MindEffects::Color(0.02, 0.0, 0.005, 0.0), MindEffects::Color(0.02, 0.0, 0.005, 0.94));

	const FMindPainter::FAt Page(Painter, { 0.0, Painter.GetPageTop() });
	const FVector2D Heart(Middle, 330.0);
	constexpr double Round = 430.0;
	constexpr double Glazed = Round * 97.0 / 130.0;
	Painter.Pane(*Rosace, Heart - Glazed * 0.5, FVector2D(Glazed));
	Painter.Picture(TEXT("medal"), Heart - Round * 0.5, FVector2D(Round));
	Painter.Write(TEXT("Mind"), { Middle, 684.0 }, { .Font = EMindFont::Logo, .Size = 150.0, .Color = Kit().Ivory, .Anchor = 0.5 });
	Painter.Ornament({ Middle, 754.0 }, 380.0, true);
	double Y = 830.0;
	for (const FString& Line : Painter.Wrap(MindData::Rules().Loading.Tips[Tip].ToString(), EMindFont::Body, 30.0, 1100.0))
	{
		Painter.Write(Line, { Middle, Y }, { .Font = EMindFont::Body, .Size = 30.0, .Color = Kit().Text, .Anchor = 0.5 });
		Y += 38.0;
	}
	if (Loading.IsFirstTime())
	{
		Painter.Write(TEXT("Preparando os efeitos para a sua placa de vídeo. Só demora na primeira vez."), { Middle, 1010.0 }, { .Font = EMindFont::Body, .Size = 24.0, .Color = Kit().Muted, .Anchor = 0.5 });
	}
}
