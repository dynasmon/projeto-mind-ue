#include "Tools/MindMonkey.h"

#include "Algo/Count.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/MindCombat.h"
#include "Combat/MindEclipse.h"
#include "Combat/MindRequiem.h"
#include "Combat/MindTarget.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindStage.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Engine/World.h"
#include "Fx/MindFx.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformMisc.h"
#include "Horde/MindHorde.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindPlayerController.h"
#include "ProjetoMindUE.h"
#include "Tools/MindBot.h"
#include "UI/MindHud.h"
#include "UObject/UObjectArray.h"

namespace
{
	const TCHAR* SeedOption = TEXT("-MindAcaso=");
	/** A praça inteira cabe com folga dentro disto. */
	constexpr double Edge = 6000.0;
	constexpr double Floor = -150.0;
	constexpr double Roof = 3000.0;
	/** O chefe chama mais gente do que a dificuldade permite, mas não sem fim. */
	constexpr int32 MostEnemies = 26;
	/** Quantas vezes a mesma falha é contada por extenso. */
	constexpr int32 Told = 2;

	const TArray<FKey>& HoldKeys()
	{
		static const TArray<FKey> Keys = { EKeys::W, EKeys::S, EKeys::A, EKeys::D, EKeys::LeftShift, EKeys::LeftControl, EKeys::RightMouseButton };
		return Keys;
	}

	const TArray<FKey>& TapKeys()
	{
		static const TArray<FKey> Keys = {
			EKeys::SpaceBar, EKeys::E, EKeys::LeftMouseButton, EKeys::LeftMouseButton, EKeys::LeftMouseButton, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Q, EKeys::R, EKeys::MouseScrollUp, EKeys::MouseScrollDown, EKeys::C,
			EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftThumbstick };
		return Keys;
	}

	const TArray<FKey>& AcceptKeys()
	{
		static const TArray<FKey> Keys = { EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom };
		return Keys;
	}

	const TArray<FKey>& BrowseKeys()
	{
		static const TArray<FKey> Keys = { EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right, EKeys::Escape, EKeys::Gamepad_FaceButton_Right, EKeys::Tab, EKeys::Q, EKeys::E, EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::MouseScrollDown, EKeys::MouseScrollUp };
		return Keys;
	}

	/** O corpo atravessa o cenário. Com folga: encostar não conta. */
	bool IsBuried(const AMindHero& Hero)
	{
		const UCapsuleComponent& Capsule = *Hero.GetCapsuleComponent();
		const FCollisionShape Core = FCollisionShape::MakeCapsule(Capsule.GetScaledCapsuleRadius() - 12.0f, Capsule.GetScaledCapsuleHalfHeight() - 25.0f);
		return Hero.GetWorld()->OverlapAnyTestByObjectType(Capsule.GetComponentLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Core);
	}

	bool IsLost(const FVector& At)
	{
		return At.ContainsNaN() || FMath::Abs(At.X) > Edge || FMath::Abs(At.Y) > Edge || At.Z < Floor || At.Z > Roof;
	}
}

bool UMindMonkey::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FCString::Stristr(FCommandLine::Get(), SeedOption) != nullptr;
}

void UMindMonkey::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	FString Text;
	FParse::Value(FCommandLine::Get(), SeedOption, Text);
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(":"));
	Seed = Parts.IsValidIndex(0) ? FCString::Atoi(*Parts[0]) : Seed;
	Limit = Parts.IsValidIndex(1) ? FCString::Atod(*Parts[1]) : Limit;
	Random.Initialize(Seed);
	FMath::RandInit(Seed);
	FMath::SRandInit(Seed);
}

AMindHero& UMindMonkey::GetHero() const
{
	return *UMindHorde::Get(*GetWorld()).GetHero();
}

AMindHud& UMindMonkey::GetHud() const
{
	return *CastChecked<AMindHud>(GetWorld()->GetFirstPlayerController()->GetHUD());
}

// --- o que faz ----------------------------------------------------------------------------------

void UMindMonkey::Tap(const FKey& Key)
{
	MindRobot::Press(*GetWorld(), Key, IE_Pressed);
	MindRobot::Press(*GetWorld(), Key, IE_Released);
	Note(Key.ToString());
}

void UMindMonkey::Release()
{
	for (const FKey& Key : Held)
	{
		MindRobot::Press(*GetWorld(), Key, IE_Released);
	}
	Held.Reset();
}

void UMindMonkey::Mash()
{
	AMindHero& Hero = GetHero();
	if (Random.FRand() < 0.10f)
	{
		const FKey& Key = HoldKeys()[Random.RandHelper(HoldKeys().Num())];
		const bool bDown = Held.Remove(Key) == 0;
		if (bDown)
		{
			Held.Add(Key);
		}
		MindRobot::Press(*GetWorld(), Key, bDown ? IE_Pressed : IE_Released);
	}
	if (Random.FRand() < 0.22f)
	{
		Tap(TapKeys()[Random.RandHelper(TapKeys().Num())]);
	}
	if (Random.FRand() < 0.10f)
	{
		Hero.View.Yaw = FRotator::NormalizeAxis(Hero.View.Yaw + Random.FRandRange(-70.0f, 70.0f));
	}
	// a barra do especial enche e a vida oscila; o especial para os inimigos, então não pode ser o tempo todo
	if (Random.FRand() < 0.0015f)
	{
		Hero.Combat().AddPoints(1000.0);
	}
	if (Random.FRand() < 0.01f)
	{
		Hero.Heal(1000.0);
	}
	if (Random.FRand() < 0.004f && Hero.IsAlive())
	{
		Hero.TakeHit(Hero.GetHp() - 1.0, EMindHitKind::Normal, Hero.GetFeet() + FVector(100.0, 0.0, 0.0), 200.0);
	}
}

void UMindMonkey::ShakeUp()
{
	UMindMatch& Match = UMindMatch::Get(*GetWorld());
	const TCHAR* Weapons[] = { TEXT("sword_1m"), TEXT("sword_2m"), TEXT("sword_heavy"), TEXT("staff"), TEXT("ring"), TEXT("glove") };
	// no treino não há com quem lutar: volta logo aos portões
	const bool bIdle = Match.GetScene() == EMindScene::Practice && Random.FRand() < 0.7f;
	switch (bIdle ? 3 : Random.RandHelper(14))
	{
	case 0:
	case 8:
		Tap(EKeys::Escape);
		break;
	case 1:
	case 9:
		Tap(EKeys::Tab);
		break;
	case 2:
		Note(TEXT("recomeço"));
		++Fights;
		Match.FightAgain();
		break;
	case 3:
		Note(TEXT("luta"));
		++Fights;
		Match.Fight(Random.RandHelper(4));
		break;
	case 4:
		Note(TEXT("treino"));
		Match.Practice();
		break;
	case 5:
		Note(TEXT("arma"));
		GetHero().Equip(Weapons[Random.RandHelper(UE_ARRAY_COUNT(Weapons))]);
		break;
	case 6:
		// a onda toda cai de uma vez, para a partida andar
		Note(TEXT("todos caem"));
		for (AMindEnemy* Enemy : TArray<TObjectPtr<AMindEnemy>>(UMindHorde::Get(*GetWorld()).Living))
		{
			Enemy->GetTarget().Strike({ 99999, EMindHitKind::Heavy, 300.0, Enemy->GetTarget().GetCenter(), MindMath::Flat(Enemy->GetFeet() - GetHero().GetFeet()).GetSafeNormal() });
		}
		break;
	case 7:
		Note(TEXT("primeira tela"));
		Match.Menu();
		break;
	default:
		// na maioria das vezes, nada: a luta precisa de tempo para acontecer
		break;
	}
}

void UMindMonkey::Browse()
{
	if (Random.FRand() > 0.12f)
	{
		return;
	}
	const FMindMenu& Menu = GetHud().GetMenu();
	const bool bAccept = Random.FRand() < 0.35f && Menu.GetMarked().Choice != EMindChoice::Quit;
	const TArray<FKey>& Keys = bAccept ? AcceptKeys() : BrowseKeys();
	Tap(Keys[Random.RandHelper(Keys.Num())]);
}

// --- o que confere ------------------------------------------------------------------------------

void UMindMonkey::Note(const FString& What)
{
	Recent.Add(FString::Printf(TEXT("%.1f %s"), Clock, *What));
	if (Recent.Num() > 10)
	{
		Recent.RemoveAt(0);
	}
}

void UMindMonkey::Fail(const TCHAR* What, const FString& Detail)
{
	if (++Failures.FindOrAdd(What) <= Told)
	{
		UE_LOGF(LogMind, Error, "Acaso: falha em %.1f s: %ls %ls | antes: %ls", Clock, What, *Detail, *FString::Join(Recent, TEXT(", ")));
	}
}

void UMindMonkey::Watch(const TCHAR* What, bool bWrong, double Allowed, double Delta)
{
	double& Age = Watches.FindOrAdd(What);
	Age = bWrong ? Age + Delta : 0.0;
	if (Age > Allowed)
	{
		Fail(What);
		Age = 0.0;
	}
}

void UMindMonkey::Inspect(double Delta)
{
	const UWorld& World = *GetWorld();
	const AMindPlayerController& Player = *CastChecked<AMindPlayerController>(World.GetFirstPlayerController());
	const FMindMenu& Menu = GetHud().GetMenu();
	const UMindMatch& Match = UMindMatch::Get(World);
	const UMindHorde& Horde = UMindHorde::Get(World);
	AMindHero& Hero = GetHero();
	const bool bSpecial = Hero.Combat().IsInSpecial();
	const bool bRunning = !World.IsPaused();

	Watch(TEXT("o tempo ficou lento"), bRunning && (World.GetWorldSettings()->GetEffectiveTimeDilation() < 0.95f || UMindStage::Get(World).EnemyTime < 0.95), 9.0, Delta);
	Watch(TEXT("parado sem tela aberta"), World.IsPaused() && !Menu.IsOpen(), 0.5, Delta);
	Watch(TEXT("a luta anda atrás da pausa"), bRunning && Menu.GetKind() == EMindMenu::Pause, 0.5, Delta);
	Watch(TEXT("o cursor do mouse ficou na luta"), Player.ShouldShowMouseCursor() && !Menu.IsOpen(), 0.5, Delta);
	const EMindCameraMode Mode = CastChecked<AMindCameraManager>(Player.PlayerCameraManager)->GetMode();
	const bool bArsenal = Menu.GetKind() == EMindMenu::Arsenal;
	Watch(TEXT("o herói não obedece"), bRunning && Match.GetScene() != EMindScene::Result && Match.GetScene() != EMindScene::Menu && !Hero.bControlEnabled, 1.0, Delta);
	Watch(TEXT("o herói obedece atrás da primeira tela"), Match.GetScene() == EMindScene::Menu && Hero.bControlEnabled, 0.5, Delta);
	Watch(TEXT("a primeira tela fechou e nada começou"), Match.GetScene() == EMindScene::Menu && !Menu.IsOpen(), 0.5, Delta);
	Watch(TEXT("a vitrine ficou na luta"), Match.GetScene() != EMindScene::Menu && !bArsenal && Hero.IsShowcase(), 0.5, Delta);
	Watch(TEXT("a câmera não voltou para trás do herói"), Match.GetScene() != EMindScene::Menu && !bArsenal && Mode != EMindCameraMode::Follow, 0.5, Delta);
	Watch(TEXT("o arsenal fechou e o jogador continua solto na pausa"), Player.RunsInPause() && !bArsenal, 0.5, Delta);
	Watch(TEXT("o herói ficou intocável sem especial"), bRunning && Hero.IsGhost() && !bSpecial, 1.0, Delta);
	Watch(TEXT("o herói entrou no cenário"), bRunning && IsBuried(Hero), 0.3, Delta);
	Watch(TEXT("o corpo do herói sumiu"), bRunning && !Hero.Parts[0]->IsVisible() && !bSpecial, 1.0, Delta);
	Watch(TEXT("a onda acabou e a próxima não vem"), bRunning && Horde.GetPhase() == EMindPhase::Fight && Horde.GetLeft() == 0, 1.0, Delta);
	Watch(TEXT("a pausa entre ondas não acaba"), bRunning && Horde.GetPhase() == EMindPhase::Breath && Horde.GetWait() <= 0.0, 1.0, Delta);
	Watch(TEXT("a partida acabou e o resultado não vem"), bRunning && Match.GetScene() == EMindScene::Fight && !Horde.IsActive(), 6.0, Delta);
	Watch(TEXT("caiu no treino e não voltou"), bRunning && Match.GetScene() == EMindScene::Practice && !Hero.IsAlive(), 8.0, Delta);
	Watch(TEXT("inimigos no treino"), Match.GetScene() == EMindScene::Practice && Horde.Living.Num() > 0, 0.5, Delta);
	Watch(TEXT("inimigos demais"), Horde.Living.Num() > MostEnemies, 0.0, Delta);

	const int64 Holders = Algo::CountIf(Horde.Living, [](const AMindEnemy* Enemy) { return Enemy->HoldsTurn(); });
	Turns += Holders;
	Watch(TEXT("a vez de atacar se perdeu"), Holders != Horde.GetTurns(), 0.2, Delta);
	if (Hero.GetHp() > Hero.GetMaxHp() || Hero.IsAlive() != Hero.GetHp() > 0.0)
	{
		Fail(TEXT("vida que não fecha"), FString::Printf(TEXT("%.1f de %.0f, de pé: %d"), Hero.GetHp(), Hero.GetMaxHp(), Hero.IsAlive()));
	}
	if (IsLost(Hero.GetFeet()))
	{
		Fail(TEXT("herói fora do mundo"), Hero.GetFeet().ToString());
		Hero.PlaceAt(FVector::ZeroVector, -90.0);
	}
	if (IsLost(Player.PlayerCameraManager->GetCameraLocation()))
	{
		Fail(TEXT("câmera fora do mundo"), Player.PlayerCameraManager->GetCameraLocation().ToString());
	}
	for (AMindEnemy* Enemy : Horde.Living)
	{
		if (IsLost(Enemy->GetFeet()))
		{
			Fail(TEXT("inimigo fora do mundo"), Enemy->GetData().Id.ToString() + TEXT(" ") + Enemy->GetFeet().ToString());
			Enemy->PlaceAt(FVector::ZeroVector, 0.0);
		}
	}
}

void UMindMonkey::Finish()
{
	if (const int32 Lit = GetWorld()->GetSubsystem<UMindFx>()->CountActive(120.0))
	{
		Fail(TEXT("efeitos esquecidos acesos"), FString::FromInt(Lit));
	}
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	int32 Total = 0;
	for (const auto& [What, Count] : Failures)
	{
		Total += Count;
	}
	UE_LOGF(LogMind, Display, "Acaso: semente %d: %.0f s de jogo, %d falhas, %d lutas, %d telas, %d especiais, %.0f s de inimigos com a vez, %d atores (%d no começo), %d objetos", Seed, Clock, Total, Fights, Screens, Specials, Turns * FApp::GetFixedDeltaTime(), GetWorld()->GetActorCount(), FirstActors, GUObjectArray.GetObjectArrayNumMinusAvailable());
	Limit = 0.0;
	FPlatformMisc::RequestExitWithStatus(false, Total > 0 ? 1 : 0);
}

void UMindMonkey::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Limit <= 0.0 || !UMindHorde::Get(*GetWorld()).GetHero() || !GetWorld()->GetSubsystem<UMindLoading>()->IsOver())
	{
		return;
	}
	if (Clock == 0.0)
	{
		FirstActors = GetWorld()->GetActorCount();
		GetHero().Requiem().OnBeat.AddWeakLambda(this, [this](EMindRequiemBeat Beat, const FVector&, const FVector&) { Specials += Beat == EMindRequiemBeat::Started; });
		GetHero().Eclipse().OnBeat.AddWeakLambda(this, [this](EMindEclipseBeat Beat, int32) { Specials += Beat == EMindEclipseBeat::Started; });
		++Fights;
		UMindMatch::Get(*GetWorld()).Fight(Random.RandHelper(4));
	}
	const double Real = FApp::GetDeltaTime();
	Clock += Real;
	Inspect(Real);
	const bool bOpen = GetHud().GetMenu().IsOpen();
	Screens += bOpen && !bWasOpen;
	bWasOpen = bOpen;
	if (Stopped > 0.0)
	{
		if (Clock >= Stopped + Rest)
		{
			Finish();
		}
	}
	else if (bOpen)
	{
		// a tela que abre solta as teclas: aqui também
		Held.Reset();
		Browse();
	}
	else
	{
		Mash();
		NextShake -= Real;
		if (NextShake <= 0.0)
		{
			NextShake = Random.FRandRange(0.4f, 9.0f);
			ShakeUp();
		}
	}
	if (Clock >= Limit && Stopped == 0.0 && !bOpen)
	{
		Stopped = Clock;
		Release();
		UMindMatch::Get(*GetWorld()).Practice();
	}
}

TStatId UMindMonkey::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindMonkey, STATGROUP_Tickables);
}
