#ifndef ISLEINPUT_H
#define ISLEINPUT_H

#include "mxtypes.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>

struct IDirect3DRMMiniwinDevice;

IDirect3DRMMiniwinDevice* GetD3DRMMiniwinDevice();

namespace IsleInput
{
MxU8 TranslateKeycodeToVirtualKey(SDL_Keycode p_key);
MxU8 MapMouseButtonFlagsToModifier(SDL_MouseButtonFlags p_flags);
void ConvertEventToRenderCoordinates(SDL_Event* p_event);
void HandleKeyDown(const SDL_KeyboardEvent& p_event);
} // namespace IsleInput

#endif // ISLEINPUT_H
