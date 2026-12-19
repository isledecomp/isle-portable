#ifndef ISLEINPUT_H
#define ISLEINPUT_H

#include "mxtypes.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>

namespace IsleInput
{
MxU8 TranslateKeycodeToVirtualKey(SDL_Keycode p_key);
void HandleKeyDown(const SDL_KeyboardEvent& p_event);
} // namespace IsleInput

#endif // ISLEINPUT_H
