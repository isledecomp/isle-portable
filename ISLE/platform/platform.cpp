#include "platform.h"

#include <SDL3/SDL_filesystem.h>

char* IslePlatform::GetPrefPath()
{
	return SDL_GetPrefPath("isledecomp", "isle");
}
