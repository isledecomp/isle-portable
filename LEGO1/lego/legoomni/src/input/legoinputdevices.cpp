#include "legoinputdevices.h"

#include "extensions/thirdpersoncamera.h"
#include "legoinputmanager.h"

#include <SDL3/SDL_stdinc.h>

using namespace Extensions;

static LegoInputDevices* g_inputDevices = NULL;

LegoInputDevices::LegoInputDevices()
	: m_wasd(FALSE), m_touchScheme(e_none), m_touchVirtualThumb{0, 0}, m_touchVirtualThumbOrigin{0, 0}, m_touchFinger(0)
{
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

MxBool LegoInputDevices::HandleTouchEvent(SDL_Event* p_event, TouchScheme p_touchScheme)
{
	if (Extension<ThirdPersonCameraExt>::Call(TP::HandleTouchInput, p_event).value_or(FALSE)) {
		return FALSE;
	}

	const SDL_TouchFingerEvent& event = p_event->tfinger;
	m_touchScheme = p_touchScheme;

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
