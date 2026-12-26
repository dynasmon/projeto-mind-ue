#include "Import/MindControls.h"

#include "Import/MindAssets.h"
#include "Import/MindJson.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"

namespace
{
	/** Ações da Godot que são, juntas, um eixo de duas dimensões. */
	struct FMindDirection
	{
		const TCHAR* Json;
		const TCHAR* Asset;
		FVector2D Value;
	};
	const FMindDirection Directions[] = {
		{ TEXT("move_left"), TEXT("Move"), FVector2D(-1.0, 0.0) },
		{ TEXT("move_right"), TEXT("Move"), FVector2D(1.0, 0.0) },
		{ TEXT("move_forward"), TEXT("Move"), FVector2D(0.0, 1.0) },
		{ TEXT("move_back"), TEXT("Move"), FVector2D(0.0, -1.0) },
		{ TEXT("look_left"), TEXT("Look"), FVector2D(-1.0, 0.0) },
		{ TEXT("look_right"), TEXT("Look"), FVector2D(1.0, 0.0) },
		{ TEXT("look_up"), TEXT("Look"), FVector2D(0.0, 1.0) },
		{ TEXT("look_down"), TEXT("Look"), FVector2D(0.0, -1.0) },
	};

	const FMindDirection* DirectionOf(const FString& JsonAction)
	{
		return Algo::FindByPredicate(Directions, [&](const FMindDirection& Direction) { return JsonAction == Direction.Json; });
	}

	/** "skill_q" vira /Game/Mind/Input/IA_SkillQ. */
	FString PackageOf(const FString& JsonAction)
	{
		FString Name;
		if (const FMindDirection* Direction = DirectionOf(JsonAction))
		{
			Name = Direction->Asset;
		}
		else
		{
			TArray<FString> Words;
			JsonAction.ParseIntoArray(Words, TEXT("_"));
			for (const FString& Word : Words)
			{
				Name += Word.Left(1).ToUpper() + Word.Mid(1);
			}
		}
		return MindAssets::InputFolder / (TEXT("IA_") + Name);
	}
	const FString ContextPackage = MindAssets::InputFolder / FString(TEXT("IMC_Mind"));

	/** Um evento de entrada como a Godot o descreve, traduzido. */
	struct FMindEvent
	{
		/** Mais de uma tecla quando a Godot não separa esquerda e direita (Ctrl, Shift). */
		TArray<FKey> Keys;
		/** Eixo do controle, ou -1 em botões e teclas. */
		int32 Axis = INDEX_NONE;
		/** Lado do eixo: -1 ou 1. */
		double Side = 0.0;

		bool IsStick() const { return Axis >= 0 && Axis <= 3; }
		bool IsTrigger() const { return Axis >= 4; }
	};

	/** Falso se o texto do evento não for conhecido. */
	bool ParseEvent(const FString& Text, FMindEvent& Event)
	{
		static const TMap<FString, TArray<FKey>> Named = {
			{ TEXT("Left Mouse Button"), { EKeys::LeftMouseButton } }, { TEXT("Right Mouse Button"), { EKeys::RightMouseButton } },
			{ TEXT("Mouse Wheel Up"), { EKeys::MouseScrollUp } }, { TEXT("Mouse Wheel Down"), { EKeys::MouseScrollDown } },
			{ TEXT("Ctrl"), { EKeys::LeftControl, EKeys::RightControl } }, { TEXT("Shift"), { EKeys::LeftShift, EKeys::RightShift } },
			{ TEXT("Escape"), { EKeys::Escape } }, { TEXT("Tab"), { EKeys::Tab } }, { TEXT("Space"), { EKeys::SpaceBar } },
			{ TEXT("Up"), { EKeys::Up } }, { TEXT("Down"), { EKeys::Down } }, { TEXT("Left"), { EKeys::Left } }, { TEXT("Right"), { EKeys::Right } },
			{ TEXT("1"), { EKeys::One } }, { TEXT("2"), { EKeys::Two } }, { TEXT("3"), { EKeys::Three } },
			{ TEXT("F2"), { EKeys::F2 } }, { TEXT("F3"), { EKeys::F3 } }, { TEXT("F11"), { EKeys::F11 } },
		};
		static const TMap<int32, FKey> PadButtons = {
			{ 0, EKeys::Gamepad_FaceButton_Bottom }, { 1, EKeys::Gamepad_FaceButton_Right }, { 2, EKeys::Gamepad_FaceButton_Left }, { 3, EKeys::Gamepad_FaceButton_Top },
			{ 4, EKeys::Gamepad_Special_Left }, { 6, EKeys::Gamepad_Special_Right }, { 7, EKeys::Gamepad_LeftThumbstick }, { 8, EKeys::Gamepad_RightThumbstick },
			{ 9, EKeys::Gamepad_LeftShoulder }, { 10, EKeys::Gamepad_RightShoulder }, { 11, EKeys::Gamepad_DPad_Up }, { 13, EKeys::Gamepad_DPad_Left }, { 14, EKeys::Gamepad_DPad_Right },
		};
		static const FKey PadAxes[] = { EKeys::Gamepad_Left2D, EKeys::Gamepad_Left2D, EKeys::Gamepad_Right2D, EKeys::Gamepad_Right2D, EKeys::Gamepad_LeftTriggerAxis, EKeys::Gamepad_RightTriggerAxis };

		FString Rest = Text;
		if (Rest.RemoveFromStart(TEXT("Joypad Motion on Axis ")))
		{
			Event.Axis = FCString::Atoi(*Rest);
			const int32 At = Rest.Find(TEXT("with Value "));
			Event.Side = At == INDEX_NONE ? 0.0 : FCString::Atod(*Rest.Mid(At + 11));
			if (FMath::Abs(Event.Side) != 1.0 || Event.Axis >= UE_ARRAY_COUNT(PadAxes))
			{
				return false;
			}
			Event.Keys = { PadAxes[Event.Axis] };
			return true;
		}
		if (Rest.RemoveFromStart(TEXT("Joypad Button ")))
		{
			if (const FKey* Button = PadButtons.Find(FCString::Atoi(*Rest)))
			{
				Event.Keys = { *Button };
			}
			return !Event.Keys.IsEmpty();
		}
		Rest.RemoveFromEnd(TEXT(" - Physical"));
		if (const TArray<FKey>* Keys = Named.Find(Rest))
		{
			Event.Keys = *Keys;
		}
		else if (Rest.Len() == 1 && FChar::IsUpper(Rest[0]))
		{
			Event.Keys = { FKey(*Rest) };
		}
		return !Event.Keys.IsEmpty() && Event.Keys[0].IsValid();
	}

	struct FMindAction
	{
		FString Name;
		double DeadZone = 0.0;
		TArray<FString> Events;
	};

	TArray<FMindAction> LoadActions()
	{
		TArray<FMindAction> Actions;
		if (const TSharedPtr<FJsonObject> Json = FMindJson::Load(TEXT("controles.json")))
		{
			for (const auto& Pair : Json->Values)
			{
				FMindAction& Action = Actions.Emplace_GetRef();
				Action.Name = FString(*Pair.Key);
				Action.DeadZone = Pair.Value->AsObject()->GetNumberField(TEXT("zona_morta"));
				for (const TSharedPtr<FJsonValue>& Event : Pair.Value->AsObject()->GetArrayField(TEXT("eventos")))
				{
					Action.Events.Add(Event->AsString());
				}
			}
		}
		return Actions;
	}
}

void FMindControls::Import()
{
	FMindControls Current;
	Current.Compare();
	if (Current.Errors.IsEmpty())
	{
		return;
	}

	UInputMappingContext* Context = MindAssets::FindOrCreate<UInputMappingContext>(ContextPackage);
	Context->UnmapAll();
	TSet<UInputAction*> Assets;
	for (const FMindAction& Json : LoadActions())
	{
		UInputAction* Action = MindAssets::FindOrCreate<UInputAction>(PackageOf(Json.Name));
		const FMindDirection* Direction = DirectionOf(Json.Name);
		Action->ValueType = Direction ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;
		Assets.Add(Action);
		for (const FString& Text : Json.Events)
		{
			FMindEvent Event;
			if (!ParseEvent(Text, Event))
			{
				Errors.Add(FString::Printf(TEXT("%s: evento desconhecido '%s'"), *Json.Name, *Text));
				continue;
			}
			for (const FKey& Key : Event.Keys)
			{
				// o analógico inteiro é uma entrada só, repetida no JSON uma vez por direção
				if (Event.IsStick() && Context->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Action == Action && Mapping.Key == Key; }))
				{
					continue;
				}
				FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
				if (Event.IsStick())
				{
					UInputModifierDeadZone* DeadZone = NewObject<UInputModifierDeadZone>(Context);
					DeadZone->LowerThreshold = Json.DeadZone;
					DeadZone->Type = EDeadZoneType::Radial;
					Mapping.Modifiers.Add(DeadZone);
				}
				else if (Event.IsTrigger())
				{
					UInputTriggerDown* Down = NewObject<UInputTriggerDown>(Context);
					Down->ActuationThreshold = Json.DeadZone;
					Mapping.Triggers.Add(Down);
				}
				else if (Direction)
				{
					// a tecla chega como (1, 0): leva ao eixo e ao lado certos
					if (Direction->Value.X == 0.0)
					{
						Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));
					}
					if (Direction->Value.X + Direction->Value.Y < 0.0)
					{
						Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
					}
				}
			}
		}
	}
	for (UInputAction* Action : Assets)
	{
		if (!MindAssets::Save(Action))
		{
			Errors.Add(Action->GetName() + TEXT(": não gravou"));
		}
	}
	if (!MindAssets::Save(Context))
	{
		Errors.Add(TEXT("IMC_Mind: não gravou"));
	}
}

void FMindControls::Compare()
{
	const UInputMappingContext* Context = MindAssets::Find<UInputMappingContext>(ContextPackage);
	const TArray<FMindAction> Actions = LoadActions();
	if (!Context || Actions.IsEmpty())
	{
		Errors.Add(Context ? TEXT("controles.json não abriu") : TEXT("IMC_Mind não existe"));
		return;
	}

	TSet<const FEnhancedActionKeyMapping*> Used;
	TSet<FString> Expected = { TEXT("IMC_Mind") };
	for (const FMindAction& Json : Actions)
	{
		const FString Package = PackageOf(Json.Name);
		Expected.Add(FPackageName::GetShortName(Package));
		const UInputAction* Action = MindAssets::Find<UInputAction>(Package);
		const FMindDirection* Direction = DirectionOf(Json.Name);
		if (!Action || Action->ValueType != (Direction ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean))
		{
			Errors.Add(Json.Name + TEXT(": a ação não existe ou tem o tipo errado"));
			continue;
		}

		bool bAnalog = false;
		for (const FString& Text : Json.Events)
		{
			++NumValues;
			FMindEvent Event;
			if (!ParseEvent(Text, Event))
			{
				Errors.Add(FString::Printf(TEXT("%s: evento desconhecido '%s'"), *Json.Name, *Text));
				continue;
			}
			bAnalog |= Event.Axis != INDEX_NONE;
			for (const FKey& Key : Event.Keys)
			{
				const FEnhancedActionKeyMapping* Mapping = Context->GetMappings().FindByPredicate([&](const FEnhancedActionKeyMapping& Item) { return Item.Action == Action && Item.Key == Key; });
				if (!Mapping)
				{
					Errors.Add(FString::Printf(TEXT("%s: falta a tecla %s"), *Json.Name, *Key.ToString()));
					continue;
				}
				Used.Add(Mapping);

				// na Godot o eixo vertical do analógico cresce para baixo; na Unreal, para cima
				FVector Raw(1.0, 0.0, 0.0);
				if (Event.IsStick())
				{
					Raw = Event.Axis % 2 == 0 ? FVector(Event.Side, 0.0, 0.0) : FVector(0.0, -Event.Side, 0.0);
				}
				FInputActionValue Value(Direction ? EInputActionValueType::Axis2D : EInputActionValueType::Axis1D, Raw);
				double DeadZone = 0.0;
				for (const UInputModifier* Modifier : Mapping->Modifiers)
				{
					Value = Modifier->ModifyRaw(nullptr, Value, 0.0f);
					if (const UInputModifierDeadZone* Zone = Cast<UInputModifierDeadZone>(Modifier))
					{
						DeadZone = Zone->LowerThreshold;
					}
				}
				for (const UInputTrigger* Trigger : Mapping->Triggers)
				{
					DeadZone = Trigger->ActuationThreshold;
				}
				const FVector2D Wanted = Direction ? Direction->Value : FVector2D(1.0, 0.0);
				if (!Value.Get<FVector2D>().Equals(Wanted, 1e-4))
				{
					Errors.Add(FString::Printf(TEXT("%s: %s dá %s, esperado %s"), *Json.Name, *Key.ToString(), *Value.Get<FVector2D>().ToString(), *Wanted.ToString()));
				}
				if (Event.Axis != INDEX_NONE && !FMath::IsNearlyEqual(DeadZone, Json.DeadZone, 1e-5))
				{
					Errors.Add(FString::Printf(TEXT("%s: zona morta %g em %s, no JSON %g"), *Json.Name, DeadZone, *Key.ToString(), Json.DeadZone));
				}
			}
		}
		++(bAnalog ? NumValues : NumSkipped);
	}
	if (Used.Num() != Context->GetMappings().Num())
	{
		Errors.Add(FString::Printf(TEXT("IMC_Mind tem %d teclas e o JSON explica %d"), Context->GetMappings().Num(), Used.Num()));
	}
	for (const FString& Name : MindAssets::NamesIn(MindAssets::InputFolder))
	{
		if (!Expected.Contains(Name))
		{
			Errors.Add(Name + TEXT(": não está em controles.json"));
		}
	}
}
