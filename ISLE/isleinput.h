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
void HandleGamepadButtonDown(const SDL_GamepadButtonEvent& p_event);
void HandleGamepadButtonUp(const SDL_GamepadButtonEvent& p_event);
void HandleGamepadAxisMotion(const SDL_GamepadAxisEvent& p_event);
void HandleMouseMotion(const SDL_MouseMotionEvent& p_event);
void HandleMouseButtonDown(const SDL_MouseButtonEvent& p_event);
void HandleMouseButtonUp(const SDL_MouseButtonEvent& p_event);
void HandleFingerMotion(SDL_Event* p_event);
void HandleFingerDown(SDL_Event* p_event);
void HandleFingerUp(SDL_Event* p_event);
void MoveVirtualMouseViaJoystick();
void DetectDoubleTap(const SDL_TouchFingerEvent& p_event);
} // namespace IsleInput

#endif // ISLEINPUT_H
