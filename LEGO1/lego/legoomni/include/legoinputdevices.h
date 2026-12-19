#ifndef LEGOINPUTDEVICES_H
#define LEGOINPUTDEVICES_H

#include "lego1_export.h"
#include "mxtypes.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_touch.h>

#include <map>

class LegoInputDevices {
public:
	enum TouchScheme {
		e_none = -1,
		e_mouse = 0,
		e_arrowKeys,
		e_gamepad,
	};

	LegoInputDevices();

	LEGO1_EXPORT static LegoInputDevices* GetInstance();
	LEGO1_EXPORT static void DestroyInstance();

	MxBool GetWasd() { return m_wasd; }
	void SetWasd(MxBool p_wasd) { m_wasd = p_wasd; }

	LEGO1_EXPORT MxBool HandleTouchEvent(SDL_Event* p_event, TouchScheme p_touchScheme);
	void ReleaseTouchFinger(SDL_FingerID p_fingerID);

private:
	friend class LegoInputManager;

	MxBool m_wasd;
	TouchScheme m_touchScheme;
	SDL_Point m_touchVirtualThumb;
	SDL_FPoint m_touchVirtualThumbOrigin;
	SDL_FingerID m_touchFinger;
	std::map<SDL_FingerID, MxU32> m_touchFlags;
};

inline LegoInputDevices* InputDevices()
{
	return LegoInputDevices::GetInstance();
}

#endif // LEGOINPUTDEVICES_H
