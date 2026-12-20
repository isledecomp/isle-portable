#include "platform.h"

#include "../isleapp.h"

#include <SDL3/SDL_hints.h>

class DOSPlatform : public IslePlatform {
public:
	void PreInit(SDL_InitFlags& p_flags) override
	{
		SDL_SetHint("SDL_DOS_ALLOW_DIRECT_FRAMEBUFFER", "1");
		p_flags &= ~SDL_INIT_HAPTIC;
	}

	void SetDefaults(Defaults& p_defaults) override
	{
		p_defaults.m_drawCursor = TRUE;
		p_defaults.m_islandQuality = 1;
		p_defaults.m_maxLod = 1.0f;
		p_defaults.m_xRes = 320;
		p_defaults.m_yRes = 200;
	}

	bool OnWindowCreated(SDL_Window* p_window) override
	{
		// DOS: request an 8-bit (INDEX8) fullscreen mode so the VESA
		// framebuffer is paletted and we can blit INDEX8 surfaces directly.
		SDL_DisplayMode mode = {};
		mode.w = g_targetWidth;
		mode.h = g_targetHeight;
		mode.format = SDL_PIXELFORMAT_INDEX8;
		SDL_SetWindowFullscreenMode(p_window, &mode);
		return true;
	}

	InputProfile GetInputProfile() override { return {true, false, true, true}; }
};

IslePlatform* Platform()
{
	static DOSPlatform g_platform;
	return &g_platform;
}
