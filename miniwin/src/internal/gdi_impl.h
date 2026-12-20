#pragma once

#include "miniwin/windows.h"

#include <SDL3/SDL.h>

struct HFONT__ {
	int height;
};

struct HDC__ {
	SDL_Surface* surface;
	HFONT font;
	COLORREF textColor;
	COLORREF bkColor;
	int bkMode;
};

HDC CreateSurfaceDC(SDL_Surface* surface);
void DestroySurfaceDC(HDC hdc);
