#include "d3drmrenderer.h"
#include "ddraw_impl.h"
#ifdef USE_OPENGL1
#include "d3drmrenderer_opengl1.h"
#endif
#ifdef USE_OPENGLES2
#include "d3drmrenderer_opengles2.h"
#endif
#ifdef USE_OPENGLES3
#include "d3drmrenderer_opengles3.h"
#endif
#ifdef USE_CITRO3D
#include "d3drmrenderer_citro3d.h"
#endif
#ifdef USE_DIRECTX9
#include "d3drmrenderer_directx9.h"
#endif
#ifdef USE_SDL_GPU
#include "d3drmrenderer_sdl3gpu.h"
#endif
#ifdef USE_SOFTWARE_RENDER
#include "d3drmrenderer_software.h"
#endif
#ifdef USE_PALETTE_SW_RENDER
#include "d3drmrenderer_palettesw.h"
#endif
#ifdef USE_GXM
#include "d3drmrenderer_gxm.h"
#endif
#ifdef USE_GLIDE
#include "d3drmrenderer_glide.h"
#endif

Direct3DRMRenderer::~Direct3DRMRenderer()
{
	for (DestroyCallbackContext* ctx : m_destroyCallbacks) {
		ctx->object->DeleteDestroyCallback(OnObjectDestroyed, ctx);
		delete ctx;
	}
}

void Direct3DRMRenderer::RegisterDestroyCallback(IDirect3DRMObject* object, Uint32 id, DestroyCallback callback)
{
	auto* ctx = new DestroyCallbackContext{this, object, id, callback};
	m_destroyCallbacks.insert(ctx);
	object->AddDestroyCallback(OnObjectDestroyed, ctx);
}

void Direct3DRMRenderer::OnObjectDestroyed(IDirect3DRMObject* object, void* arg)
{
	auto* ctx = static_cast<DestroyCallbackContext*>(arg);
	ctx->renderer->m_destroyCallbacks.erase(ctx);
	ctx->callback(ctx->renderer, ctx->id);
	delete ctx;
}

SDL_Rect Direct3DRMRenderer::GetFrameRect() const
{
	const float epsilon = 0.01f;
	float scale = m_viewportTransform.scale;
	int left = -static_cast<int>(SDL_ceilf(m_viewportTransform.offsetX / scale - epsilon));
	int top = -static_cast<int>(SDL_ceilf(m_viewportTransform.offsetY / scale - epsilon));
	int right = static_cast<int>(SDL_ceilf((m_width - m_viewportTransform.offsetX) / scale - epsilon));
	int bottom = static_cast<int>(SDL_ceilf((m_height - m_viewportTransform.offsetY) / scale - epsilon));
	return {left, top, right - left, bottom - top};
}

SDL_Rect Direct3DRMRenderer::ToWindowRect(const SDL_Rect& rect) const
{
	int x0 = static_cast<int>(m_viewportTransform.offsetX + rect.x * m_viewportTransform.scale);
	int y0 = static_cast<int>(m_viewportTransform.offsetY + rect.y * m_viewportTransform.scale);
	int x1 = x0 + static_cast<int>(rect.w * m_viewportTransform.scale);
	int y1 = y0 + static_cast<int>(rect.h * m_viewportTransform.scale);
	x0 = SDL_clamp(x0, 0, m_width);
	y0 = SDL_clamp(y0, 0, m_height);
	x1 = SDL_clamp(x1, x0, m_width);
	y1 = SDL_clamp(y1, y0, m_height);
	return {x0, y0, x1 - x0, y1 - y0};
}

void Miniwin_SetupWindowCreateProperties(SDL_PropertiesID props)
{
#if (defined(USE_OPENGL1) || defined(USE_OPENGLES2) || defined(USE_OPENGLES3)) && !defined(__3DS__) &&                 \
	!defined(WINDOWS_STORE) && !defined(__vita__) && !defined(__DJGPP__)
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN, true);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
#endif
}

Direct3DRMRenderer* CreateDirect3DRMRenderer(
	const IDirect3DMiniwin* d3d,
	const DDSURFACEDESC& DDSDesc,
	const GUID* guid
)
{
#ifdef USE_SDL_GPU
	if (SDL_memcmp(guid, &SDL3_GPU_GUID, sizeof(GUID)) == 0) {
		return Direct3DRMSDL3GPURenderer::Create(DDSDesc.dwWidth, DDSDesc.dwHeight);
	}
#endif
#ifdef USE_SOFTWARE_RENDER
	if (SDL_memcmp(guid, &SOFTWARE_GUID, sizeof(GUID)) == 0) {
		return Direct3DRMSoftwareRenderer::Create(DDSDesc.dwWidth, DDSDesc.dwHeight, d3d->GetLightingModel());
	}
#endif
#ifdef USE_OPENGLES3
	if (SDL_memcmp(guid, &OpenGLES3_GUID, sizeof(GUID)) == 0) {
		return OpenGLES3Renderer::Create(
			DDSDesc.dwWidth,
			DDSDesc.dwHeight,
			d3d->GetMSAASamples(),
			d3d->GetAnisotropic(),
			d3d->GetLightingModel(),
			d3d->GetRenderStyle()
		);
	}
#endif
#ifdef USE_OPENGLES2
	if (SDL_memcmp(guid, &OpenGLES2_GUID, sizeof(GUID)) == 0) {
		return OpenGLES2Renderer::Create(
			DDSDesc.dwWidth,
			DDSDesc.dwHeight,
			d3d->GetAnisotropic(),
			d3d->GetLightingModel(),
			d3d->GetRenderStyle()
		);
	}
#endif
#ifdef USE_OPENGL1
	if (SDL_memcmp(guid, &OpenGL1_GUID, sizeof(GUID)) == 0) {
		return OpenGL1Renderer::Create(DDSDesc.dwWidth, DDSDesc.dwHeight, d3d->GetMSAASamples());
	}
#endif
#ifdef USE_CITRO3D
	if (SDL_memcmp(guid, &Citro3D_GUID, sizeof(GUID)) == 0) {
		return new Citro3DRenderer(DDSDesc.dwWidth, DDSDesc.dwHeight, d3d->GetMSAASamples());
	}
#endif
#ifdef USE_DIRECTX9
	if (SDL_memcmp(guid, &DirectX9_GUID, sizeof(GUID)) == 0) {
		return DirectX9Renderer::Create(DDSDesc.dwWidth, DDSDesc.dwHeight);
	}
#endif
#ifdef USE_GXM
	if (SDL_memcmp(guid, &GXM_GUID, sizeof(GUID)) == 0) {
		return GXMRenderer::Create(DDSDesc.dwWidth, DDSDesc.dwHeight, d3d->GetMSAASamples());
	}
#endif
#ifdef USE_GLIDE
	if (SDL_memcmp(guid, &GLIDE_GUID, sizeof(GUID)) == 0) {
		return new Direct3DRMGlideRenderer(DDSDesc.dwWidth, DDSDesc.dwHeight);
	}
#endif
#ifdef USE_PALETTE_SW_RENDER
	if (SDL_memcmp(guid, &PALETTE_SW_GUID, sizeof(GUID)) == 0) {
		return new Direct3DRMPaletteSWRenderer(DDSDesc.dwWidth, DDSDesc.dwHeight);
	}
#endif
	return nullptr;
}

void Direct3DRMRenderer_EnumDevices(const IDirect3DMiniwin* d3d, LPD3DENUMDEVICESCALLBACK cb, void* ctx)
{
#ifdef USE_SDL_GPU
	Direct3DRMSDL3GPU_EnumDevice(cb, ctx);
#endif
#if defined(SDL_PLATFORM_WINDOWS) && (defined(USE_OPENGLES3) || defined(USE_OPENGLES2) || defined(USE_OPENGL1))
	SDL_Window* window = DDWindow;
	SDL_Window* probeWindow = nullptr;
	if (window) {
		probeWindow = SDL_CreateWindow("", 640, 480, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
		if (probeWindow) {
			DDWindow = probeWindow;
		}
	}
#endif
#ifdef USE_OPENGLES3
	OpenGLES3Renderer_EnumDevice(d3d, cb, ctx);
#endif
#ifdef USE_OPENGLES2
	OpenGLES2Renderer_EnumDevice(d3d, cb, ctx);
#endif
#ifdef USE_OPENGL1
	OpenGL1Renderer_EnumDevice(d3d, cb, ctx);
#endif
#if defined(SDL_PLATFORM_WINDOWS) && (defined(USE_OPENGLES3) || defined(USE_OPENGLES2) || defined(USE_OPENGL1))
	if (probeWindow) {
		DDWindow = window;
		SDL_DestroyWindow(probeWindow);
	}
#endif
#ifdef USE_CITRO3D
	Citro3DRenderer_EnumDevice(cb, ctx);
#endif
#ifdef USE_DIRECTX9
	DirectX9Renderer_EnumDevice(cb, ctx);
#endif
#ifdef USE_PALETTE_SW_RENDER
	Direct3DRMPaletteSW_EnumDevice(cb, ctx);
#endif
#ifdef USE_SOFTWARE_RENDER
	Direct3DRMSoftware_EnumDevice(cb, ctx);
#endif
#ifdef USE_GLIDE
	Direct3DRMGlide_EnumDevice(cb, ctx);
#endif
#ifdef USE_GXM
	GXMRenderer_EnumDevice(cb, ctx);
#endif
}
