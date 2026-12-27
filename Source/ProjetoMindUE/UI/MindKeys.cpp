#include "UI/MindKeys.h"

#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"

FString MindKeys::GetLabel(const FKey& Key)
{
	static const TMap<FKey, FString> Names = {
		{ EKeys::SpaceBar, TEXT("ESPAÇO") }, { EKeys::LeftControl, TEXT("CTRL") }, { EKeys::LeftShift, TEXT("SHIFT") }, { EKeys::Escape, TEXT("ESC") }, { EKeys::Tab, TEXT("TAB") }, { EKeys::Enter, TEXT("ENTER") },
		{ EKeys::LeftMouseButton, TEXT("LMB") }, { EKeys::RightMouseButton, TEXT("RMB") }, { EKeys::MiddleMouseButton, TEXT("MMB") }, { EKeys::MouseScrollDown, TEXT("RODA") }, { EKeys::MouseScrollUp, TEXT("RODA") },
		{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") }, { EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
		{ EKeys::Gamepad_Special_Left, TEXT("BACK") }, { EKeys::Gamepad_Special_Right, TEXT("START") }, { EKeys::Gamepad_LeftThumbstick, TEXT("L3") }, { EKeys::Gamepad_RightThumbstick, TEXT("R3") },
		{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") }, { EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") }, { EKeys::Gamepad_LeftTriggerAxis, TEXT("LT") }, { EKeys::Gamepad_RightTriggerAxis, TEXT("RT") },
		{ EKeys::Gamepad_DPad_Up, TEXT("↑") }, { EKeys::Gamepad_DPad_Down, TEXT("↓") }, { EKeys::Gamepad_DPad_Left, TEXT("←") }, { EKeys::Gamepad_DPad_Right, TEXT("→") } };
	const FString* Name = Names.Find(Key);
	return Name ? *Name : Key.GetDisplayName(false).ToString().ToUpper();
}

FString MindKeys::GetLabel(FName Action, bool bPad)
{
	const UInputMappingContext& Context = *LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/Mind/Input/IMC_Mind.IMC_Mind"));
	const FName Name(TEXT("IA_") + Action.ToString());
	const FEnhancedActionKeyMapping* Found = Context.GetMappings().FindByPredicate([&](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Action && Mapping.Action->GetFName() == Name && Mapping.Key.IsGamepadKey() == bPad; });
	return Found ? GetLabel(Found->Key) : FString(TEXT("—"));
}
