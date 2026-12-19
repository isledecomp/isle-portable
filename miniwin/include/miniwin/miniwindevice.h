#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_properties.h>

#define MINIWIN_PROP_N3DS_TOP_SCREEN_BOOLEAN "miniwin.n3ds.top_screen"
#define MINIWIN_PROP_WINDOW_MSAA_SAMPLES_NUMBER "miniwin.window.msaa_samples"
#define MINIWIN_PROP_WINDOW_ANISOTROPIC_FLOAT "miniwin.window.anisotropic"
#define MINIWIN_PROP_WINDOW_LIGHTING_MODEL_NUMBER "miniwin.window.lighting_model"
#define MINIWIN_PROP_WINDOW_RENDER_STYLE_NUMBER "miniwin.window.render_style"

DEFINE_GUID(IID_IDirect3DRMMiniwinDevice, 0x6eb09673, 0x8d30, 0x4d8a, 0x8d, 0x81, 0x34, 0xea, 0x69, 0x30, 0x12, 0x01);

struct IDirect3DRMMiniwinDevice : virtual public IUnknown {
	virtual bool ConvertEventToRenderCoordinates(SDL_Event* event) = 0;
	virtual bool ConvertRenderToWindowCoordinates(Sint32 inX, Sint32 inY, Sint32& outX, Sint32& outY) = 0;
};

void Miniwin_SetupWindowCreateProperties(SDL_PropertiesID props);
