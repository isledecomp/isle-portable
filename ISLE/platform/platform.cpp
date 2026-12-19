#include "platform.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_mutex.h>

IslePlatform::FrameLock::FrameLock()
{
	Platform()->Lock();
}

IslePlatform::FrameLock::~FrameLock()
{
	Platform()->Unlock();
}

char* IslePlatform::GetPrefPath()
{
	return SDL_GetPrefPath("isledecomp", "isle");
}

void IslePlatform::SetWindowProperties(SDL_PropertiesID p_props)
{
	SDL_SetBooleanProperty(p_props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
#ifdef MINIWIN
	SDL_SetBooleanProperty(p_props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
#endif
}
