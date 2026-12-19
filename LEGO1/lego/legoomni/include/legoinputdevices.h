#ifndef LEGOINPUTDEVICES_H
#define LEGOINPUTDEVICES_H

#include "lego1_export.h"
#include "mxtypes.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_haptic.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_touch.h>

#include <map>
#include <variant>

class LegoInputDevices {
public:
	enum TouchScheme {
		e_none = -1,
		e_mouse = 0,
		e_arrowKeys,
		e_gamepad,
	};

	// clang-format off
	enum class SDL_KeyboardID_v : SDL_KeyboardID {};
	enum class SDL_MouseID_v : SDL_MouseID {};
	enum class SDL_JoystickID_v : SDL_JoystickID {};
	enum class SDL_TouchID_v : SDL_TouchID {};
	// clang-format on

	LegoInputDevices();
	~LegoInputDevices();

	LEGO1_EXPORT static LegoInputDevices* GetInstance();
	LEGO1_EXPORT static void DestroyInstance();

#ifdef MINIWIN
	MxBool GetWasd() { return m_wasd; }
#else
	MxBool GetWasd() { return FALSE; }
#endif
	void SetWasd(MxBool p_wasd) { m_wasd = p_wasd; }

	LEGO1_EXPORT void AddMouse(SDL_MouseID p_mouseID);
	LEGO1_EXPORT void RemoveMouse(SDL_MouseID p_mouseID);
	LEGO1_EXPORT void AddJoystick(SDL_JoystickID p_joystickID);
	LEGO1_EXPORT void RemoveJoystick(SDL_JoystickID p_joystickID);
	LEGO1_EXPORT MxBool HandleTouchEvent(SDL_Event* p_event, TouchScheme p_touchScheme);
	LEGO1_EXPORT MxBool
	HandleRumbleEvent(float p_strength, float p_lowFrequencyRumble, float p_highFrequencyRumble, MxU32 p_milliseconds);
	LEGO1_EXPORT void UpdateLastInputMethod(SDL_Event* p_event);
	void ReleaseTouchFinger(SDL_FingerID p_fingerID);
	const auto& GetLastInputMethod() { return m_lastInputMethod; }

private:
	friend class LegoInputManager;
	friend struct LegoInputDevicesCallbacks;

	void InitializeHaptics();

	MxBool m_wasd;
	TouchScheme m_touchScheme;
	SDL_Point m_touchVirtualThumb;
	SDL_FPoint m_touchVirtualThumbOrigin;
	SDL_FingerID m_touchFinger;
	std::map<SDL_FingerID, MxU32> m_touchFlags;
	std::map<SDL_MouseID, SDL_Haptic*> m_mice;
	std::map<SDL_JoystickID, std::pair<SDL_Gamepad*, SDL_Haptic*>> m_joysticks;
	std::map<SDL_HapticID, SDL_Haptic*> m_otherHaptics;
	std::variant<SDL_KeyboardID_v, SDL_MouseID_v, SDL_JoystickID_v, SDL_TouchID_v> m_lastInputMethod;
	MxBool m_hapticsInitialized;
};

inline LegoInputDevices* InputDevices()
{
	return LegoInputDevices::GetInstance();
}

#endif // LEGOINPUTDEVICES_H
