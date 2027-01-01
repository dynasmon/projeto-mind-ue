#include "Player/MindBindings.h"

#include "Core/MindOptions.h"
#include "Data/MindData.h"
#include "Data/MindRules.h"
#include "EnhancedInputLibrary.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace
{
	const UInputMappingContext& Factory()
	{
		return *LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/Mind/Input/IMC_Mind.IMC_Mind"));
	}

	UInputMappingContext& Live()
	{
		static UInputMappingContext* One = nullptr;
		if (!One)
		{
			One = NewObject<UInputMappingContext>(GetTransientPackage(), TEXT("MindTeclas"));
			// as opções e as teclas valem até o jogo fechar, mais que qualquer mundo
			One->AddToRoot();
			MindBindings::Rebuild();
		}
		return *One;
	}

	/** Uma ação trocável: a da Unreal e, nas de andar, qual dos quatro lados do eixo. */
	struct FMindBinding
	{
		FName Action;
		bool bMove = false;
		bool bUpright = false;
		bool bNegative = false;
	};

	FMindBinding Find(FName Name)
	{
		static const TMap<FName, FMindBinding> Ways = {
			{ TEXT("move_forward"), { TEXT("IA_Move"), true, true, false } }, { TEXT("move_back"), { TEXT("IA_Move"), true, true, true } },
			{ TEXT("move_left"), { TEXT("IA_Move"), true, false, true } }, { TEXT("move_right"), { TEXT("IA_Move"), true, false, false } } };
		if (const FMindBinding* Way = Ways.Find(Name))
		{
			return *Way;
		}
		TArray<FString> Words;
		Name.ToString().ParseIntoArray(Words, TEXT("_"));
		FString Joined(TEXT("IA_"));
		for (const FString& Word : Words)
		{
			Joined += Word.Left(1).ToUpper() + Word.Mid(1);
		}
		return { *Joined };
	}

	template <typename T>
	bool Has(const FEnhancedActionKeyMapping& Mapping)
	{
		return Mapping.Modifiers.ContainsByPredicate([](const UInputModifier* Modifier) { return Modifier && Modifier->IsA<T>(); });
	}

	bool Matches(const FEnhancedActionKeyMapping& Mapping, const FMindBinding& Binding)
	{
		return Mapping.Action && Mapping.Action->GetFName() == Binding.Action && !Mapping.Key.IsGamepadKey()
			&& (!Binding.bMove || (Has<UInputModifierSwizzleAxis>(Mapping) == Binding.bUpright && Has<UInputModifierNegate>(Mapping) == Binding.bNegative));
	}

	const FEnhancedActionKeyMapping* FindFirst(const UInputMappingContext& Context, FName Action)
	{
		const FMindBinding Binding = Find(Action);
		return Context.GetMappings().FindByPredicate([&](const FEnhancedActionKeyMapping& Mapping) { return Matches(Mapping, Binding); });
	}
}

const UInputMappingContext& MindBindings::GetContext()
{
	return Live();
}

void MindBindings::Rebuild()
{
	UInputMappingContext& Context = Live();
	const TMap<FName, FKey>& Chosen = MindOptions::GetKeys();
	TArray<TPair<FMindBinding, FKey>> Swapped;
	for (const auto& [Action, Key] : Chosen)
	{
		Swapped.Emplace(Find(Action), Key);
	}
	Context.UnmapAll();
	const auto Copy = [&](const FEnhancedActionKeyMapping& From, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = Context.MapKey(From.Action, Key);
		Mapping.Modifiers = From.Modifiers;
		Mapping.Triggers = From.Triggers;
	};
	TSet<int32> Placed;
	for (const FEnhancedActionKeyMapping& Mapping : Factory().GetMappings())
	{
		const int32 Index = Swapped.IndexOfByPredicate([&](const TPair<FMindBinding, FKey>& Pair) { return Matches(Mapping, Pair.Key); });
		if (Index != INDEX_NONE)
		{
			// a ação perde todas as teclas de fábrica e fica só com a escolhida
			bool bAlready = false;
			Placed.Add(Index, &bAlready);
			if (!bAlready)
			{
				Copy(Mapping, Swapped[Index].Value);
			}
		}
		// e a tecla escolhida sai de quem mais a usava
		else if (!Swapped.ContainsByPredicate([&](const TPair<FMindBinding, FKey>& Pair) { return Pair.Value == Mapping.Key; }))
		{
			Copy(Mapping, Mapping.Key);
		}
	}
	UEnhancedInputLibrary::RequestRebuildControlMappingsUsingContext(&Context, true);
}

FKey MindBindings::GetKey(FName Action)
{
	const FEnhancedActionKeyMapping* Found = FindFirst(Live(), Action);
	return Found ? Found->Key : EKeys::Invalid;
}

void MindBindings::Rebind(FName Action, const FKey& Key)
{
	const FKey Old = GetKey(Action);
	TMap<FName, FKey> Keys = MindOptions::GetKeys();
	for (const auto& [Other, Label] : MindData::Rules().Settings.Rebindable)
	{
		if (Other != Action && GetKey(Other) == Key)
		{
			Keys.Add(Other, Old);
		}
	}
	Keys.Add(Action, Key);
	// de volta à de fábrica: não é mais uma troca
	for (auto It = Keys.CreateIterator(); It; ++It)
	{
		const FEnhancedActionKeyMapping* First = FindFirst(Factory(), It->Key);
		if (First && First->Key == It->Value)
		{
			It.RemoveCurrent();
		}
	}
	MindOptions::SetKeys(Keys);
	Rebuild();
}

bool MindBindings::CanUse(const FKey& Key)
{
	return Key.IsValid() && !Key.IsGamepadKey() && !Key.IsAxis1D() && !Key.IsAxis2D() && !Key.IsTouch() && !Key.IsGesture() && Key != EKeys::Escape && Key != EKeys::MouseScrollUp && Key != EKeys::MouseScrollDown && Key != EKeys::AnyKey;
}
