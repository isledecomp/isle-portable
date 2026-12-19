#pragma once

#include "extensions/multiplayer.h"
#include "extensions/thirdpersoncamera.h"

namespace Extensions
{

inline void OnWorldEnable(LegoWorld* p_world, MxBool p_enable)
{
	Extension<ThirdPersonCameraExt>::Call(TP::HandleWorldEnable, p_world, p_enable);
	Extension<MultiplayerExt>::Call(MP::HandleWorldEnable, p_world, p_enable);
}

inline MxBool IsClonedCharacter(const char* p_name)
{
	return Extension<ThirdPersonCameraExt>::Call(TP::IsClonedCharacter, p_name).value_or(FALSE) ||
		   Extension<MultiplayerExt>::Call(MP::IsClonedCharacter, p_name).value_or(FALSE);
}

}; // namespace Extensions
