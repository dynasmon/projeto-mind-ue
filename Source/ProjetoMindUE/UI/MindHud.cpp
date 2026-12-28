#include "UI/MindHud.h"

#include "Audio/MindAudio.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindVideo.h"
#include "Data/MindCatalog.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fx/MindEffects.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Player/MindHero.h"
#include "Player/MindPlayerController.h"
#include "UI/MindDeck.h"
#include "UI/MindInk.h"
#include "UI/MindMenuView.h"
#include "UI/MindOverlay.h"
#include "UI/MindPainter.h"
#include "UI/MindScreen.h"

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
	/** Dicas do original que ainda não valem: falam do mago, que entra na Fase 5. */
	constexpr int32 WarriorTips = 9;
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
	Tip = FMath::RandHelper(WarriorTips);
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
	if (UGameViewportClient* Window = GetWorld()->GetGameViewport(); Window && Screen)
	{
		Window->RemoveViewportWidgetContent(Screen.ToSharedRef());
	}
	Screen.Reset();
	View.Reset();
	Overlay.Reset();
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

bool AMindHud::IsReady() const
{
	return Deck && !UnderCurtain && GetWorld()->GetSubsystem<UMindLoading>()->IsOver();
}

// --- telas --------------------------------------------------------------------------------------

void AMindHud::HandleScene(EMindScene Scene)
{
	if (Scene == EMindScene::Result)
	{
		Menu.Open(EMindMenu::Result);
		Deaf = ResultDeaf;
		Hold(false);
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
	if (IsReady() && !Menu.IsOpen())
	{
		Menu.Open(EMindMenu::Pause, UMindMatch::Get(*GetWorld()).GetScene() == EMindScene::Fight);
		Hold(true);
	}
}

void AMindHud::PressPause()
{
	if (Menu.IsOpen() && IsReady())
	{
		Menu.Back();
	}
	else
	{
		Pause();
	}
}

void AMindHud::PressGates()
{
	if (!IsReady() || Menu.GetKind() == EMindMenu::Gates)
	{
		return;
	}
	const bool bAlone = !Menu.IsOpen();
	Menu.OpenGates(UMindMatch::Get(*GetWorld()).Level);
	if (bAlone)
	{
		Hold(true);
	}
}

void AMindHud::Choose(EMindChoice Choice, int32 Value)
{
	UMindMatch& Match = UMindMatch::Get(*GetWorld());
	switch (Choice)
	{
	case EMindChoice::Resume:
		Release();
		break;
	case EMindChoice::Again:
		Cover([this, &Match] { Match.GetScene() == EMindScene::Practice ? Match.Practice() : Match.FightAgain(); });
		break;
	case EMindChoice::Gates:
		Menu.OpenGates(Match.Level);
		break;
	case EMindChoice::Practice:
		Cover([&Match] { Match.Practice(); });
		break;
	case EMindChoice::Fight:
		Cover([&Match, Value] { Match.Fight(Value); });
		break;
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
		Overlay = MakeShared<FMindOverlay>(*Hero);
		Overlay->Listen();
		View = MakeShared<FMindMenuView>(*Hero, Menu);
	}
	Deck->bPad = View->bPad = GetPlayer().IsPad();
	Deck->bShowHelp = bShowHelp;
	AdvanceCurtain(Real);
	if (Menu.IsOpen())
	{
		Deaf -= Real;
		if (IsReady() && Deaf <= 0.0)
		{
			GetPlayer().Steer(Menu, Real);
		}
		View->Advance(Real);
	}
	else if (Loading.IsOver())
	{
		Deck->Advance(Real);
		Overlay->Advance(Real);
	}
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
		if (Menu.IsOpen())
		{
			View->Draw(Painter);
		}
		else if (bShowPanels)
		{
			Overlay->Draw(Painter, FMindLens(GetPlayer(), Painter.GetPixels()));
			Deck->Draw(Painter);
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
	else if (bShowFps)
	{
		Painter.Write(FString::Printf(TEXT("%.0f FPS  ·  %s ms  ·  pior %s ms  ·  imagem %.0f%%"), Fps, *Decimal(1000.0 / Fps), *Decimal(SlowestShown * 1000.0), MindVideo::GetImageScale() * 100.0), { Whole.X - 14.0, Whole.Y - 12.0 },
			{ .Font = EMindFont::Bold, .Size = 20.0, .Color = Clear(Kit().Gold, 0.85), .Outline = 1.0, .OutlineColor = Black(0.7), .Anchor = 1.0 });
	}
}

void AMindHud::Rehearse(FMindPainter& Painter)
{
	switch (Rehearsed++)
	{
	case 0:
		Overlay->Draw(Painter, FMindLens(GetPlayer(), Painter.GetPixels()));
		Deck->Draw(Painter);
		return;
	case 1:
		Menu.Open(EMindMenu::Pause);
		break;
	case 2:
		Menu.OpenGates(0);
		break;
	case 3:
		Menu.Open(EMindMenu::Result);
		break;
	default:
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
