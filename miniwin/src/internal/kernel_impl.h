#pragma once

#include "miniwin/windows.h"

#include <SDL3/SDL_iostream.h>

HANDLE Miniwin_CreateFileHandle(SDL_IOStream* p_file);

SDL_IOStream* Miniwin_GetFileStream(HANDLE p_handle);
