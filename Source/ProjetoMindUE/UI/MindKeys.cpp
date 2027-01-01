#include "UI/MindKeys.h"

#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Player/MindBindings.h"
#include "Player/MindPads.h"

namespace
{
	EMindPad Pad = EMindPad::None;
}

FString MindKeys::GetLabel(const FKey& Key)
{
	// as setas do teclado vão por extenso: as desenhadas são as do controle
	static const TMap<FKey, FString> Names = {
		{ EKeys::SpaceBar, TEXT("ESPAÇO") }, { EKeys::LeftControl, TEXT("CTRL") }, { EKeys::LeftShift, TEXT("SHIFT") }, { EKeys::LeftAlt, TEXT("ALT") }, { EKeys::RightControl, TEXT("CTRL DIR.") }, { EKeys::RightShift, TEXT("SHIFT DIR.") }, { EKeys::RightAlt, TEXT("ALT GR") },
		{ EKeys::Escape, TEXT("ESC") }, { EKeys::Tab, TEXT("TAB") }, { EKeys::Enter, TEXT("ENTER") }, { EKeys::CapsLock, TEXT("CAPS") }, { EKeys::BackSpace, TEXT("APAGAR") }, { EKeys::Delete, TEXT("DEL") }, { EKeys::Insert, TEXT("INS") }, { EKeys::Home, TEXT("HOME") }, { EKeys::End, TEXT("END") }, { EKeys::PageUp, TEXT("PG UP") }, { EKeys::PageDown, TEXT("PG DN") },
		{ EKeys::Up, TEXT("CIMA") }, { EKeys::Down, TEXT("BAIXO") }, { EKeys::Left, TEXT("ESQUERDA") }, { EKeys::Right, TEXT("DIREITA") },
		{ EKeys::NumPadZero, TEXT("NUM 0") }, { EKeys::NumPadOne, TEXT("NUM 1") }, { EKeys::NumPadTwo, TEXT("NUM 2") }, { EKeys::NumPadThree, TEXT("NUM 3") }, { EKeys::NumPadFour, TEXT("NUM 4") }, { EKeys::NumPadFive, TEXT("NUM 5") }, { EKeys::NumPadSix, TEXT("NUM 6") }, { EKeys::NumPadSeven, TEXT("NUM 7") }, { EKeys::NumPadEight, TEXT("NUM 8") }, { EKeys::NumPadNine, TEXT("NUM 9") },
		{ EKeys::Multiply, TEXT("NUM *") }, { EKeys::Add, TEXT("NUM +") }, { EKeys::Subtract, TEXT("NUM -") }, { EKeys::Decimal, TEXT("NUM .") }, { EKeys::Divide, TEXT("NUM /") },
		{ EKeys::LeftMouseButton, TEXT("LMB") }, { EKeys::RightMouseButton, TEXT("RMB") }, { EKeys::MiddleMouseButton, TEXT("MMB") }, { EKeys::ThumbMouseButton, TEXT("MOUSE 4") }, { EKeys::ThumbMouseButton2, TEXT("MOUSE 5") }, { EKeys::MouseScrollDown, TEXT("RODA") }, { EKeys::MouseScrollUp, TEXT("RODA") },
		{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") }, { EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
		{ EKeys::Gamepad_Special_Left, TEXT("BACK") }, { EKeys::Gamepad_Special_Right, TEXT("START") }, { EKeys::Gamepad_LeftThumbstick, TEXT("L3") }, { EKeys::Gamepad_RightThumbstick, TEXT("R3") },
		{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") }, { EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") }, { EKeys::Gamepad_LeftTriggerAxis, TEXT("LT") }, { EKeys::Gamepad_RightTriggerAxis, TEXT("RT") },
		{ EKeys::Gamepad_DPad_Up, TEXT("↑") }, { EKeys::Gamepad_DPad_Down, TEXT("↓") }, { EKeys::Gamepad_DPad_Left, TEXT("←") }, { EKeys::Gamepad_DPad_Right, TEXT("→") } };
	static const TMap<FKey, FString> Sony = {
		{ EKeys::Gamepad_FaceButton_Bottom, TEXT("✕") }, { EKeys::Gamepad_FaceButton_Right, TEXT("○") }, { EKeys::Gamepad_FaceButton_Left, TEXT("□") }, { EKeys::Gamepad_FaceButton_Top, TEXT("△") }, { EKeys::Gamepad_Special_Right, TEXT("OPTIONS") },
		{ EKeys::Gamepad_LeftShoulder, TEXT("L1") }, { EKeys::Gamepad_RightShoulder, TEXT("R1") }, { EKeys::Gamepad_LeftTrigger, TEXT("L2") }, { EKeys::Gamepad_RightTrigger, TEXT("R2") }, { EKeys::Gamepad_LeftTriggerAxis, TEXT("L2") }, { EKeys::Gamepad_RightTriggerAxis, TEXT("R2") } };
	if (Pad != EMindPad::None && Key == EKeys::Gamepad_Special_Left)
	{
		return Pad == EMindPad::DualSense ? TEXT("CREATE") : TEXT("SHARE");
	}
	const FString* Name = Pad != EMindPad::None ? Sony.Find(Key) : nullptr;
	Name = Name ? Name : Names.Find(Key);
	return Name ? *Name : Key.IsValid() ? Key.GetDisplayName(false).ToString().ToUpper() : FString(TEXT("—"));
}

FString MindKeys::GetLabel(FName Action, bool bPad)
{
	const FName Name(TEXT("IA_") + Action.ToString());
	const FEnhancedActionKeyMapping* Found = MindBindings::GetContext().GetMappings().FindByPredicate([&](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Action && Mapping.Action->GetFName() == Name && Mapping.Key.IsGamepadKey() == bPad; });
	return GetLabel(Found ? Found->Key : EKeys::Invalid);
}

void MindKeys::UsePad(EMindPad Model)
{
	Pad = Model;
}

TArray<FString> MindKeys::GetMoveLabels(bool bPad)
{
	if (bPad)
	{
		return { TEXT("L") };
	}
	TArray<FString> Labels;
	for (const TCHAR* Action : { TEXT("move_forward"), TEXT("move_left"), TEXT("move_back"), TEXT("move_right") })
	{
		Labels.Add(GetLabel(MindBindings::GetKey(Action)));
	}
	return Labels;
}
