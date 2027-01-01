#include "Core/MindOptions.h"

#include "Algo/Find.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProjetoMindUE.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"

namespace
{
	struct FMindOptionsState
	{
		FMindSettingsDefaults Live;
		TMap<FName, FKey> Keys;
		bool bReady = false;
		bool bKept = false;
		FSimpleMulticastDelegate Changed;
	};

	FMindOptionsState& State()
	{
		static FMindOptionsState One;
		if (!One.bReady)
		{
			One.bReady = true;
			One.Live = MindData::Rules().Settings.Defaults;
		}
		return One;
	}

	/** As teclas trocadas ficam no mesmo arquivo, com este começo. */
	const FString KeyMark(TEXT("Tecla."));

	FString GetFile() { return FPaths::ProjectSavedDir() / TEXT("Opcoes.ini"); }

	const UScriptStruct& Shape() { return *FMindSettingsDefaults::StaticStruct(); }

	/** Onde começa e onde termina cada número. */
	struct FMindRange
	{
		FName Field;
		double Least;
		double Most;
	};
	const TArray<FMindRange>& Ranges()
	{
		static const TArray<FMindRange> All = {
			{ GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, AudioMaster), 0.0, 1.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, AudioMusic), 0.0, 1.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, AudioSfx), 0.0, 1.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, AudioAmbience), 0.0, 1.0 },
			{ GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, GameShake), 0.0, 1.5 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, InputSensitivity), 0.2, 3.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, HordeDifficulty), 0.0, 3.0 },
			{ GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, VideoAutoLevel), -1.0, 3.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, VideoBrightness), 0.7, 1.5 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, VideoFov), 50.0, 90.0 },
			{ GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, VideoFpsLimit), 0.0, 1000.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, VideoQuality), -1.0, 3.0 }, { GET_MEMBER_NAME_CHECKED(FMindSettingsDefaults, VideoRenderScale), 0.5, 1.0 } };
		return All;
	}

	bool IsOffered(FName Slot, FName Id)
	{
		const FMindLookOptions* Offered = MindData::Rules().Wardrobe.Catalog.Find(Slot);
		return Offered && Offered->Options.ContainsByPredicate([&](const FMindLookOption& Option) { return Option.Id == Id; });
	}

	bool IsWeaponOf(EMindHeroClass Class, FName Id)
	{
		return MindData::Rules().Player.Weapons.Contains(Id) && MindData::Weapon(Id).HeroClass == Class;
	}

	/** Um arquivo mexido à mão, ou de outra versão, não pode pedir o que não existe. */
	void Sanitize(FMindSettingsDefaults& Options)
	{
		const FMindSettingsDefaults& Defaults = MindData::Rules().Settings.Defaults;
		for (const FMindRange& Range : Ranges())
		{
			const FNumericProperty* Field = CastFieldChecked<FNumericProperty>(Shape().FindPropertyByName(Range.Field));
			void* Value = Field->ContainerPtrToValuePtr<void>(&Options);
			if (Field->IsFloatingPoint())
			{
				const double Now = Field->GetFloatingPointPropertyValue(Value);
				Field->SetFloatingPointPropertyValue(Value, FMath::IsFinite(Now) ? FMath::Clamp(Now, Range.Least, Range.Most) : Field->GetFloatingPointPropertyValue(Field->ContainerPtrToValuePtr<void>(&Defaults)));
			}
			else
			{
				Field->SetIntPropertyValue(Value, FMath::Clamp(Field->GetSignedIntPropertyValue(Value), static_cast<int64>(Range.Least), static_cast<int64>(Range.Most)));
			}
		}
		const auto Keep = [](FName& Value, const FName& Default, bool bGood) { Value = bGood ? Value : Default; };
		Keep(Options.PlayerWeapon, Defaults.PlayerWeapon, IsWeaponOf(EMindHeroClass::Warrior, Options.PlayerWeapon));
		Keep(Options.PlayerFocus, Defaults.PlayerFocus, IsWeaponOf(EMindHeroClass::Mage, Options.PlayerFocus));
		Keep(Options.PlayerHair, Defaults.PlayerHair, IsOffered(TEXT("hair"), Options.PlayerHair));
		Keep(Options.PlayerChest, Defaults.PlayerChest, IsOffered(TEXT("chest"), Options.PlayerChest));
		Keep(Options.PlayerLegs, Defaults.PlayerLegs, IsOffered(TEXT("legs"), Options.PlayerLegs));
	}

	/** Falso, sem mexer em nada, se o texto não for do tipo do campo. */
	bool Parse(const FProperty& Field, void* Value, const FString& Text)
	{
		if (const FBoolProperty* Flag = CastField<FBoolProperty>(&Field))
		{
			const bool bOn = Text.Equals(TEXT("True"), ESearchCase::IgnoreCase);
			if (bOn || Text.Equals(TEXT("False"), ESearchCase::IgnoreCase))
			{
				Flag->SetPropertyValue(Value, bOn);
				return true;
			}
			return false;
		}
		if (CastField<FNumericProperty>(&Field) && !Text.IsNumeric())
		{
			return false;
		}
		if (const FEnumProperty* Choice = CastField<FEnumProperty>(&Field); Choice && Choice->GetEnum()->GetIndexByNameString(Text) == INDEX_NONE)
		{
			return false;
		}
		if (FStrProperty* Words = CastField<FStrProperty>(const_cast<FProperty*>(&Field)))
		{
			Words->SetPropertyValue(Value, Text);
			return true;
		}
		return Field.ImportText_Direct(*Text, Value, nullptr, PPF_None) != nullptr;
	}

	FString Print(const FProperty& Field, const void* Value)
	{
		if (const FStrProperty* Words = CastField<FStrProperty>(&Field))
		{
			return Words->GetPropertyValue(Value);
		}
		FString Text;
		Field.ExportTextItem_Direct(Text, Value, nullptr, nullptr, PPF_None);
		return Text;
	}

	/** Estes contam a história do jogador: voltar aos padrões não os apaga. */
	bool IsPersonal(const FProperty& Field)
	{
		const FString Name = Field.GetAuthoredName();
		return Name.StartsWith(TEXT("Player")) || Name.StartsWith(TEXT("bPlayer")) || Name.StartsWith(TEXT("Horde")) || Name.StartsWith(TEXT("VideoAuto"));
	}
}

const FMindSettingsDefaults& MindOptions::Get()
{
	return State().Live;
}

void MindOptions::Change(TFunctionRef<void(FMindSettingsDefaults&)> Edit)
{
	FMindOptionsState& Now = State();
	FMindSettingsDefaults Next = Now.Live;
	Edit(Next);
	Sanitize(Next);
	if (!Shape().CompareScriptStruct(&Next, &Now.Live, PPF_None))
	{
		Now.Live = Next;
		Now.Changed.Broadcast();
	}
}

bool MindOptions::Set(FName Name, const FString& Value)
{
	const FProperty* Field = Shape().FindPropertyByName(Name);
	bool bDone = false;
	if (Field)
	{
		Change([&](FMindSettingsDefaults& Options) { bDone = Parse(*Field, Field->ContainerPtrToValuePtr<void>(&Options), Value); });
	}
	return bDone;
}

void MindOptions::Restore()
{
	const FMindSettingsDefaults& Defaults = MindData::Rules().Settings.Defaults;
	State().Keys.Reset();
	Change([&](FMindSettingsDefaults& Options)
	{
		for (TFieldIterator<FProperty> It(&Shape()); It; ++It)
		{
			if (!IsPersonal(**It))
			{
				It->CopyCompleteValue_InContainer(&Options, &Defaults);
			}
		}
	});
	// as teclas podem ter sido a única coisa que mudou
	State().Changed.Broadcast();
}

void MindOptions::Forget()
{
	FMindOptionsState& Now = State();
	Now.bKept = false;
	Now.Keys.Reset();
	Now.Live = MindData::Rules().Settings.Defaults;
	Now.Changed.Broadcast();
}

const TMap<FName, FKey>& MindOptions::GetKeys()
{
	return State().Keys;
}

void MindOptions::SetKeys(const TMap<FName, FKey>& Keys)
{
	State().Keys = Keys;
	State().Changed.Broadcast();
}

FString MindOptions::Write()
{
	FString Text;
	for (TFieldIterator<FProperty> It(&Shape()); It; ++It)
	{
		Text += FString::Printf(TEXT("%s=%s\n"), *It->GetAuthoredName(), *Print(**It, It->ContainerPtrToValuePtr<void>(&State().Live)));
	}
	for (const auto& [Action, Key] : State().Keys)
	{
		Text += FString::Printf(TEXT("%s%s=%s\n"), *KeyMark, *Action.ToString(), *Key.ToString());
	}
	return Text;
}

void MindOptions::Read(const FString& Text)
{
	FMindOptionsState& Now = State();
	FMindSettingsDefaults Next = MindData::Rules().Settings.Defaults;
	Now.Keys.Reset();
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		FString Name, Value;
		if (!Line.Split(TEXT("="), &Name, &Value))
		{
			continue;
		}
		Name.TrimStartAndEndInline();
		Value.TrimStartAndEndInline();
		if (Name.RemoveFromStart(KeyMark))
		{
			const FKey Key(*Value);
			if (Key.IsValid() && !Key.IsGamepadKey() && MindData::Rules().Settings.Rebindable.Contains(*Name))
			{
				Now.Keys.Add(*Name, Key);
			}
		}
		else if (const FProperty* Field = Shape().FindPropertyByName(*Name))
		{
			Parse(*Field, Field->ContainerPtrToValuePtr<void>(&Next), Value);
		}
	}
	Sanitize(Next);
	Now.Live = Next;
	Now.Changed.Broadcast();
}

bool MindOptions::Load()
{
	State().bKept = true;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *GetFile()))
	{
		return false;
	}
	Read(Text);
	return true;
}

void MindOptions::Save()
{
	if (!IsKept())
	{
		return;
	}
	// escreve ao lado e troca: uma queda de energia no meio não apaga os recordes
	const FString Beside = GetFile() + TEXT(".novo");
	if (!FFileHelper::SaveStringToFile(Write(), *Beside, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !IFileManager::Get().Move(*GetFile(), *Beside, true, true))
	{
		UE_LOGF(LogMind, Warning, "As opções não puderam ser gravadas em %ls", *GetFile());
	}
}

bool MindOptions::IsKept()
{
	return State().bKept;
}

FSimpleMulticastDelegate& MindOptions::OnChanged()
{
	return State().Changed;
}

double MindOptions::GetVolume(double Slider)
{
	return FMath::Square(Slider);
}
