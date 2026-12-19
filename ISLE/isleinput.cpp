#define INITGUID

#include "isleinput.h"

#include "3dmanager/lego3dmanager.h"
#include "isleapp.h"
#include "legoeventnotificationparam.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legovideomanager.h"
#include "misc.h"

#include <miniwin/miniwindevice.h>

#ifdef __EMSCRIPTEN__
#include "emscripten/window.h"
#endif

IDirect3DRMMiniwinDevice* GetD3DRMMiniwinDevice()
{
	LegoVideoManager* videoManager = LegoOmni::GetInstance()->GetVideoManager();
	if (!videoManager) {
		return nullptr;
	}
	Lego3DManager* lego3DManager = videoManager->Get3DManager();
	if (!lego3DManager) {
		return nullptr;
	}
	Lego3DView* lego3DView = lego3DManager->GetLego3DView();
	if (!lego3DView) {
		return nullptr;
	}
	Tgl::Device* tglDevice = lego3DView->GetDevice();
	if (!tglDevice) {
		return nullptr;
	}
	IDirect3DRMDevice2* d3drmdev = *(IDirect3DRMDevice2**) tglDevice->ImplementationDataPtr();
	if (!d3drmdev) {
		return nullptr;
	}
	IDirect3DRMMiniwinDevice* d3drmMiniwinDev = nullptr;
	if (!SUCCEEDED(d3drmdev->QueryInterface(IID_IDirect3DRMMiniwinDevice, (void**) &d3drmMiniwinDev))) {
		return nullptr;
	}
	return d3drmMiniwinDev;
}

static const struct {
	SDL_Keycode m_keycode;
	MxU8 m_virtualKey;
} g_virtualKeys[] = {
	{SDLK_BACKSPACE, VK_BACK},
	{SDLK_TAB, VK_TAB},
	{SDLK_CLEAR, VK_CLEAR},
	{SDLK_RETURN, VK_RETURN},
	{SDLK_KP_ENTER, VK_RETURN},
	{SDLK_LSHIFT, VK_SHIFT},
	{SDLK_RSHIFT, VK_SHIFT},
	{SDLK_LCTRL, VK_CONTROL},
	{SDLK_RCTRL, VK_CONTROL},
	{SDLK_LALT, VK_MENU},
	{SDLK_RALT, VK_MENU},
	{SDLK_PAUSE, VK_PAUSE},
	{SDLK_CAPSLOCK, VK_CAPITAL},
	{SDLK_ESCAPE, VK_ESCAPE},
	{SDLK_SPACE, VK_SPACE},
	{SDLK_PAGEUP, VK_PRIOR},
	{SDLK_PAGEDOWN, VK_NEXT},
	{SDLK_END, VK_END},
	{SDLK_HOME, VK_HOME},
	{SDLK_LEFT, VK_LEFT},
	{SDLK_UP, VK_UP},
	{SDLK_RIGHT, VK_RIGHT},
	{SDLK_DOWN, VK_DOWN},
	{SDLK_SELECT, VK_SELECT},
	{SDLK_EXECUTE, VK_EXECUTE},
	{SDLK_PRINTSCREEN, VK_SNAPSHOT},
	{SDLK_INSERT, VK_INSERT},
	{SDLK_DELETE, VK_DELETE},
	{SDLK_HELP, VK_HELP},
	{SDLK_LGUI, VK_LWIN},
	{SDLK_RGUI, VK_RWIN},
	{SDLK_APPLICATION, VK_APPS},
	{SDLK_KP_0, VK_NUMPAD0},
	{SDLK_KP_MULTIPLY, VK_MULTIPLY},
	{SDLK_KP_PLUS, VK_ADD},
	{SDLK_KP_MINUS, VK_SUBTRACT},
	{SDLK_KP_PERIOD, VK_DECIMAL},
	{SDLK_KP_DIVIDE, VK_DIVIDE},
	{SDLK_NUMLOCKCLEAR, VK_NUMLOCK},
	{SDLK_SCROLLLOCK, VK_SCROLL},
	{SDLK_SEMICOLON, VK_OEM_1},
	{SDLK_EQUALS, VK_OEM_PLUS},
	{SDLK_PLUS, VK_OEM_PLUS},
	{SDLK_COMMA, VK_OEM_COMMA},
	{SDLK_MINUS, VK_OEM_MINUS},
	{SDLK_PERIOD, VK_OEM_PERIOD},
	{SDLK_SLASH, VK_OEM_2},
	{SDLK_HASH, VK_OEM_2},
	{SDLK_GRAVE, VK_OEM_3},
	{SDLK_LEFTBRACKET, VK_OEM_4},
	{SDLK_BACKSLASH, VK_OEM_5},
	{SDLK_RIGHTBRACKET, VK_OEM_6},
	{SDLK_APOSTROPHE, VK_OEM_7},
	{SDLK_LESS, VK_OEM_102},
};

MxU8 IsleInput::TranslateKeycodeToVirtualKey(SDL_Keycode p_key)
{
	if (p_key >= SDLK_A && p_key <= SDLK_Z) {
		return 'A' + (p_key - SDLK_A);
	}

	if (p_key >= SDLK_0 && p_key <= SDLK_9) {
		return '0' + (p_key - SDLK_0);
	}

	if (p_key >= SDLK_F1 && p_key <= SDLK_F12) {
		return VK_F1 + (p_key - SDLK_F1);
	}

	if (p_key >= SDLK_F13 && p_key <= SDLK_F24) {
		return VK_F13 + (p_key - SDLK_F13);
	}

	if (p_key >= SDLK_KP_1 && p_key <= SDLK_KP_9) {
		return VK_NUMPAD1 + (p_key - SDLK_KP_1);
	}

	if (p_key >= 0xc0 && p_key <= 0xff) {
		return p_key;
	}

	for (const auto& key : g_virtualKeys) {
		if (key.m_keycode == p_key) {
			return key.m_virtualKey;
		}
	}

	return 0;
}

MxU8 IsleInput::MapMouseButtonFlagsToModifier(SDL_MouseButtonFlags p_flags)
{
	// [library:window]
	// Map button states to Windows button states (LegoEventNotificationParam)
	// Not mapping mod keys SHIFT and CTRL since they are not used by the game.

	MxU8 modifier = 0;
	if (p_flags & SDL_BUTTON_LMASK) {
		modifier |= LegoEventNotificationParam::c_lButtonState;
	}
	if (p_flags & SDL_BUTTON_RMASK) {
		modifier |= LegoEventNotificationParam::c_rButtonState;
	}

	return modifier;
}

void IsleInput::ConvertEventToRenderCoordinates(SDL_Event* p_event)
{
	switch (p_event->type) {
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
	case SDL_EVENT_MOUSE_MOTION:
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		IDirect3DRMMiniwinDevice* device = GetD3DRMMiniwinDevice();
		if (device) {
			if (!device->ConvertEventToRenderCoordinates(p_event)) {
				SDL_Log("Failed to convert event coordinates: %s", SDL_GetError());
			}

			device->Release();
		}

#ifdef __EMSCRIPTEN__
		Emscripten_ConvertEventToRenderCoordinates(p_event);
#endif
		break;
	}
}

void IsleInput::HandleKeyDown(const SDL_KeyboardEvent& p_event)
{
	if (p_event.repeat) {
		return;
	}

	SDL_Keycode keyCode = p_event.key;

	if ((p_event.mod & SDL_KMOD_LALT) && keyCode == SDLK_RETURN) {
		SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
	}
	else {
		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, TranslateKeycodeToVirtualKey(keyCode));
		}
	}
}
