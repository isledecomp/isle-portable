#include "legoinputdevices.h"

#include "extensions/thirdpersoncamera.h"
#include "legoinputmanager.h"
#include "misc.h"
#include "misc/legoutil.h"

#ifdef MINIWIN
#include "miniwin/dinput.h"
#endif

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <limits.h>
#include <vector>

using namespace Extensions;

static LegoInputDevices* g_inputDevices = NULL;

#ifdef MINIWIN
struct LegoInputDevicesCallbacks {
	static void FilterKeyboardState(BYTE* p_state, DWORD p_size, void* p_userdata)
	{
		LegoInputDevices* devices = (LegoInputDevices*) p_userdata;

		if (devices->m_wasd) {
			p_state[DIK_UP] = p_state[DIK_W];
			p_state[DIK_DOWN] = p_state[DIK_S];
			p_state[DIK_LEFT] = p_state[DIK_A];
			p_state[DIK_RIGHT] = p_state[DIK_D];
			p_state[DIK_NUMPAD8] = 0;
			p_state[DIK_NUMPAD2] = 0;
			p_state[DIK_NUMPAD4] = 0;
			p_state[DIK_NUMPAD6] = 0;
		}

		if (devices->m_touchScheme == LegoInputDevices::e_arrowKeys) {
			for (auto& [fingerID, touchFlags] : devices->m_touchFlags) {
				if (touchFlags & LegoInputManager::c_up) {
					p_state[DIK_UP] = 0x80;
				}
				if (touchFlags & LegoInputManager::c_down) {
					p_state[DIK_DOWN] = 0x80;
				}
				if (touchFlags & LegoInputManager::c_left) {
					p_state[DIK_LEFT] = 0x80;
				}
				if (touchFlags & LegoInputManager::c_right) {
					p_state[DIK_RIGHT] = 0x80;
				}
			}
		}
	}

	static MMRESULT GetJoystickPosition(UINT p_joyID, LPJOYINFOEX p_info, void* p_userdata)
	{
		LegoInputDevices* devices = (LegoInputDevices*) p_userdata;

		MxS16 xPos = 0, yPos = 0;
#ifndef __3DS__
		for (const auto& [id, joystick] : devices->m_joysticks) {
			xPos = SDL_GetGamepadAxis(joystick.first, SDL_GAMEPAD_AXIS_LEFTX);
			yPos = SDL_GetGamepadAxis(joystick.first, SDL_GAMEPAD_AXIS_LEFTY);
			if (xPos > -8000 && xPos < 8000) {
				xPos = 0;
			}
			if (yPos > -8000 && yPos < 8000) {
				yPos = 0;
			}

			if (xPos || yPos) {
				break;
			}
		}
#else
		// The circle pad doubles as the cursor stick, so the d-pad is used for
		// direct movement instead
		for (const auto& [id, joystick] : devices->m_joysticks) {
			if (SDL_GetGamepadButton(joystick.first, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) {
				xPos = SDL_JOYSTICK_AXIS_MIN;
			}
			else if (SDL_GetGamepadButton(joystick.first, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) {
				xPos = SDL_JOYSTICK_AXIS_MAX;
			}

			if (SDL_GetGamepadButton(joystick.first, SDL_GAMEPAD_BUTTON_DPAD_UP)) {
				yPos = SDL_JOYSTICK_AXIS_MIN;
			}
			else if (SDL_GetGamepadButton(joystick.first, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) {
				yPos = SDL_JOYSTICK_AXIS_MAX;
			}

			if (xPos || yPos) {
				break;
			}
		}
#endif

		if (!xPos && !yPos) {
			xPos = devices->m_touchVirtualThumb.x;
			yPos = devices->m_touchVirtualThumb.y;
		}

		p_info->dwXpos = xPos + 32768;
		p_info->dwYpos = yPos + 32768;
		p_info->dwButtons = 0;
		p_info->dwPOV = JOY_POVCENTERED;
		return JOYERR_NOERROR;
	}
};
#endif

LegoInputDevices::LegoInputDevices()
	: m_wasd(FALSE), m_touchScheme(e_none), m_touchVirtualThumb{0, 0}, m_touchVirtualThumbOrigin{0, 0},
	  m_touchFinger(0), m_hapticsInitialized(FALSE)
{
#ifdef MINIWIN
	Miniwin_SetKeyboardFilter(LegoInputDevicesCallbacks::FilterKeyboardState, this);
	Miniwin_SetJoystickSource(LegoInputDevicesCallbacks::GetJoystickPosition, this);
#endif
}

LegoInputDevices::~LegoInputDevices()
{
#ifdef MINIWIN
	Miniwin_SetKeyboardFilter(NULL, NULL);
	Miniwin_SetJoystickSource(NULL, NULL);
#endif

	for (const auto& [id, joystick] : m_joysticks) {
		if (joystick.second) {
			SDL_CloseHaptic(joystick.second);
		}

		SDL_CloseGamepad(joystick.first);
	}

	for (const auto& [id, haptic] : m_mice) {
		if (haptic) {
			SDL_CloseHaptic(haptic);
		}
	}

	for (const auto& [id, haptic] : m_otherHaptics) {
		SDL_CloseHaptic(haptic);
	}
}

LegoInputDevices* LegoInputDevices::GetInstance()
{
	if (!g_inputDevices) {
		g_inputDevices = new LegoInputDevices();
	}

	return g_inputDevices;
}

void LegoInputDevices::DestroyInstance()
{
	delete g_inputDevices;
	g_inputDevices = NULL;
}

void LegoInputDevices::AddMouse(SDL_MouseID p_mouseID)
{
	if (m_mice.count(p_mouseID)) {
		return;
	}

	// Currently no way to get an individual haptic device for a mouse.
	SDL_Haptic* haptic = SDL_OpenHapticFromMouse();
	if (haptic) {
		if (!SDL_InitHapticRumble(haptic)) {
			SDL_CloseHaptic(haptic);
			haptic = nullptr;
		}
	}

	m_mice[p_mouseID] = haptic;
}

void LegoInputDevices::RemoveMouse(SDL_MouseID p_mouseID)
{
	if (!m_mice.count(p_mouseID)) {
		return;
	}

	if (m_mice[p_mouseID]) {
		SDL_CloseHaptic(m_mice[p_mouseID]);
	}

	m_mice.erase(p_mouseID);
}

void LegoInputDevices::AddJoystick(SDL_JoystickID p_joystickID)
{
	if (m_joysticks.count(p_joystickID)) {
		return;
	}

	SDL_Gamepad* joystick = SDL_OpenGamepad(p_joystickID);
	if (joystick) {
		SDL_Haptic* haptic = SDL_OpenHapticFromJoystick(SDL_GetGamepadJoystick(joystick));
		if (haptic) {
			if (!SDL_InitHapticRumble(haptic)) {
				SDL_CloseHaptic(haptic);
				haptic = nullptr;
			}
		}

		m_joysticks[p_joystickID] = {joystick, haptic};
	}
	else {
		SDL_Log("Failed to open gamepad: %s", SDL_GetError());
	}
}

void LegoInputDevices::RemoveJoystick(SDL_JoystickID p_joystickID)
{
	if (!m_joysticks.count(p_joystickID)) {
		return;
	}

	if (m_joysticks[p_joystickID].second) {
		SDL_CloseHaptic(m_joysticks[p_joystickID].second);
	}

	SDL_CloseGamepad(m_joysticks[p_joystickID].first);
	m_joysticks.erase(p_joystickID);
}

MxBool LegoInputDevices::HandleTouchEvent(SDL_Event* p_event, TouchScheme p_touchScheme)
{
	if (Extension<ThirdPersonCameraExt>::Call(TP::HandleTouchInput, p_event).value_or(FALSE)) {
		return FALSE;
	}

	const SDL_TouchFingerEvent& event = p_event->tfinger;
	m_touchScheme = p_touchScheme;
	UpdateUseJoystick();

	switch (p_touchScheme) {
	case e_mouse:
		// Handled in LegoCameraController
		return FALSE;
	case e_arrowKeys:
		switch (p_event->type) {
		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
			m_touchFlags.erase(event.fingerID);
			break;
		case SDL_EVENT_FINGER_DOWN:
		case SDL_EVENT_FINGER_MOTION:
			m_touchFlags[event.fingerID] = 0;

			if (event.y > 3.0 / 4.0) {
				if (event.x < 1.0 / 3.0) {
					m_touchFlags[event.fingerID] |= LegoInputManager::c_left;
				}
				else if (event.x > 2.0 / 3.0) {
					m_touchFlags[event.fingerID] |= LegoInputManager::c_right;
				}
				else {
					m_touchFlags[event.fingerID] |= LegoInputManager::c_down;
				}
			}
			else {
				m_touchFlags[event.fingerID] |= LegoInputManager::c_up;
			}
			break;
		}
		break;
	case e_gamepad: {
		switch (p_event->type) {
		case SDL_EVENT_FINGER_DOWN:
			if (!m_touchFinger) {
				m_touchFinger = event.fingerID;
				m_touchVirtualThumb = {0, 0};
				m_touchVirtualThumbOrigin = {event.x, event.y};
			}
			break;
		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
			if (event.fingerID == m_touchFinger) {
				m_touchFinger = 0;
				m_touchVirtualThumb = {0, 0};
				m_touchVirtualThumbOrigin = {0, 0};
			}
			break;
		case SDL_EVENT_FINGER_MOTION:
			if (event.fingerID == m_touchFinger) {
				const float thumbstickRadius = 0.25f;
				const float deltaX =
					SDL_clamp(event.x - m_touchVirtualThumbOrigin.x, -thumbstickRadius, thumbstickRadius);
				const float deltaY =
					SDL_clamp(event.y - m_touchVirtualThumbOrigin.y, -thumbstickRadius, thumbstickRadius);

				m_touchVirtualThumb = {
					(int) (deltaX / thumbstickRadius * 32767.0f),
					(int) (deltaY / thumbstickRadius * 32767.0f),
				};
			}
			break;
		}
		break;
	}
	default:
		break;
	}

	return TRUE;
}

void LegoInputDevices::ReleaseTouchFinger(SDL_FingerID p_fingerID)
{
	if (m_touchFinger == p_fingerID) {
		m_touchFinger = 0;
		m_touchVirtualThumb = {0, 0};
		m_touchVirtualThumbOrigin = {0, 0};
	}

	m_touchFlags.erase(p_fingerID);
}

MxBool LegoInputDevices::HandleRumbleEvent(
	float p_strength,
	float p_lowFrequencyRumble,
	float p_highFrequencyRumble,
	MxU32 p_milliseconds
)
{
	if (!m_hapticsInitialized) {
		InitializeHaptics();
		m_hapticsInitialized = TRUE;
	}

	SDL_Haptic* haptic = nullptr;
	std::visit(
		overloaded{
			[](SDL_KeyboardID_v p_id) {},
			[&haptic, this](SDL_MouseID_v p_id) {
				if (m_mice.count((SDL_MouseID) p_id)) {
					haptic = m_mice[(SDL_MouseID) p_id];
				}
			},
			[&haptic, this](SDL_JoystickID_v p_id) {
				if (m_joysticks.count((SDL_JoystickID) p_id)) {
					haptic = m_joysticks[(SDL_JoystickID) p_id].second;
				}
			},
			[&haptic, this](SDL_TouchID_v p_id) {
				// We can't currently correlate Touch devices with Haptic devices
				if (!m_otherHaptics.empty()) {
					haptic = m_otherHaptics.begin()->second;
				}
			}
		},
		m_lastInputMethod
	);

	if (haptic) {
		return SDL_PlayHapticRumble(haptic, p_strength, p_milliseconds);
	}

	// A joystick isn't necessarily a haptic device; try basic rumble instead
	if (const SDL_JoystickID_v* joystick = std::get_if<SDL_JoystickID_v>(&m_lastInputMethod)) {
		if (m_joysticks.count((SDL_JoystickID) *joystick)) {
			return SDL_RumbleGamepad(
				m_joysticks[(SDL_JoystickID) *joystick].first,
				SDL_clamp(p_lowFrequencyRumble, 0, 1) * USHRT_MAX,
				SDL_clamp(p_highFrequencyRumble, 0, 1) * USHRT_MAX,
				p_milliseconds
			);
		}
	}

	return FALSE;
}

void LegoInputDevices::InitializeHaptics()
{
	// We don't get added/removed events for haptic devices that are not joysticks or mice,
	// so we initialize "otherHaptics" once at this point.
	std::vector<SDL_HapticID> existingHaptics;

	for (const auto& [id, haptic] : m_mice) {
		if (haptic) {
			existingHaptics.push_back(SDL_GetHapticID(haptic));
		}
	}

	for (const auto& [id, joystick] : m_joysticks) {
		if (joystick.second) {
			existingHaptics.push_back(SDL_GetHapticID(joystick.second));
		}
	}

	int count;
	SDL_HapticID* haptics = SDL_GetHaptics(&count);
	if (haptics) {
		for (int i = 0; i < count; i++) {
			if (std::find(existingHaptics.begin(), existingHaptics.end(), haptics[i]) == existingHaptics.end()) {
				SDL_Haptic* haptic = SDL_OpenHaptic(haptics[i]);
				if (haptic) {
					if (SDL_InitHapticRumble(haptic)) {
						m_otherHaptics[haptics[i]] = haptic;
					}
					else {
						SDL_CloseHaptic(haptic);
					}
				}
			}
		}

		SDL_free(haptics);
	}
}

void LegoInputDevices::UpdateLastInputMethod(SDL_Event* p_event)
{
	switch (p_event->type) {
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
		m_lastInputMethod = SDL_KeyboardID_v{p_event->key.which};
		break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		m_lastInputMethod = SDL_MouseID_v{p_event->button.which};
		break;
	case SDL_EVENT_MOUSE_MOTION:
		m_lastInputMethod = SDL_MouseID_v{p_event->motion.which};
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		m_lastInputMethod = SDL_JoystickID_v{p_event->gbutton.which};
		break;
	case SDL_EVENT_GAMEPAD_AXIS_MOTION:
		m_lastInputMethod = SDL_JoystickID_v{p_event->gaxis.which};
		break;
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		m_lastInputMethod = SDL_TouchID_v{p_event->tfinger.touchID};
		break;
	default:
		return;
	}

	UpdateUseJoystick();
}

void LegoInputDevices::UpdateUseJoystick()
{
	if (InputManager()) {
		InputManager()->SetUseJoystick(
			std::holds_alternative<SDL_JoystickID_v>(m_lastInputMethod) ||
			(std::holds_alternative<SDL_TouchID_v>(m_lastInputMethod) && m_touchScheme == e_gamepad)
		);
	}
}
