#include "UI/MindArsenal.h"

#include "Combat/MindCombat.h"
#include "Core/MindOptions.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "Data/MindWeaponData.h"
#include "Player/MindHero.h"

namespace
{
	const TCHAR* const SwordSkills[] = { TEXT("Ascensão"), TEXT("Ciclone"), TEXT("Rajada"), TEXT("Onda Carmesim") };

	const FMindHeroClassRules& ClassOf(EMindHeroClass Class) { return MindData::Rules().Player.Classes[Class]; }

	double Share(double From, double To, double Value) { return FMath::Clamp((Value - From) / (To - From), 0.0, 1.0); }

	/** Uma peça da roupa: muda o herói na hora e fica guardada. */
	FMindMenuItem MakePiece(AMindHero& Hero, const TCHAR* Slot, const TCHAR* Label, TFunction<FName(const FMindLook&)> Read, TFunction<void(FMindLook&, FMindSettingsDefaults&, FName)> Write)
	{
		const TArray<FMindLookOption>& Pieces = MindData::Rules().Wardrobe.Catalog[Slot].Options;
		TArray<FString> Names;
		for (const FMindLookOption& Piece : Pieces)
		{
			Names.Add(Piece.Label.ToString());
		}
		return { .Choice = EMindChoice::Row, .Label = Label, .Row = MakeShared<FMindRow>(FMindRow{ .Kind = EMindSettingKind::Choice, .Names = Names,
			.Read = [&Hero, &Pieces, Read] { return static_cast<double>(FMath::Max(0, Pieces.IndexOfByPredicate([&](const FMindLookOption& Piece) { return Piece.Id == Read(Hero.GetLook()); }))); },
			.Write = [&Hero, &Pieces, Write](double Value)
			{
				FMindLook Look = Hero.GetLook();
				MindOptions::Change([&](FMindSettingsDefaults& Options) { Write(Look, Options, Pieces[FMath::RoundToInt32(Value)].Id); });
				Hero.Wear(Look);
			} }) };
	}

	FName FromBool(bool bOn) { return bOn ? TEXT("true") : TEXT("false"); }
	bool ToBool(FName Id) { return Id == TEXT("true"); }

	TArray<FMindMenuItem> MakeLook(AMindHero& Hero)
	{
		return {
			MakePiece(Hero, TEXT("hair"), TEXT("Cabelo"), [](const FMindLook& Look) { return Look.Hair; }, [](FMindLook& Look, FMindSettingsDefaults& Options, FName Id) { Look.Hair = Options.PlayerHair = Id; }),
			MakePiece(Hero, TEXT("chest"), TEXT("Peito"), [](const FMindLook& Look) { return Look.Chest; }, [](FMindLook& Look, FMindSettingsDefaults& Options, FName Id) { Look.Chest = Options.PlayerChest = Id; }),
			MakePiece(Hero, TEXT("legs"), TEXT("Pernas"), [](const FMindLook& Look) { return Look.Legs; }, [](FMindLook& Look, FMindSettingsDefaults& Options, FName Id) { Look.Legs = Options.PlayerLegs = Id; }),
			MakePiece(Hero, TEXT("boots"), TEXT("Pés"), [](const FMindLook& Look) { return FromBool(Look.bBoots); }, [](FMindLook& Look, FMindSettingsDefaults& Options, FName Id) { Look.bBoots = Options.bPlayerBoots = ToBool(Id); }),
			MakePiece(Hero, TEXT("gloves"), TEXT("Mãos"), [](const FMindLook& Look) { return FromBool(Look.bGloves); }, [](FMindLook& Look, FMindSettingsDefaults& Options, FName Id) { Look.bGloves = Options.bPlayerGloves = ToBool(Id); }) };
	}

	TArray<FMindMenuItem> MakeWeapons(const AMindHero& Hero)
	{
		TArray<FMindMenuItem> Items;
		for (const EMindHeroClass Class : { EMindHeroClass::Warrior, EMindHeroClass::Mage })
		{
			Items.Add({ .Choice = EMindChoice::Become, .Label = ClassOf(Class).Name.ToString(), .Value = static_cast<int32>(Class) });
		}
		const TArray<FName> Arsenal = Hero.GetArsenal();
		for (int32 I = 0; I < Arsenal.Num(); ++I)
		{
			const UMindWeaponData& Weapon = MindData::Weapon(Arsenal[I]);
			Items.Add({ .Choice = EMindChoice::Equip, .Label = Weapon.DisplayName.ToString(), .Value = I, .bFirst = &Weapon == &Hero.GetWeapon() });
		}
		if (!Hero.IsMage())
		{
			Items.Add({ .Choice = EMindChoice::Holster, .Label = TEXT("Pistolas Gêmeas") });
		}
		return Items;
	}
}

TArray<FString> MindArsenal::GetTabs()
{
	return { TEXT("Classe e armas"), TEXT("Aparência") };
}

TArray<FMindMenuItem> MindArsenal::Make(AMindHero& Hero, int32 Tab)
{
	TArray<FMindMenuItem> Items = Tab == 0 ? MakeWeapons(Hero) : MakeLook(Hero);
	Items.Add({ .Choice = EMindChoice::Back, .Label = TEXT("Voltar") });
	// as duas classes ficam lado a lado, e o resto uma embaixo da outra
	const int32 Beside = Tab == 0 ? 1 : 0;
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		Items[I].Line = FMath::Max(0, I - Beside);
	}
	return Items;
}

TArray<double> MindArsenal::GetBars(const UMindWeaponData& Weapon)
{
	if (Weapon.Bars.Num() == 4)
	{
		return TArray<double>(Weapon.Bars);
	}
	return { Share(0.6, 1.9, Weapon.DamageMult), Share(180.0, 420.0, Weapon.AttackRange) * 0.55, Share(1.55, 0.65, Weapon.SpeedMult), Share(0.0, 0.075, Weapon.Hitstop) };
}

TOptional<FMindArsenalNote> MindArsenal::Describe(const AMindHero& Hero, const FMindMenuItem& Item)
{
	switch (Item.Choice)
	{
	case EMindChoice::Become:
	{
		const FMindHeroClassRules& Class = ClassOf(static_cast<EMindHeroClass>(Item.Value));
		return FMindArsenalNote{ FString::Printf(TEXT("%s  ·  %d de vida"), *Class.Name.ToString(), Class.Hp), Class.Text.ToString(), GetBars(Hero.GetWeapon()), &Hero.GetWeapon() };
	}
	case EMindChoice::Equip:
	{
		const TArray<FName> Arsenal = Hero.GetArsenal();
		if (!Arsenal.IsValidIndex(Item.Value))
		{
			return {};
		}
		const UMindWeaponData& Weapon = MindData::Weapon(Arsenal[Item.Value]);
		return FMindArsenalNote{ Weapon.DisplayName.ToString(), Weapon.Description.ToString(), GetBars(Weapon), &Weapon };
	}
	case EMindChoice::Holster:
		return FMindArsenalNote{ TEXT("Pistolas Gêmeas"), TEXT("Uma preta, uma cromada. Disparam alternadas enquanto o botão estiver pressionado e mantêm alvos no ar."), { 0.14, 1.0, 1.0, 0.08 } };
	default:
		return {};
	}
}

FString MindArsenal::GetSkillName(const UMindWeaponData& Weapon, int32 Index)
{
	return Weapon.HeroClass == EMindHeroClass::Mage ? Weapon.Skills[Index].DisplayName.ToString() : FString(SwordSkills[Index]);
}

FName MindArsenal::GetSkillIcon(const UMindWeaponData& Weapon, int32 Index)
{
	return *(TEXT("icon_") + (Weapon.HeroClass == EMindHeroClass::Mage ? Weapon.Skills[Index].Icon : UMindCombat::GetSkillId(static_cast<EMindSkill>(Index))).ToString());
}
