#include "miniwin.h"
#include "miniwin/mmsystem.h"

#include <SDL3/SDL.h>

namespace
{
MiniwinJoystickSource g_joystickSource = NULL;
void* g_joystickSourceUserdata = NULL;
} // namespace

MMRESULT joyGetDevCaps(UINT_PTR uJoyID, LPJOYCAPS pjc, UINT cbjc)
{
	if (!pjc || cbjc < sizeof(JOYCAPS)) {
		return MMSYSERR_INVALPARAM;
	}

	if (uJoyID != JOYSTICKID1 || !g_joystickSource) {
		return MMSYSERR_NODRIVER;
	}

	SDL_zerop(pjc);
	SDL_strlcpy(pjc->szPname, "Miniwin Joystick", sizeof(pjc->szPname));
	pjc->wXmax = 65535;
	pjc->wYmax = 65535;
	pjc->wNumButtons = 32;
	pjc->wPeriodMin = 10;
	pjc->wPeriodMax = 1000;
	pjc->wMaxAxes = 2;
	pjc->wNumAxes = 2;
	pjc->wMaxButtons = 32;
	return JOYERR_NOERROR;
}

MMRESULT joyGetPosEx(UINT uJoyID, LPJOYINFOEX pji)
{
	if (!pji || pji->dwSize < sizeof(JOYINFOEX)) {
		return MMSYSERR_INVALPARAM;
	}

	if (uJoyID != JOYSTICKID1 || !g_joystickSource) {
		return JOYERR_UNPLUGGED;
	}

	JOYINFOEX info;
	SDL_zero(info);
	info.dwSize = pji->dwSize;
	info.dwFlags = pji->dwFlags;
	info.dwXpos = 32767;
	info.dwYpos = 32767;
	info.dwPOV = JOY_POVCENTERED;

	MMRESULT result = g_joystickSource(uJoyID, &info, g_joystickSourceUserdata);
	if (result == JOYERR_NOERROR) {
		*pji = info;
	}

	return result;
}

void Miniwin_SetJoystickSource(MiniwinJoystickSource p_source, void* p_userdata)
{
	g_joystickSource = p_source;
	g_joystickSourceUserdata = p_userdata;
}
