#include "d3drmrenderer.h"
#include "d3drmrenderer_citro3d.h"
#include "d3drmtexture_impl.h"
#include "ddraw_impl.h"
#include "meshutils.h"
#include "miniwin.h"
#include "vshader_shbin.h"

#include <algorithm>
#include <cstring>
#include <vector>

extern "C"
{
	extern char* fake_heap_start;
	extern char* fake_heap_end;
	extern u32 __ctru_heap;
	extern u32 __ctru_heap_size;
	extern u32 __ctru_linear_heap;
	extern u32 __ctru_linear_heap_size;

	void __system_allocateHeaps()
	{
		Handle reslimit = 0;
		if (R_FAILED(svcGetResourceLimit(&reslimit, CUR_PROCESS_HANDLE))) {
			svcBreak(USERBREAK_PANIC);
		}

		s64 maxCommit = 0;
		s64 currentCommit = 0;
		ResourceLimitType reslimitType = RESLIMIT_COMMIT;
		svcGetResourceLimitLimitValues(&maxCommit, reslimit, &reslimitType, 1);
		svcGetResourceLimitCurrentValues(&currentCommit, reslimit, &reslimitType, 1);
		svcCloseHandle(reslimit);

		const u32 minLinearHeapSize = 24 * 1024 * 1024;
		u32 remaining = (u32) (maxCommit - currentCommit) & ~0xFFF;
		if (remaining < minLinearHeapSize) {
			svcBreak(USERBREAK_PANIC);
		}

		__ctru_heap_size = std::min<u32>(remaining - minLinearHeapSize, OS_HEAP_AREA_END - OS_HEAP_AREA_BEGIN);
		__ctru_linear_heap_size = remaining - __ctru_heap_size;

		Result rc =
			svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0, __ctru_heap_size, MEMOP_ALLOC, MEMPERM_READWRITE);
		if (R_FAILED(rc)) {
			svcBreak(USERBREAK_PANIC);
		}

		rc =
			svcControlMemory(&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR, MEMPERM_READWRITE);
		if (R_FAILED(rc)) {
			svcBreak(USERBREAK_PANIC);
		}

		mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);

		fake_heap_start = (char*) __ctru_heap;
		fake_heap_end = fake_heap_start + __ctru_heap_size;
	}
}

static bool g_rendering = false;

// C3D_FrameEnd only queues the frame; the GPU keeps reading vertex buffers and
// textures asynchronously until C3D_FrameBegin drains the queue on the next
// frame. Anything released in between (mesh/texture destruction runs from game
// logic in exactly that window) must therefore be kept alive until the next
// frame begins, or the in-flight frame samples freed and possibly reused
// memory.
static std::vector<void*> g_pendingBufferFrees;
static std::vector<C3D_Tex> g_pendingTexDeletes;

static void FlushDeferredDestroys()
{
	for (void* vbo : g_pendingBufferFrees) {
		linearFree(vbo);
	}
	g_pendingBufferFrees.clear();
	for (C3D_Tex& tex : g_pendingTexDeletes) {
		C3D_TexDelete(&tex);
	}
	g_pendingTexDeletes.clear();
}

// While the home menu (or sleep mode) holds the GPU right, P3D/PPF completion
// interrupts are no longer delivered to the application, so any queued frame
// would never finish and C3D would block waiting for it. Track the right via
// APT hooks and stop touching the GPU while it is lost; on exit it is never
// reacquired, which would otherwise hang the console on "Closing software..."
static volatile bool g_gpuRightLost = false;
static aptHookCookie g_gpuRightHookCookie;

static void HandleAptHook(APT_HookType hookType, void* param)
{
	switch (hookType) {
	case APTHOOK_ONSUSPEND:
	case APTHOOK_ONSLEEP:
	case APTHOOK_ONEXIT:
		g_gpuRightLost = true;
		break;
	case APTHOOK_ONRESTORE:
	case APTHOOK_ONWAKEUP:
		g_gpuRightLost = false;
		break;
	default:
		break;
	}
}

static DVLB_s* vshader_dvlb;
static shaderProgram_s program;
static int uLoc_projection;
static int uLoc_modelView;
static int uLoc_meshColor;
static int uLoc_lightVec;
static int uLoc_lightClr;
static int uLoc_shininess;

static bool IsWideModeSupported()
{
	u8 model = CFG_MODEL_2DS;
	if (R_SUCCEEDED(cfguInit())) {
		CFGU_GetSystemModel(&model);
		cfguExit();
	}
	return model != CFG_MODEL_2DS;
}

Citro3DRenderer::Citro3DRenderer(DWORD width, DWORD height, DWORD msaaSamples)
{
	m_topScreen = SDL_GetBooleanProperty(SDL_GetGlobalProperties(), MINIWIN_PROP_N3DS_TOP_SCREEN_BOOLEAN, true) &&
				  IsWideModeSupported();
	m_width = m_topScreen ? GSP_SCREEN_HEIGHT_TOP : GSP_SCREEN_HEIGHT_BOTTOM;
	m_height = GSP_SCREEN_WIDTH;
	m_virtualWidth = width;
	m_virtualHeight = height;

	gfxScreen_t screen = m_topScreen ? GFX_TOP : GFX_BOTTOM;
	gfxSetWide(m_topScreen);
	gfxSetScreenFormat(screen, GSP_BGR8_OES);
	consoleInit(m_topScreen ? GFX_BOTTOM : GFX_TOP, nullptr);
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);

	int rows = m_height;
	int columns = m_width * PixelScaleX();
	GX_TRANSFER_SCALE scaling = GX_TRANSFER_SCALE_NO;
	if (msaaSamples > 1) {
		rows *= 2;
		if (m_topScreen) {
			scaling = GX_TRANSFER_SCALE_X;
		}
		else {
			columns *= 2;
			scaling = GX_TRANSFER_SCALE_XY;
		}
	}

	m_renderTarget = C3D_RenderTargetCreate(rows, columns, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(
		m_renderTarget,
		screen,
		GFX_LEFT,
		GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
			GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
			GX_TRANSFER_SCALING(scaling)
	);

	vshader_dvlb = DVLB_ParseFile((u32*) vshader_shbin, vshader_shbin_size);
	shaderProgramInit(&program);
	shaderProgramSetVsh(&program, &vshader_dvlb->DVLE[0]);
	C3D_BindProgram(&program);

	C3D_CullFace(GPU_CULL_FRONT_CCW);

	uLoc_projection = shaderInstanceGetUniformLocation(program.vertexShader, "projection");
	uLoc_modelView = shaderInstanceGetUniformLocation(program.vertexShader, "modelView");
	uLoc_meshColor = shaderInstanceGetUniformLocation(program.vertexShader, "meshColor");
	uLoc_lightVec = shaderInstanceGetUniformLocation(program.vertexShader, "lightVec");
	uLoc_lightClr = shaderInstanceGetUniformLocation(program.vertexShader, "lightClr");
	uLoc_shininess = shaderInstanceGetUniformLocation(program.vertexShader, "shininess");

	C3D_AttrInfo* attrInfo = C3D_GetAttrInfo();
	AttrInfo_Init(attrInfo);
	AttrInfo_AddLoader(attrInfo, 0, GPU_FLOAT, 3); // v0=position
	AttrInfo_AddLoader(attrInfo, 1, GPU_FLOAT, 3); // v2=normal
	AttrInfo_AddLoader(attrInfo, 2, GPU_FLOAT, 2); // v1=texcoord

	aptHook(&g_gpuRightHookCookie, HandleAptHook, nullptr);
}

Citro3DRenderer::~Citro3DRenderer()
{
	aptUnhook(&g_gpuRightHookCookie);
	shaderProgramFree(&program);
	DVLB_Free(vshader_dvlb);
	if (!g_gpuRightLost) {
		C3D_Fini();
	}
	FlushDeferredDestroys();
}

void Citro3DRenderer::PushLights(const SceneLight* lights, size_t count)
{
	m_lights.assign(lights, lights + count);
}

void Citro3DRenderer::SetProjection(const D3DRMMATRIX4D& projection, D3DVALUE front, D3DVALUE back)
{
	memcpy(&m_projection, projection, sizeof(D3DRMMATRIX4D));
}

void Citro3DRenderer::SetFrustumPlanes(const Plane* frustumPlanes)
{
}

struct Citro3DCacheDestroyContext {
	Citro3DRenderer* renderer;
	Uint32 id;
};

void Citro3DRenderer::AddTextureDestroyCallback(Uint32 id, IDirect3DRMTexture* texture)
{
	auto* ctx = new Citro3DCacheDestroyContext{this, id};
	texture->AddDestroyCallback(
		[](IDirect3DRMObject* obj, void* arg) {
			auto* ctx = static_cast<Citro3DCacheDestroyContext*>(arg);
			auto& entry = ctx->renderer->m_textures[ctx->id];
			if (entry.texture) {
				g_pendingTexDeletes.push_back(entry.c3dTex);
				entry.texture = nullptr;
			}
			delete ctx;
		},
		ctx
	);
}

static int NearestPowerOfTwoClamp(int val)
{
	static const int sizes[] = {8, 16, 32, 64, 128, 256, 512, 1024};
	for (int size : sizes) {
		if (val <= size) {
			return size;
		}
	}
	return 1024;
}

static void EncodeTextureRows(const u8* src, int srcPitch, u8* dst, int width, int height, int firstRow, int numRows)
{
	static const uint8_t mortonLUT[64] = {0,  1,  4,  5,  16, 17, 20, 21, 2,  3,  6,  7,  18, 19, 22, 23,
										  8,  9,  12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31,
										  32, 33, 36, 37, 48, 49, 52, 53, 34, 35, 38, 39, 50, 51, 54, 55,
										  40, 41, 44, 45, 56, 57, 60, 61, 42, 43, 46, 47, 58, 59, 62, 63};

	int tilesPerRow = width / 8;

	for (int row = 0; row < numRows; ++row) {
		int y = height - 1 - (firstRow + row);
		const u32* srcRow = (const u32*) (src + row * srcPitch);
		u32* dstTiles = (u32*) dst + (y / 8) * tilesPerRow * 64;
		const uint8_t* morton = &mortonLUT[(y % 8) * 8];

		for (int x = 0; x < width; ++x) {
			dstTiles[(x / 8) * 64 + morton[x % 8]] = srcRow[x];
		}
	}
}

static bool EncodeScaledSurface(
	SDL_Surface* original,
	float scaleX,
	float scaleY,
	int scaledW,
	int scaledH,
	u8* dst,
	int width,
	int height
)
{
	const int bandRows = 32;

	SDL_Surface* band = SDL_CreateSurface(width, bandRows, SDL_PIXELFORMAT_RGBA8888);
	if (!band) {
		return false;
	}

	memset(dst, 0, width * height * 4);

	bool unscaled = scaleX == 1.0f && scaleY == 1.0f;
	SDL_ScaleMode scaleMode = (scaleX >= 1.0f && scaleY >= 1.0f) ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR;
	int rows = std::min(scaledH, height);

	for (int y = 0; y < rows; y += bandRows) {
		int numRows = std::min(bandRows, rows - y);
		SDL_FillSurfaceRect(band, nullptr, 0);

		if (unscaled) {
			SDL_Rect srcRect = {0, y, original->w, numRows};
			SDL_BlitSurface(original, &srcRect, band, nullptr);
		}
		else {
			int srcY = y * original->h / scaledH;
			SDL_Rect srcRect = {0, srcY, original->w, (y + numRows) * original->h / scaledH - srcY};
			SDL_Rect dstRect = {0, 0, scaledW, numRows};
			SDL_BlitSurfaceScaled(original, &srcRect, band, &dstRect, scaleMode);
		}

		EncodeTextureRows((const u8*) band->pixels, band->pitch, dst, width, height, y, numRows);
	}

	SDL_DestroySurface(band);
	return true;
}

static bool ConvertAndUploadTexture(
	C3DTextureCacheEntry* entry,
	SDL_Surface* originalSurface,
	bool isUI,
	float scaleX,
	float scaleY
)
{
	C3D_Tex* tex = &entry->c3dTex;
	SDL_Surface* converted = nullptr;
	int scaledW, scaledH, width, height;

	if (isUI) {
		scaleX = std::min(scaleX, 1.0f);
		scaleY = std::min(scaleY, 1.0f);
		scaledW = static_cast<int>(originalSurface->w * scaleX);
		scaledH = static_cast<int>(originalSurface->h * scaleY);
		width = NearestPowerOfTwoClamp(scaledW);
		height = NearestPowerOfTwoClamp(scaledH);
	}
	else {
		converted = SDL_ConvertSurface(originalSurface, SDL_PIXELFORMAT_RGBA8888);
		if (!converted) {
			return false;
		}
		scaledW = width = converted->w;
		scaledH = height = converted->h;
	}

	entry->uScale = static_cast<float>(scaledW) / (originalSurface->w * width);
	entry->vScale = static_cast<float>(scaledH) / (originalSurface->h * height);

	// The PICA200 cannot address mipmap levels smaller than 8x8, and
	// C3D_TexGenerateMipmap leaves such levels untouched, so clamp the
	// mipmap chain to levels of at least 8x8
	int maxLevel = 0;
	if (!isUI) {
		while (maxLevel < 4 && (width >> (maxLevel + 1)) >= 8 && (height >> (maxLevel + 1)) >= 8) {
			maxLevel++;
		}
	}

	C3D_TexInitParams params = {};
	params.width = width;
	params.height = height;
	params.format = GPU_RGBA8;
	params.maxLevel = maxLevel;
	params.type = GPU_TEX_2D;
	if (!C3D_TexInitWithParams(tex, nullptr, params)) {
		SDL_DestroySurface(converted);
		return false;
	}

	if (isUI) {
		if (!EncodeScaledSurface(originalSurface, scaleX, scaleY, scaledW, scaledH, (u8*) tex->data, width, height)) {
			C3D_TexDelete(tex);
			return false;
		}

		C3D_TexSetFilter(tex, GPU_NEAREST, GPU_NEAREST);
		C3D_TexSetWrap(tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	}
	else {
		EncodeTextureRows((const u8*) converted->pixels, converted->pitch, (u8*) tex->data, width, height, 0, height);
		SDL_DestroySurface(converted);

		C3D_TexSetFilter(tex, GPU_LINEAR, GPU_LINEAR);
		C3D_TexSetWrap(tex, GPU_REPEAT, GPU_REPEAT);
		C3D_TexSetFilterMipmap(tex, GPU_LINEAR);
		C3D_TexSetLodBias(tex, -0.75f);
		C3D_TexGenerateMipmap(tex, GPU_TEXFACE_2D);
	}

	return true;
}

Uint32 Citro3DRenderer::GetTextureId(IDirect3DRMTexture* iTexture, bool isUI, float scaleX, float scaleY)
{
	auto texture = static_cast<Direct3DRMTextureImpl*>(iTexture);
	auto surface = static_cast<DirectDrawSurfaceImpl*>(texture->m_surface);
	SDL_Surface* originalSurface = surface->m_surface;

	float textureScaleX = scaleX * m_viewportTransform.scale * PixelScaleX();
	float textureScaleY = scaleY * m_viewportTransform.scale;

	for (Uint32 i = 0; i < m_textures.size(); ++i) {
		auto& tex = m_textures[i];
		if (tex.texture == texture) {
			if (tex.version != texture->m_version) {
				g_pendingTexDeletes.push_back(tex.c3dTex);
				if (!ConvertAndUploadTexture(&tex, originalSurface, isUI, textureScaleX, textureScaleY)) {
					return NO_TEXTURE_ID;
				}

				tex.version = texture->m_version;
			}
			return i;
		}
	}

	C3DTextureCacheEntry entry;
	entry.texture = texture;
	entry.version = texture->m_version;

	if (!ConvertAndUploadTexture(&entry, originalSurface, isUI, textureScaleX, textureScaleY)) {
		return NO_TEXTURE_ID;
	}

	for (Uint32 i = 0; i < m_textures.size(); ++i) {
		if (!m_textures[i].texture) {
			m_textures[i] = std::move(entry);
			AddTextureDestroyCallback(i, texture);
			return i;
		}
	}

	m_textures.push_back(std::move(entry));
	AddTextureDestroyCallback((Uint32) (m_textures.size() - 1), texture);
	return (Uint32) (m_textures.size() - 1);
}

C3DMeshCacheEntry C3DUploadMesh(const MeshGroup& meshGroup)
{
	C3DMeshCacheEntry cache{&meshGroup, meshGroup.version};

	std::vector<D3DRMVERTEX> vertexBuffer;
	std::vector<uint16_t> indexBuffer;

	if (meshGroup.quality == D3DRMRENDER_FLAT || meshGroup.quality == D3DRMRENDER_UNLITFLAT) {
		FlattenSurfaces(
			meshGroup.vertices.data(),
			meshGroup.vertices.size(),
			meshGroup.indices.data(),
			meshGroup.indices.size(),
			meshGroup.texture != nullptr,
			vertexBuffer,
			indexBuffer
		);
	}
	else {
		vertexBuffer.assign(meshGroup.vertices.begin(), meshGroup.vertices.end());
		indexBuffer.assign(meshGroup.indices.begin(), meshGroup.indices.end());
	}

	// Flatten vertices as IBO is buggy on 3DS hardware
	std::vector<D3DRMVERTEX> vertexUploadBuffer;
	vertexUploadBuffer.reserve(indexBuffer.size());

	for (size_t i = 0; i < indexBuffer.size(); ++i) {
		vertexUploadBuffer.emplace_back(vertexBuffer[indexBuffer[i]]);
	}

	size_t vertexBufferSize = vertexUploadBuffer.size() * sizeof(D3DRMVERTEX);
	cache.vbo = vertexBufferSize ? linearAlloc(vertexBufferSize) : nullptr;
	if (!cache.vbo) {
		cache.vertexCount = 0;
		return cache;
	}

	memcpy(cache.vbo, vertexUploadBuffer.data(), vertexBufferSize);
	cache.vertexCount = vertexUploadBuffer.size();

	return cache;
}

void Citro3DRenderer::AddMeshDestroyCallback(Uint32 id, IDirect3DRMMesh* mesh)
{
	auto* ctx = new Citro3DCacheDestroyContext{this, id};
	mesh->AddDestroyCallback(
		[](IDirect3DRMObject* obj, void* arg) {
			auto* ctx = static_cast<Citro3DCacheDestroyContext*>(arg);
			auto& cacheEntry = ctx->renderer->m_meshs[ctx->id];
			if (cacheEntry.meshGroup) {
				cacheEntry.meshGroup = nullptr;
				g_pendingBufferFrees.push_back(cacheEntry.vbo);
				cacheEntry.vbo = nullptr;
				cacheEntry.vertexCount = 0;
			}
			delete ctx;
		},
		ctx
	);
}

Uint32 Citro3DRenderer::GetMeshId(IDirect3DRMMesh* mesh, const MeshGroup* meshGroup)
{
	for (Uint32 i = 0; i < m_meshs.size(); ++i) {
		auto& cache = m_meshs[i];
		if (cache.meshGroup == meshGroup) {
			if (cache.version != meshGroup->version || !cache.vbo) {
				if (cache.vbo) {
					g_pendingBufferFrees.push_back(cache.vbo);
				}
				cache = std::move(C3DUploadMesh(*meshGroup));
			}
			return i;
		}
	}

	auto newCache = C3DUploadMesh(*meshGroup);

	for (Uint32 i = 0; i < m_meshs.size(); ++i) {
		auto& cache = m_meshs[i];
		if (!cache.meshGroup) {
			cache = std::move(newCache);
			AddMeshDestroyCallback(i, mesh);
			return i;
		}
	}

	m_meshs.push_back(std::move(newCache));
	AddMeshDestroyCallback((Uint32) (m_meshs.size() - 1), mesh);
	return (Uint32) (m_meshs.size() - 1);
}

void Citro3DRenderer::StartFrame()
{
	if (g_rendering || g_gpuRightLost) {
		return;
	}
	C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
	FlushDeferredDestroys();
	C3D_FrameDrawOn(m_renderTarget);
	g_rendering = true;
}

void ConvertPerspective(const D3DRMMATRIX4D in, C3D_Mtx* out)
{
	float f_h = in[0][0];
	float f_v = in[1][1];

	float aspect = f_v / f_h;
	float fovY = 2.0f * atanf(1.0f / f_v);

	float nearZ = -in[3][2] / in[2][2];
	float farZ = nearZ * in[2][2] / (in[2][2] - 1.0f);

	Mtx_PerspTilt(out, fovY, aspect, nearZ, farZ, true);
}

HRESULT Citro3DRenderer::BeginFrame()
{
	if (g_gpuRightLost) {
		return S_OK;
	}
	StartFrame();
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);

	C3D_Mtx projection;
	ConvertPerspective(m_projection, &projection);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, &projection);

	for (const auto& light : m_lights) {
		FColor lightColor = light.color;
		if (light.positional == 0.0f && light.directional == 0.0f) {
			// Ambient light
			C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightClr + 2, lightColor.r, lightColor.g, lightColor.b, 1.0f);
		}
		else if (light.directional == 1.0f) {
			C3D_FVUnifSet(
				GPU_VERTEX_SHADER,
				uLoc_lightVec + 1,
				-light.direction.x,
				-light.direction.y,
				-light.direction.z,
				0.0f
			);
			C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightClr + 1, lightColor.r, lightColor.g, lightColor.b, 0.0f);
		}
		else if (light.positional == 1.0f) {
			C3D_FVUnifSet(
				GPU_VERTEX_SHADER,
				uLoc_lightVec + 0,
				light.position.x,
				light.position.y,
				light.position.z,
				0.0f
			);
			C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightClr + 0, lightColor.r, lightColor.g, lightColor.b, 0.0f);
		}
	}

	return S_OK;
}

void Citro3DRenderer::EnableTransparency()
{
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
}

void ConvertMatrix(const D3DRMMATRIX4D in, C3D_Mtx* out)
{
	for (int i = 0; i < 4; i++) {
		out->r[i].x = in[0][i];
		out->r[i].y = in[1][i];
		out->r[i].z = in[2][i];
		out->r[i].w = in[3][i];
	}
}

void SetMaterialAppearance(
	const FColor& color,
	float shininess,
	int uLoc_meshColor,
	int uLoc_shininess,
	C3D_Tex* textures
)
{
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_meshColor, color.r, color.g, color.b, color.a);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_shininess, shininess, 0.0f, 0.0f, 0.0f);

	C3D_TexEnv* env = C3D_GetTexEnv(0);
	C3D_TexEnvInit(env);

	if (textures) {
		C3D_TexBind(0, textures);
		C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
	}
	else {
		C3D_TexBind(0, nullptr);
		C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
	}
}

void Citro3DRenderer::SubmitDraw(
	DWORD meshId,
	const D3DRMMATRIX4D& modelViewMatrix,
	const D3DRMMATRIX4D& worldMatrix,
	const D3DRMMATRIX4D& viewMatrix,
	const Matrix3x3& normalMatrix,
	const Appearance& appearance
)
{
	if (g_gpuRightLost) {
		return;
	}
	C3D_Mtx modelView;
	ConvertMatrix(modelViewMatrix, &modelView);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_modelView, &modelView);

	auto& mesh = m_meshs[meshId];
	if (!mesh.vbo) {
		return;
	}

	C3D_BufInfo* bufInfo = C3D_GetBufInfo();
	BufInfo_Init(bufInfo);
	BufInfo_Add(bufInfo, mesh.vbo, sizeof(D3DRMVERTEX), 3, 0x210);

	SetMaterialAppearance(
		{appearance.color.r / 255.0f,
		 appearance.color.g / 255.0f,
		 appearance.color.b / 255.0f,
		 appearance.color.a / 255.0f},
		appearance.shininess,
		uLoc_meshColor,
		uLoc_shininess,
		appearance.textureId != NO_TEXTURE_ID ? &m_textures[appearance.textureId].c3dTex : nullptr
	);

	C3D_DrawArrays(GPU_TRIANGLES, 0, mesh.vertexCount);
}

HRESULT Citro3DRenderer::FinalizeFrame()
{
	return S_OK;
}

void Citro3DRenderer::Resize(int width, int height, const ViewportTransform& viewportTransform)
{
	m_width = width;
	m_height = height;
	m_viewportTransform = viewportTransform;
}

void Citro3DRenderer::Clear(float r, float g, float b)
{
	if (g_gpuRightLost) {
		return;
	}
	StartFrame();
	u32 color =
		(static_cast<u32>(r * 255) << 24) | (static_cast<u32>(g * 255) << 16) | (static_cast<u32>(b * 255) << 8) | 255;
	C3D_RenderTargetClear(m_renderTarget, C3D_CLEAR_ALL, color, 0);
}

void Citro3DRenderer::Flip()
{
	if (g_gpuRightLost) {
		g_rendering = false;
		return;
	}
	C3D_FrameEnd(0);
	gfxFlushBuffers();
	gspWaitForVBlank();
	g_rendering = false;
}

void Citro3DRenderer::Draw2DImage(Uint32 textureId, const SDL_Rect& srcRect, const SDL_Rect& dstRect, FColor color)
{
	if (g_gpuRightLost) {
		return;
	}
	C3D_AlphaBlend(
		GPU_BLEND_ADD,
		GPU_BLEND_ADD,
		GPU_SRC_ALPHA,
		GPU_ONE_MINUS_SRC_ALPHA,
		GPU_SRC_ALPHA,
		GPU_ONE_MINUS_SRC_ALPHA
	);
	StartFrame();
	C3D_DepthTest(false, GPU_GREATER, GPU_WRITE_COLOR);

	float left = -m_viewportTransform.offsetX / m_viewportTransform.scale;
	float right = (m_width - m_viewportTransform.offsetX) / m_viewportTransform.scale;
	float top = -m_viewportTransform.offsetY / m_viewportTransform.scale;
	float bottom = (m_height - m_viewportTransform.offsetY) / m_viewportTransform.scale;

	C3D_Mtx projection, modelView;
	Mtx_OrthoTilt(&projection, left, right, bottom, top, 0.0f, 1.0f, true);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, &projection);
	Mtx_Identity(&modelView);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_modelView, &modelView);

	// Set light directions
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightVec + 0, 0.0f, 0.0f, 0.0f, 0.0f);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightVec + 1, 0.0f, 0.0f, 0.0f, 0.0f);

	// Set light colors
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightClr + 0, 0.0f, 0.0f, 0.0f, 0.0f);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightClr + 1, 0.0f, 0.0f, 0.0f, 0.0f);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_lightClr + 2, 1.0f, 1.0f, 1.0f, 1.0f); // Ambient

	C3DTextureCacheEntry* texture = (textureId != NO_TEXTURE_ID) ? &m_textures[textureId] : nullptr;

	SetMaterialAppearance(color, 0.0f, uLoc_meshColor, uLoc_shininess, texture ? &texture->c3dTex : nullptr);

	float x1 = static_cast<float>(dstRect.x);
	float y1 = static_cast<float>(dstRect.y);
	float x2 = x1 + static_cast<float>(dstRect.w);
	float y2 = y1 + static_cast<float>(dstRect.h);

	float u0 = 0.0f;
	float u1 = 0.0f;
	float v0 = 0.0f;
	float v1 = 0.0f;

	if (texture) {
		u0 = srcRect.x * texture->uScale;
		u1 = (srcRect.x + srcRect.w) * texture->uScale;
		v0 = srcRect.y * texture->vScale;
		v1 = (srcRect.y + srcRect.h) * texture->vScale;
	}

	C3D_ImmDrawBegin(GPU_TRIANGLES);

	// Triangle 1
	C3D_ImmSendAttrib(x1, y1, 0.5f, 0.0f);
	C3D_ImmSendAttrib(0.0f, 0.0f, 1.0f, 0.0f);
	C3D_ImmSendAttrib(u0, v0, 0.0f, 0.0f);

	C3D_ImmSendAttrib(x2, y1, 0.5f, 0.0f);
	C3D_ImmSendAttrib(0.0f, 0.0f, 1.0f, 0.0f);
	C3D_ImmSendAttrib(u1, v0, 0.0f, 0.0f);

	C3D_ImmSendAttrib(x2, y2, 0.5f, 0.0f);
	C3D_ImmSendAttrib(0.0f, 0.0f, 1.0f, 0.0f);
	C3D_ImmSendAttrib(u1, v1, 0.0f, 0.0f);

	// Triangle 2
	C3D_ImmSendAttrib(x2, y2, 0.5f, 0.0f);
	C3D_ImmSendAttrib(0.0f, 0.0f, 1.0f, 0.0f);
	C3D_ImmSendAttrib(u1, v1, 0.0f, 0.0f);

	C3D_ImmSendAttrib(x1, y2, 0.5f, 0.0f);
	C3D_ImmSendAttrib(0.0f, 0.0f, 1.0f, 0.0f);
	C3D_ImmSendAttrib(u0, v1, 0.0f, 0.0f);

	C3D_ImmSendAttrib(x1, y1, 0.5f, 0.0f);
	C3D_ImmSendAttrib(0.0f, 0.0f, 1.0f, 0.0f);
	C3D_ImmSendAttrib(u0, v0, 0.0f, 0.0f);

	C3D_ImmDrawEnd();
}

void Citro3DRenderer::SetDither(bool dither)
{
}

void Citro3DRenderer::Download(SDL_Surface* target, const SDL_Rect& rect)
{
	u16 width, height;
	u8* fb = gfxGetFramebuffer(m_topScreen ? GFX_TOP : GFX_BOTTOM, GFX_LEFT, &width, &height);
	if (!fb) {
		SDL_Log("Failed to get framebuffer");
		return;
	}

	SDL_Surface* srcSurface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_BGR24, fb, width * 3);
	if (!srcSurface) {
		SDL_Log("SDL_CreateSurfaceFrom failed: %s", SDL_GetError());
		return;
	}

	SDL_Surface* convertedSurface = SDL_ConvertSurface(srcSurface, target->format);
	SDL_DestroySurface(srcSurface);
	if (!convertedSurface) {
		SDL_Log("SDL_ConvertSurface failed: %s", SDL_GetError());
		return;
	}

	int rotatedWidth = height;
	int rotatedHeight = width;
	SDL_Surface* rotatedSurface = SDL_CreateSurface(rotatedWidth, rotatedHeight, target->format);
	if (!rotatedSurface) {
		SDL_Log("SDL_CreateSurface failed: %s", SDL_GetError());
		SDL_DestroySurface(convertedSurface);
		return;
	}

	Uint32* srcPixels = (Uint32*) convertedSurface->pixels;
	Uint32* dstPixels = (Uint32*) rotatedSurface->pixels;
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			Uint32 pixel = srcPixels[y * width + x];
			int newX = y;
			int newY = width - 1 - x;
			dstPixels[newY * rotatedWidth + newX] = pixel;
		}
	}

	SDL_DestroySurface(convertedSurface);

	SDL_Rect srcRect = ToWindowRect(rect);
	srcRect.x *= PixelScaleX();
	srcRect.w *= PixelScaleX();
	SDL_Rect dstRect = {0, 0, target->w, target->h};
	SDL_BlitSurfaceScaled(rotatedSurface, &srcRect, target, &dstRect, SDL_SCALEMODE_NEAREST);

	SDL_DestroySurface(rotatedSurface);
}
