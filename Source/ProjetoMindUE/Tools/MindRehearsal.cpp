#include "Tools/MindRehearsal.h"

#include "Audio/MindMusic.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Combat/MindCombat.h"
#include "Combat/MindDummy.h"
#include "Combat/MindGuns.h"
#include "Combat/MindTarget.h"
#include "Core/MindLoading.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Core/MindRecords.h"
#include "Core/MindScore.h"
#include "Core/MindVideo.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindWeaponData.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "DynamicRHI.h"
#include "Enemies/MindEnemy.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Horde/MindHorde.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Player/MindBindings.h"
#include "Player/MindCameraManager.h"
#include "Player/MindHero.h"
#include "Player/MindHeroMovement.h"
#include "Player/MindPlayerController.h"
#include "ProjetoMindUE.h"
#include "Tools/MindFakePad.h"
#include "UI/MindHud.h"
#include "UI/MindKeys.h"
#include "UI/MindPainter.h"
#include "RenderTimer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "World/MindWeather.h"

#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
	const FName Raider = TEXT("goblin_ladino");
	/** Quadros até o Lumen, as sombras e o TSR assentarem. */
	constexpr int32 SettleFrames = 120;

	TArray<double> Numbers(const FJsonObject& Object, const TCHAR* Key)
	{
		TArray<double> Result;
		for (const TSharedPtr<FJsonValue>& Value : Object.GetArrayField(Key))
		{
			Result.Add(Value->AsNumber());
		}
		return Result;
	}

	TSharedPtr<FJsonValue> Say(const FString& Value) { return MakeShared<FJsonValueString>(Value); }
	TSharedPtr<FJsonValue> Say(const TCHAR* Value) { return Say(FString(Value)); }
	TSharedPtr<FJsonValue> Say(double Value) { return MakeShared<FJsonValueNumber>(Value); }
	TSharedPtr<FJsonValue> Say(bool bValue) { return MakeShared<FJsonValueBoolean>(bValue); }

	FString Spell(const FJsonValue& Value)
	{
		switch (Value.Type)
		{
		case EJson::Number: return FString::SanitizeFloat(Value.AsNumber());
		case EJson::Boolean: return Value.AsBool() ? TEXT("sim") : TEXT("não");
		case EJson::Array: return FString::Printf(TEXT("de %s a %s"), *Spell(*Value.AsArray()[0]), *Spell(*Value.AsArray()[1]));
		default: return FString::Printf(TEXT("'%s'"), *Value.AsString());
		}
	}

	bool IsSame(const FJsonValue& Got, const FJsonValue& Want)
	{
		if (Want.Type == EJson::Array)
		{
			return Got.Type == EJson::Number && Got.AsNumber() >= Want.AsArray()[0]->AsNumber() && Got.AsNumber() <= Want.AsArray()[1]->AsNumber();
		}
		return Got.Type == Want.Type && (Got.Type == EJson::Number ? FMath::IsNearlyEqual(Got.AsNumber(), Want.AsNumber(), 0.001) : Spell(Got).Equals(Spell(Want), ESearchCase::CaseSensitive));
	}

	const TCHAR* GetScreenName(EMindMenu Kind)
	{
		const TCHAR* const Names[] = { TEXT("nenhuma"), TEXT("primeira"), TEXT("pausa"), TEXT("portoes"), TEXT("resultado"), TEXT("opcoes"), TEXT("creditos"), TEXT("arsenal") };
		return Names[static_cast<int32>(Kind)];
	}

	/** Onde a interface guarda as letras já desenhadas. Apagá-las e refazê-las no meio da luta custa um quadro inteiro. */
	FSlateFontCache& Letters() { return *FSlateApplication::Get().GetRenderer()->GetFontCache(); }

	const TCHAR* GetSceneName(EMindScene Scene)
	{
		const TCHAR* const Names[] = { TEXT("primeira"), TEXT("treino"), TEXT("luta"), TEXT("resultado") };
		return Names[static_cast<int32>(Scene)];
	}
}

bool UMindRehearsal::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FCString::Stristr(FCommandLine::Get(), TEXT("-MindEnsaio=")) != nullptr;
}

void UMindRehearsal::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	Wait = SettleFrames;
	World.GetSubsystem<UMindWeather>()->bStorm = false;
	FString File, Text;
	FParse::Value(FCommandLine::Get(), TEXT("-MindEnsaio="), File);
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
	{
		UE_LOGF(LogMind, Error, "Ensaio: não leu %ls", *File);
		FPlatformMisc::RequestExit(false);
		return;
	}
	Json->TryGetBoolField(TEXT("teclado"), bKeyboard);
	if (Json->HasField(TEXT("abertura")))
	{
		Openings = Numbers(*Json, TEXT("abertura"));
	}
	Json->TryGetBoolField(TEXT("menu"), World.GetSubsystem<UMindLoading>()->bToMenu);
	if (Json->HasField(TEXT("opcoes")))
	{
		for (const auto& Pair : Json->GetObjectField(TEXT("opcoes"))->Values)
		{
			Options.Add(FName(*FString(Pair.Key)), Pair.Value->AsString());
		}
		// a classe, a arma e a roupa têm de valer antes de o herói nascer
		SetOptions();
	}
	Folder = FPaths::ConvertRelativePathToFull(Json->HasField(TEXT("saida")) ? Json->GetStringField(TEXT("saida")) : FPaths::ProjectSavedDir() / TEXT("Ensaios"));
	for (const TSharedPtr<FJsonValue>& Step : Json->GetArrayField(TEXT("cena")))
	{
		const TSharedPtr<FJsonObject>& Added = Steps.Add_GetRef(Step->AsObject());
		if (Added->HasField(TEXT("depois")))
		{
			Added->SetNumberField(TEXT("t"), Added->GetNumberField(TEXT("depois")) + (Steps.Num() > 1 ? Steps[Steps.Num() - 2]->GetNumberField(TEXT("t")) : 0.0));
		}
	}
	for (const TCHAR* Id : { TEXT("Hero"), TEXT("Goblin"), TEXT("Ork"), TEXT("Portal"), TEXT("Weapons"), TEXT("Dummies"), TEXT("Fx") })
	{
		MindData::Catalog(Id);
	}
	Letters().OnReleaseResources().AddWeakLambda(this, [this](const FSlateFontCache&)
	{
		// atrás da tela de carregamento ninguém vê; no editor, é lá que o motor acerta o idioma
		if (GetWorld()->GetSubsystem<UMindLoading>()->IsOver())
		{
			++Wrong;
			UE_LOGF(LogMind, Error, "Ensaio: o motor apagou as letras prontas da interface, aos %.2f s", Clock);
		}
	});
}

void UMindRehearsal::SetOptions() const
{
	for (const auto& [Field, Value] : Options)
	{
		MindOptions::Set(Field, Value);
	}
}

AMindHero* UMindRehearsal::GetHero() const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	return Player ? Cast<AMindHero>(Player->GetPawn()) : nullptr;
}

void UMindRehearsal::Do(const FString& What)
{
	AMindHero& Hero = *GetHero();
	AMindHud& Hud = *CastChecked<AMindHud>(GetWorld()->GetFirstPlayerController()->GetHUD());
	const TMap<FString, TFunction<void()>> Actions = {
		{ TEXT("pular"), [&] { Hero.PressJump(); } },
		{ TEXT("esquivar"), [&] { Hero.PressDash(); } },
		{ TEXT("atacar"), [&] { Hero.Combat().PressAttack(); } },
		{ TEXT("lancar"), [&] { Hero.Combat().PressSkill(EMindSkill::Launcher); } },
		{ TEXT("girar"), [&] { Hero.Combat().PressSkill(EMindSkill::Spin); } },
		{ TEXT("rajada"), [&] { Hero.Combat().PressSkill(EMindSkill::Barrage); } },
		{ TEXT("onda"), [&] { Hero.Combat().PressSkill(EMindSkill::Wave); } },
		{ TEXT("requiem"), [&] { Hero.Combat().AddPoints(1000.0); Hero.Combat().PressSkill(EMindSkill::Special); } },
		{ TEXT("atirar"), [&] { Hero.Combat().bTrigger = true; } },
		{ TEXT("parar"), [&] { Hero.Combat().bTrigger = false; } },
		{ TEXT("trocar"), [&] { Hero.CycleWeapon(1); } },
		{ TEXT("agachar"), [&] { Hero.Movement().ToggleCrouch(); } },
		{ TEXT("curar"), [&] { Hero.Heal(1000.0); } },
		{ TEXT("relampago"), [&] { GetWorld()->GetSubsystem<UMindWeather>()->Strike(); } },
		{ TEXT("imortal"), [&] { Hero.Invulnerable = UE_BIG_NUMBER; } },
		{ TEXT("cair"), [&] { bFalling = true; } },
		{ TEXT("matar"), [&]
			{
				for (AMindEnemy* Enemy : TArray<TObjectPtr<AMindEnemy>>(UMindHorde::Get(*GetWorld()).Living))
				{
					Enemy->GetTarget().Strike({ 99999, EMindHitKind::Heavy, 300.0, Enemy->GetTarget().GetCenter(), MindMath::Flat(Enemy->GetFeet() - Hero.GetFeet()).GetSafeNormal() });
				}
			} },
		{ TEXT("menu"), [&] { UMindMatch::Get(*GetWorld()).Menu(); } },
		{ TEXT("arsenal"), [&] { Hud.PressArsenal(); } },
		{ TEXT("pausar"), [&] { Hud.PressPause(); } },
		{ TEXT("limpar"), [&] { Hud.bShowPanels = false; } },
		{ TEXT("treino"), [&] { UMindMatch::Get(*GetWorld()).Practice(); } } };
	if (const TFunction<void()>* Action = Actions.Find(What))
	{
		(*Action)();
	}
	else
	{
		UE_LOGF(LogMind, Error, "Ensaio: não sei fazer '%ls'", *What);
	}
}

TSharedPtr<FJsonValue> UMindRehearsal::Read(const FString& What) const
{
	const UWorld& World = *GetWorld();
	const AMindHero& Hero = *GetHero();
	const AMindPlayerController& Player = *CastChecked<AMindPlayerController>(World.GetFirstPlayerController());
	const FMindMenu& Menu = CastChecked<AMindHud>(Player.GetHUD())->GetMenu();
	FString Group, Name;
	if (What.Split(TEXT("."), &Group, &Name))
	{
		const TMap<FString, TFunction<TSharedPtr<FJsonValue>()>> Groups = {
			{ TEXT("tecla"), [&] { return Say(MindKeys::GetLabel(MindBindings::GetKey(*Name))); } },
			{ TEXT("dica"), [&] { return Say(MindKeys::GetLabel(FName(*Name), Player.IsPad())); } },
			{ TEXT("recorde"), [&] { const TOptional<FMindRecord> Record = MindRecords::Get(FCString::Atoi(*Name)); return Say(Record ? MindRecords::Print(*Record) : FString()); } },
			{ TEXT("recarga"), [&]
				{
					for (int32 I = 0; I < UMindCombat::SkillCount; ++I)
					{
						if (UMindCombat::GetSkillId(static_cast<EMindSkill>(I)) == *Name)
						{
							return Say(Hero.Combat().GetCooldown(static_cast<EMindSkill>(I)));
						}
					}
					return TSharedPtr<FJsonValue>();
				} },
			{ TEXT("opcao"), [&]
				{
					TArray<FString> Lines;
					MindOptions::Write().ParseIntoArrayLines(Lines);
					const FString* Line = Lines.FindByPredicate([&](const FString& Each) { return Each.StartsWith(Name + TEXT("=")); });
					return Line ? Say(Line->RightChop(Name.Len() + 1)) : TSharedPtr<FJsonValue>();
				} } };
		const TFunction<TSharedPtr<FJsonValue>()>* Found = Groups.Find(Group);
		return Found ? (*Found)() : nullptr;
	}
	const FMindMenuItem* Marked = Menu.IsOpen() ? &Menu.GetMarked() : nullptr;
	const FVector Speed = Hero.GetVelocity();
	const TMap<FString, TFunction<TSharedPtr<FJsonValue>()>> All = {
		{ TEXT("tela"), [&] { return Say(GetScreenName(Menu.GetKind())); } },
		{ TEXT("cena"), [&] { return Say(GetSceneName(UMindMatch::Get(World).GetScene())); } },
		{ TEXT("marcado"), [&] { return !Marked ? Say(TEXT("")) : Marked->Choice == EMindChoice::Fight ? Say(FString::Printf(TEXT("portão %d"), Marked->Value)) : Say(Marked->Label); } },
		{ TEXT("valor"), [&] { return Marked && Marked->Row && Marked->Row->Read ? Say(Marked->Row->Read()) : nullptr; } },
		{ TEXT("aba"), [&] { return Menu.GetTabs().IsValidIndex(Menu.GetTab()) ? Say(Menu.GetTabs()[Menu.GetTab()]) : Say(TEXT("")); } },
		{ TEXT("ouvindo"), [&] { return Say(Menu.IsListening()); } },
		{ TEXT("parado"), [&] { return Say(World.IsPaused()); } },
		{ TEXT("cursor"), [&] { return Say(Player.ShouldShowMouseCursor()); } },
		{ TEXT("controle"), [&] { return Say(Player.IsPad()); } },
		{ TEXT("tremor"), [&] { return Say(Wire && !Wire->Sent.IsEmpty() && Wire->Sent.Last() != MindPads::Shake(Wire->Model, false, 0.0, 0.0)); } },
		{ TEXT("tremeu"), [&] { return Say(Wire && !Wire->Sent.IsEmpty()); } },
		{ TEXT("abafada"), [&] { return Say(UMindMusic::Get(World).IsMuffled()); } },
		{ TEXT("obedece"), [&] { return Say(Hero.bControlEnabled); } },
		{ TEXT("vitrine"), [&] { return Say(Hero.IsShowcase()); } },
		{ TEXT("giro"), [&] { return Say(Hero.ShowcaseTurn); } },
		{ TEXT("vista"), [&]
			{
				const FVector Look = MindMath::Flat(Player.PlayerCameraManager->GetCameraLocation() - Hero.GetFeet());
				double Least = 10000.0;
				for (const UMindTarget* Target : UMindTargets::Alive(World))
				{
					Least = FMath::Min(Least, FMath::PointDistToSegment(MindMath::Flat(Target->GetFeet() - Hero.GetFeet()), FVector::ZeroVector, Look));
				}
				return Say(Least);
			} },
		{ TEXT("atacando"), [&] { return Say(Hero.Combat().IsBusy()); } },
		{ TEXT("atirando"), [&] { return Say(Hero.Combat().IsAiming()); } },
		{ TEXT("estado"), [&] { return Say(StaticEnum<EMindPlayerState>()->GetNameStringByValue(static_cast<int64>(Hero.Movement().GetState()))); } },
		{ TEXT("passo"), [&] { return Say(Speed.Size2D()); } },
		{ TEXT("subida"), [&] { return Say(Speed.Z); } },
		{ TEXT("guinada"), [&] { return Say(FRotator::NormalizeAxis(Hero.View.Yaw)); } },
		{ TEXT("altura"), [&] { return Say(FRotator::NormalizeAxis(Hero.View.Pitch)); } },
		{ TEXT("arma"), [&] { return Say(Hero.GetWeapon().Id.ToString()); } },
		{ TEXT("vida"), [&] { return Say(Hero.GetHp()); } } };
	const TFunction<TSharedPtr<FJsonValue>()>* Found = All.Find(What);
	return Found ? (*Found)() : nullptr;
}

void UMindRehearsal::Check(const FJsonObject& Wanted)
{
	for (const auto& [Key, Want] : Wanted.Values)
	{
		const FString What(Key);
		const TSharedPtr<FJsonValue> Got = Read(What);
		++Checked;
		if (!Got || !IsSame(*Got, *Want))
		{
			++Wrong;
			UE_LOGF(LogMind, Error, "Ensaio: em %.2f s, %ls devia ser %ls e é %ls", Clock, *What, *Spell(*Want), Got ? *Spell(*Got) : TEXT("desconhecido"));
		}
	}
}

void UMindRehearsal::PointAt(const FString& Label, double Share)
{
	AMindPlayerController& Player = *CastChecked<AMindPlayerController>(GetWorld()->GetFirstPlayerController());
	FMindMenu& Menu = CastChecked<AMindHud>(Player.GetHUD())->GetMenu();
	FBox2D Area(ForceInit);
	if (const int32 Tab = Menu.GetTabs().Find(Label); Tab != INDEX_NONE)
	{
		Area = Menu.GetTabAreas()[Tab];
	}
	else if (const FMindMenuItem* Item = Menu.GetItems().FindByPredicate([&](const FMindMenuItem& Each) { return Each.Label == Label || (Each.Choice == EMindChoice::Fight && FString::Printf(TEXT("portão %d"), Each.Value) == Label); }))
	{
		Area = Item->Area;
		if (Item->Row && Item->Row->Kind == EMindSettingKind::Slider)
		{
			Area.Max.X -= FMindRow::TrackEnd;
			Area.Min.X = Area.Max.X - FMindRow::Track;
		}
	}
	int32 Wide, Tall;
	Player.GetViewportSize(Wide, Tall);
	if (!Area.bIsValid || Tall <= 0)
	{
		++Wrong;
		UE_LOGF(LogMind, Error, "Ensaio: em %.2f s, '%ls' não está na tela", Clock, *Label);
		return;
	}
	const FVector2D At = FVector2D(FMath::Lerp(Area.Min.X, Area.Max.X, Share), Area.GetCenter().Y) * FMindPainter::GetUnit(FVector2D(Wide, Tall));
	Player.SetMouseLocation(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y));
}

void UMindRehearsal::Play(const FJsonObject& Step)
{
	AMindHero& Hero = *GetHero();
	// primeiro cobra o que já devia valer, e só depois mexe
	if (Step.HasField(TEXT("confere")))
	{
		Check(*Step.GetObjectField(TEXT("confere")));
	}
	if (Step.HasField(TEXT("lugar")))
	{
		const TArray<double> At = Numbers(Step, TEXT("lugar"));
		const double Yaw = Step.GetNumberField(TEXT("guinada"));
		Hero.PlaceAt(FVector(At[0], At[1], At[2]), Yaw);
		LookTo = FRotator(-7.0, Yaw, 0.0);
		LookTime = 0.0;
		Hero.View = LookTo;
		CastChecked<AMindCameraManager>(GetWorld()->GetFirstPlayerController()->PlayerCameraManager)->Snap();
	}
	if (Step.HasField(TEXT("boneco")))
	{
		// a um passo de um boneco de treino, de frente para ele
		const double Yaw = Step.GetNumberField(TEXT("lado"));
		int32 Left = Step.GetIntegerField(TEXT("boneco"));
		for (const AMindDummy* Dummy : TActorRange<AMindDummy>(GetWorld()))
		{
			if (Left-- == 0)
			{
				Hero.PlaceAt(Dummy->GetTarget().GetFeet() - FRotator(0.0, Yaw, 0.0).Vector() * 170.0, Yaw);
				Hero.View = LookTo = FRotator(-7.0, Yaw, 0.0);
				LookTime = 0.0;
			}
		}
	}
	if (Step.HasField(TEXT("vista")))
	{
		// câmera livre: x, y, z, guinada, inclinação e campo de visão na horizontal; sem números, volta para a do herói
		const TArray<double> At = Numbers(Step, TEXT("vista"));
		APlayerController& Player = *GetWorld()->GetFirstPlayerController();
		if (At.IsEmpty())
		{
			Player.SetViewTarget(&Hero);
		}
		else
		{
			ACameraActor* Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(At[0], At[1], At[2]), FRotator(At[4], At[3], 0.0));
			Camera->GetCameraComponent()->SetFieldOfView(At[5]);
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Player.SetViewTarget(Camera);
		}
	}
	if (Step.HasField(TEXT("olhar")))
	{
		const TArray<double> Look = Numbers(Step, TEXT("olhar"));
		LookFrom = Hero.View;
		LookTo = FRotator(Look[1], Look[0], 0.0);
		LookStart = Clock;
		LookTime = Step.HasField(TEXT("em")) ? Step.GetNumberField(TEXT("em")) : 0.0;
	}
	if (Step.HasField(TEXT("andar")))
	{
		const TArray<double> Way = Numbers(Step, TEXT("andar"));
		Walk = FVector2D(Way[0], Way[1]);
		bRun = Step.HasField(TEXT("correr")) && Step.GetBoolField(TEXT("correr"));
	}
	if (Step.HasField(TEXT("arma")))
	{
		// a arma de outra classe troca de classe
		Hero.Equip(*Step.GetStringField(TEXT("arma")));
	}
	if (Step.HasField(TEXT("faz")))
	{
		Do(Step.GetStringField(TEXT("faz")));
	}
	if (Step.HasField(TEXT("aperta")))
	{
		MindRobot::Press(*GetWorld(), FKey(*Step.GetStringField(TEXT("aperta"))), IE_Pressed);
	}
	if (Step.HasField(TEXT("solta")))
	{
		MindRobot::Press(*GetWorld(), FKey(*Step.GetStringField(TEXT("solta"))), IE_Released);
	}
	if (Step.HasField(TEXT("toca")))
	{
		const FKey Key(*Step.GetStringField(TEXT("toca")));
		MindRobot::Press(*GetWorld(), Key, IE_Pressed);
		MindRobot::Press(*GetWorld(), Key, IE_Released);
	}
	if (Step.HasField(TEXT("foco")))
	{
		CastChecked<AMindPlayerController>(GetWorld()->GetFirstPlayerController())->WatchFocus();
		FSlateApplication::Get().OnApplicationActivationChanged(Step.GetBoolField(TEXT("foco")));
	}
	if (Step.HasField(TEXT("controle")))
	{
		const FString Model = Step.GetStringField(TEXT("controle"));
		if (Wire)
		{
			Wire->bAlive = false;
		}
		Wire.Reset();
		if (!Model.IsEmpty() && FMindPads::Get())
		{
			Wire = MakeShared<FMindFakePadWire>();
			Wire->Model = Model == TEXT("DualSense") ? EMindPad::DualSense : EMindPad::DualShock4;
			FMindPads::Get()->Connect(MakeUnique<FMindFakePad>(Wire.ToSharedRef()));
		}
	}
	if (Step.HasField(TEXT("mensagem")))
	{
		const FString Digits = Step.GetStringField(TEXT("mensagem")).Replace(TEXT(" "), TEXT(""));
		TArray<uint8>& Report = Wire->Incoming.AddDefaulted_GetRef();
		Report.SetNumZeroed(64);
		HexToBytes(Digits, Report.GetData());
	}
	if (Step.HasField(TEXT("aponta")))
	{
		PointAt(Step.GetStringField(TEXT("aponta")), Step.HasField(TEXT("parte")) ? Step.GetNumberField(TEXT("parte")) : 0.5);
	}
	if (Step.HasField(TEXT("mouse")))
	{
		const TArray<double> Way = Numbers(Step, TEXT("mouse"));
		Axes.Add(EKeys::MouseX, Way[0]);
		Axes.Add(EKeys::MouseY, Way[1]);
	}
	if (Step.HasField(TEXT("ponteiro")))
	{
		const TArray<double> At = Numbers(Step, TEXT("ponteiro"));
		APlayerController& Player = *GetWorld()->GetFirstPlayerController();
		int32 Wide, Tall;
		Player.GetViewportSize(Wide, Tall);
		Player.SetMouseLocation(FMath::RoundToInt32(At[0] * Wide), FMath::RoundToInt32(At[1] * Tall));
	}
	if (Step.HasField(TEXT("eixos")))
	{
		for (const auto& Pair : Step.GetObjectField(TEXT("eixos"))->Values)
		{
			Axes.Add(FKey(*FString(Pair.Key)), Pair.Value->AsNumber());
		}
	}
	if (Step.HasField(TEXT("estilo")))
	{
		const double Value = Step.GetNumberField(TEXT("estilo"));
		Style = Value < 0.0 ? TOptional<double>() : Value;
	}
	if (Step.HasField(TEXT("gravar")))
	{
		bRecording = true;
		UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 60.0f);
	}
	if (Step.HasField(TEXT("luta")))
	{
		UMindMatch::Get(*GetWorld()).Fight(Step.GetIntegerField(TEXT("luta")), Step.HasField(TEXT("sorteio")) ? Step.GetIntegerField(TEXT("sorteio")) : 0);
		LookTo = Hero.View;
		LookTime = 0.0;
	}
	if (Step.HasField(TEXT("robo")))
	{
		const double Reflex = Step.GetNumberField(TEXT("robo"));
		Bot.Reset();
		if (Reflex >= 0.0)
		{
			Bot.Emplace().Reflex = Reflex;
		}
		GetWorld()->GetFirstPlayerController()->SetActorTickEnabled(bKeyboard && !Bot);
		LookTo = Hero.View;
		LookTime = 0.0;
	}
	if (Step.HasField(TEXT("ataca")))
	{
		for (AMindEnemy* Enemy : UMindHorde::Get(*GetWorld()).Living)
		{
			Enemy->ForceAttack(*Step.GetStringField(TEXT("ataca")));
		}
	}
	if (Step.HasField(TEXT("abate")))
	{
		const TArray<double> Way = Numbers(Step, TEXT("abate"));
		const EMindHitKind Kind = Step.HasField(TEXT("forte")) ? EMindHitKind::Heavy : EMindHitKind::Normal;
		for (AMindEnemy* Enemy : TArray<AMindEnemy*>(UMindHorde::Get(*GetWorld()).Living))
		{
			Enemy->GetTarget().Strike({ 99999, Kind, Way[2], Enemy->GetTarget().GetCenter(), FVector(Way[0], Way[1], 0.0).GetSafeNormal() });
		}
	}
	if (Step.HasField(TEXT("goblins")))
	{
		const FName Class = Step.HasField(TEXT("classe")) ? FName(*Step.GetStringField(TEXT("classe"))) : Raider;
		for (const TSharedPtr<FJsonValue>& Value : Step.GetArrayField(TEXT("goblins")))
		{
			const TArray<TSharedPtr<FJsonValue>>& At = Value->AsArray();
			const FVector Feet(At[0]->AsNumber(), At[1]->AsNumber(), At.Num() > 2 ? At[2]->AsNumber() : 5.0);
			AMindEnemy& Enemy = UMindHorde::Get(*GetWorld()).Spawn(Class, Feet, MindMath::Flat(Hero.GetFeet() - Feet).GetSafeNormal());
			if (Step.HasField(TEXT("calmos")))
			{
				Enemy.Wait(99.0);
			}
		}
	}
	if (Step.HasField(TEXT("posar")))
	{
		// para os retratos: cada inimigo vivo vai para o ponto, olha para o herói e só respira
		const TArray<double> At = Numbers(Step, TEXT("posar"));
		for (AMindEnemy* Enemy : UMindHorde::Get(*GetWorld()).Living)
		{
			Enemy->SetActorLocationAndRotation(FVector(At[0], At[1], Enemy->GetActorLocation().Z), MindMath::Flat(Hero.GetFeet() - FVector(At[0], At[1], 0.0)).Rotation());
			Enemy->GetCharacterMovement()->StopMovementImmediately();
			Enemy->GetCharacterMovement()->SetComponentTickEnabled(false);
		}
	}
	if (Step.HasField(TEXT("comando")))
	{
		GetWorld()->GetFirstPlayerController()->ConsoleCommand(Step.GetStringField(TEXT("comando")));
	}
	if (Step.HasField(TEXT("medir")))
	{
		Part = Step.GetStringField(TEXT("medir"));
	}
	if (Step.HasField(TEXT("foto")))
	{
		FScreenshotRequest::RequestScreenshot(Folder / Step.GetStringField(TEXT("foto")) + TEXT(".png"), true, false);
	}
	if (Step.HasField(TEXT("fim")))
	{
		Finish();
	}
}

void UMindRehearsal::Record()
{
	const AMindHero& Hero = *GetHero();
	FFrame& Frame = Frames.AddDefaulted_GetRef();
	Frame.Time = Clock;
	Frame.Part = Part;
	Frame.Frame = FApp::GetDeltaTime() * 1000.0;
	Frame.Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
	Frame.Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	Frame.Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	Frame.Hero = Hero.GetFeet();
	Frame.Living = UMindHorde::Get(*GetWorld()).Living.Num();
	Frame.Level = UMindMusic::Get(*GetWorld()).GetLevel();
	Frame.Music = UMindMusic::Get(*GetWorld()).GetClock();
	for (const AMindEnemy* Enemy : UMindHorde::Get(*GetWorld()).Living)
	{
		const double Distance = FVector::Dist2D(Enemy->GetFeet(), Hero.GetFeet());
		Frame.Nearest = Frame.Nearest < 0.0 ? Distance : FMath::Min(Frame.Nearest, Distance);
	}
}

void UMindRehearsal::Finish()
{
	FString Table = TEXT("t;trecho;quadro_ms;jogo_ms;desenho_ms;gpu_ms;x;y;z;inimigo_cm;vivos;arranjo;musica_s\n");
	for (const FFrame& F : Frames)
	{
		Table += FString::Printf(TEXT("%.4f;%s;%.3f;%.3f;%.3f;%.3f;%.1f;%.1f;%.1f;%.0f;%d;%d;%.4f\n"), F.Time, *F.Part, F.Frame, F.Game, F.Render, F.Gpu, F.Hero.X, F.Hero.Y, F.Hero.Z, F.Nearest, F.Living, F.Level, F.Music);
	}
	if (bRecording)
	{
		UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, TEXT("som"), Folder);
	}
	FFileHelper::SaveStringToFile(Table, *(Folder / TEXT("quadros.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Steps.Reset();
	Letters().OnReleaseResources().RemoveAll(this);
	if (Checked > 0)
	{
		UE_LOGF(LogMind, Display, "Ensaio: %d conferências, %d erradas", Checked, Wrong);
	}
	FPlatformMisc::RequestExit(false);
}

void UMindRehearsal::WatchOpening()
{
	if (OpeningTime == 0.0 && !Options.IsEmpty())
	{
		// de novo: ao abrir, o vídeo adota o que já está ligado
		SetOptions();
		MindVideo::Apply();
	}
	OpeningTime += FApp::GetDeltaTime();
	if (Openings.IsValidIndex(Opened) && Openings[Opened] <= OpeningTime)
	{
		FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("abertura_%d.png"), Opened++), true, false);
	}
}

void UMindRehearsal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AMindHero* Hero = GetHero();
	if (Steps.IsEmpty() || !Hero)
	{
		return;
	}
	if (!GetWorld()->GetSubsystem<UMindLoading>()->IsOver())
	{
		WatchOpening();
		return;
	}
#if WITH_EDITOR
	// os materiais compilados pela primeira vez aparecem cinza até ficarem prontos
	if (Wait > 0 && FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
		return;
	}
#endif
	if (Wait > 0)
	{
		if (Wait-- == SettleFrames)
		{
			// o teclado de verdade não atrapalha o roteiro
			GetWorld()->GetFirstPlayerController()->SetActorTickEnabled(bKeyboard);
			LookTo = Hero->View;
			// o primeiro lugar já vale enquanto a luz assenta
			if (Steps[0]->HasField(TEXT("lugar")))
			{
				Play(*Steps[0]);
			}
		}
		return;
	}
	while (Steps.IsValidIndex(Next) && Steps[Next]->GetNumberField(TEXT("t")) <= Clock)
	{
		Play(*Steps[Next++]);
	}
	if (Steps.IsEmpty())
	{
		return;
	}
	if (Style)
	{
		UMindScore::Get(*GetWorld()).Style = *Style;
	}
	bFalling &= Hero->IsAlive();
	if (bFalling)
	{
		// de novo a cada quadro: o que protege o herói vale até o fim do quadro, e a esquiva, até ela acabar
		Hero->Invulnerable = 0.0;
		Hero->TakeHit(9999.0, EMindHitKind::Heavy, Hero->GetFeet() + Hero->View.Vector() * 100.0, 300.0);
	}
	if (Bot)
	{
		Bot->Advance(*Hero, DeltaTime);
	}
	else if (bKeyboard)
	{
		UGameViewportClient& View = *GetWorld()->GetGameViewport();
		for (const auto& [Axis, Amount] : Axes)
		{
			// como a janela da Unreal faz com um controle de verdade
			const double Sent = Axis == EKeys::Gamepad_RightY ? -Amount : Amount;
			View.InputAxis(FInputKeyEventArgs(View.Viewport, IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(), Axis, Sent, DeltaTime, 1, FPlatformTime::Cycles64()));
		}
	}
	else
	{
		const double K = LookTime > 0.0 ? MindMath::SmoothStep(0.0, LookTime, Clock - LookStart) : 1.0;
		Hero->View = LookTime > 0.0 ? LookFrom + (LookTo - LookFrom).GetNormalized() * K : LookTo;
		Hero->Movement().WishDir = FRotator(0.0, Hero->View.Yaw, 0.0).RotateVector(FVector(Walk.X, Walk.Y, 0.0));
		Hero->Movement().bWishRun = bRun;
	}
	Record();
	// na pausa o tempo do jogo para, mas o roteiro continua
	Clock += GetWorld()->IsPaused() ? FApp::GetDeltaTime() : DeltaTime;
}

TStatId UMindRehearsal::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMindRehearsal, STATGROUP_Tickables);
}
