#include "isleapp.h"

#include "realtime/matrix4d.inl.h"
#include "realtime/vectorlength.inl.h"
#include "realtime/orientableroi.h"

#include "legoanimationmanager.h"
#include "3dmanager/lego3dmanager.h"
#include "decomp.h"
#include "legobuildingmanager.h"
#include "legogamestate.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legomodelpresenter.h"
#include "legopartpresenter.h"
#include "legoutils.h"
#include "legovideomanager.h"
#include "legoworldpresenter.h"
#include "misc.h"
#include "mxbackgroundaudiomanager.h"
#include "mxdirectx/mxdirect3d.h"
#include "mxdsaction.h"
#include "mxmisc.h"
#include "mxomnicreateflags.h"
#include "mxomnicreateparam.h"
#include "mxstreamer.h"
#include "mxticklemanager.h"
#include "mxtimer.h"
#include "mxtransitionmanager.h"
#include "mxvariabletable.h"
#include "res/resource.h"
#include "roi/legoroi.h"
#include "viewmanager/viewmanager.h"

#include "platform/platform.h"
#include "res/arrow_bmp.h"
#include "res/busy_bmp.h"
#include "res/isle_bmp.h"
#include "res/no_bmp.h"

#include <extensions/kiosk.h>
#include <extensions/multiplayer.h>
#include <miniwin/miniwindevice.h>
#include <time.h>

DECOMP_SIZE_ASSERT(IsleApp, 0x8c)

enum {
	c_defaultWidth = 640,
	c_defaultHeight = 480,
	c_defaultDepth = 16,
	c_frameDelta = 10,
	c_startupDelay = 200,
	c_registryBufferSize = 256,
	c_configBufferSize = 1024,
	c_mediaPathBufferSize = 256,
	c_videoTickleInterval = 10,
	c_directSoundRetries = 20,
	c_directSoundRetryDelay = 500,
	c_millisecondsPerSecond = 1000,
	c_defaultPartsThreshold = 100,
	c_bitDepth8 = 8,
	c_bitDepth16 = 16
};

// GLOBAL: ISLE 0x410030
IsleApp* g_isle = NULL;

// GLOBAL: ISLE 0x410034
unsigned char g_mousedown = 0;

// GLOBAL: ISLE 0x410038
unsigned char g_mousemoved = 0;

// GLOBAL: ISLE 0x41003c
BOOL g_closed = FALSE;

// GLOBAL: ISLE 0x410040
RECT g_windowRect = {0, 0, c_defaultWidth, c_defaultHeight};

// GLOBAL: ISLE 0x410050
BOOL g_rmDisabled = FALSE;

// GLOBAL: ISLE 0x410054
BOOL g_waitingForTargetDepth = TRUE;

// GLOBAL: ISLE 0x410058
int g_targetWidth = c_defaultWidth;

// GLOBAL: ISLE 0x41005c
int g_targetHeight = c_defaultHeight;

// GLOBAL: ISLE 0x410060
int g_targetDepth = c_defaultDepth;

// GLOBAL: ISLE 0x410064
BOOL g_reqEnableRMDevice = FALSE;

// STRING: ISLE 0x4101c4
#define WNDCLASS_NAME "Lego Island MainNoM App"

// STRING: ISLE 0x4101dc
#define WINDOW_TITLE "LEGO®"

SDL_Window* window;

// FUNCTION: ISLE 0x401000
IsleApp::IsleApp()
{
	m_hdPath = NULL;
	m_cdPath = NULL;
	m_deviceId = NULL;
	m_savePath = NULL;
	m_fullScreen = TRUE;
	m_flipSurfaces = FALSE;
	m_backBuffersInVram = TRUE;
	m_using8bit = FALSE;
	m_using16bit = TRUE;
	m_hasLightSupport = FALSE;
	m_drawCursor = FALSE;
	m_use3dSound = TRUE;
	m_useMusic = TRUE;
	m_useJoystick = FALSE;
	m_joystickIndex = 0;
	m_wideViewAngle = TRUE;
	m_islandQuality = 2;
	m_islandTexture = 1;
	m_gameStarted = FALSE;
	m_frameDelta = c_frameDelta;
	m_windowActive = TRUE;

#ifdef COMPAT_MODE
	{
		MxRect32 r(0, 0, 639, 479);
		MxVideoParamFlags flags;
		m_videoParam = MxVideoParam(r, NULL, 1, flags);
	}
#else
	m_videoParam = MxVideoParam(MxRect32(0, 0, 639, 479), NULL, 1, MxVideoParamFlags());
#endif
	m_videoParam.Flags().Set16Bit(MxDirectDraw::GetPrimaryBitDepth() == 16);

	m_windowHandle = NULL;
	m_cursorArrow = NULL;
	m_cursorBusy = NULL;
	m_cursorNo = NULL;
	m_cursorCurrent = NULL;

	LegoOmni::CreateInstance();

	IslePlatform::Defaults defaults = {m_drawCursor, m_islandQuality, RealtimeView::GetUserMaxLOD(), 640, 480};
	Platform()->SetDefaults(defaults);
	m_drawCursor = defaults.m_drawCursor;
	m_islandQuality = defaults.m_islandQuality;
	m_maxLod = defaults.m_maxLod;
	m_maxAllowedExtras = m_islandQuality <= 1 ? 10 : 20;
	m_exclusiveXRes = m_xRes = defaults.m_xRes;
	m_exclusiveYRes = m_yRes = defaults.m_yRes;
}

// FUNCTION: ISLE 0x4011a0
IsleApp::~IsleApp()
{
	if (LegoOmni::GetInstance()) {
		Close();
		MxOmni::DestroyInstance();
	}

	SDL_free(m_hdPath);
	SDL_free(m_cdPath);
	SDL_free(m_deviceId);
	SDL_free(m_savePath);
	SDL_free(m_mediaPath);
}

// FUNCTION: ISLE 0x401260
void IsleApp::Close()
{
	MxDSAction ds;
	ds.SetInstance(-2);

	if (Lego()) {
		GameState()->Save(0);
		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_SPACE);
		}

		VideoManager()->Get3DManager()->GetLego3DView()->GetViewManager()->RemoveAll(NULL);

		Lego()->RemoveWorld(ds.GetAtomId(), ds.GetObjectId());
		Lego()->DeleteObject(ds);
		TransitionManager()->SetWaitIndicator(NULL);
		Lego()->Resume();

		if (BackgroundAudioManager()) {
			BackgroundAudioManager()->Stop();
		}

		while (Streamer()->Close(NULL) == SUCCESS) {
		}

		while (Lego() && !Lego()->DoesEntityExist(ds)) {
			Timer()->GetRealTime();
			TickleManager()->Tickle();
		}
	}
}

// FUNCTION: ISLE 0x4013b0
BOOL IsleApp::SetupLegoOmni()
{
	BOOL result = FALSE;

#ifdef COMPAT_MODE
	BOOL failure;
	{
		MxOmniCreateParam param(m_mediaPath, (struct HWND__*) m_windowHandle, m_videoParam, MxOmniCreateFlags());
		failure = Lego()->Create(param) == FAILURE;
	}
#else
	BOOL failure =
		Lego()->Create(
			MxOmniCreateParam(m_mediaPath, (struct HWND__*) m_windowHandle, m_videoParam, MxOmniCreateFlags())
		) == FAILURE;
#endif

	if (!failure) {
		VariableTable()->SetVariable("ACTOR_01", "");
		TickleManager()->SetClientTickleInterval(VideoManager(), c_videoTickleInterval);
		result = TRUE;
	}

	return result;
}

// FUNCTION: ISLE 0x401560
void IsleApp::SetupVideoFlags(
	BOOL fullScreen,
	BOOL flipSurfaces,
	BOOL backBuffers,
	BOOL using8bit,
	BOOL using16bit,
	BOOL hasLightSupport,
	BOOL param_7,
	BOOL wideViewAngle,
	char* deviceId
)
{
	m_videoParam.Flags().SetFullScreen(fullScreen);
	m_videoParam.Flags().SetFlipSurfaces(flipSurfaces);
	m_videoParam.Flags().SetBackBuffers(!backBuffers);
	m_videoParam.Flags().SetLacksLightSupport(!hasLightSupport);
	m_videoParam.Flags().SetF1bit7(param_7);
	m_videoParam.Flags().SetWideViewAngle(wideViewAngle);
	m_videoParam.Flags().SetEnabled(TRUE);
	m_videoParam.SetDeviceName(deviceId);
	if (using8bit) {
		m_videoParam.Flags().Set16Bit(0);
	}
	if (using16bit) {
		m_videoParam.Flags().Set16Bit(1);
	}
}

// FUNCTION: ISLE 0x4023e0
MxResult IsleApp::SetupWindow()
{
	if (!LoadConfig()) {
		return FAILURE;
	}

#if defined(MINIWIN)
	// Miniwin takes its windowed virtual resolution from the initial window size.
	const int windowWidth = m_fullScreen ? m_xRes : m_videoParam.GetRect().GetWidth();
	const int windowHeight = m_fullScreen ? m_yRes : m_videoParam.GetRect().GetHeight();
#else
	// DX5: fullscreen uses exclusive resolution for display mode switching.
	const int windowWidth = m_fullScreen ? m_exclusiveXRes : m_xRes;
	const int windowHeight = m_fullScreen ? m_exclusiveYRes : m_yRes;
#endif

#if !defined(MINIWIN) || defined(__DJGPP__)
	g_targetWidth = windowWidth;
	g_targetHeight = windowHeight;
#endif

	SetupVideoFlags(
		m_fullScreen,
		m_flipSurfaces,
		m_backBuffersInVram,
		m_using8bit,
		m_using16bit,
		m_hasLightSupport,
		FALSE,
		m_wideViewAngle,
		m_deviceId
	);

	MxOmni::SetSound3D(m_use3dSound);

	srand(time(NULL));

#ifdef SDL_HINT_MOUSE_DPI_SCALE_CURSORS
	if (!m_systemCursors) {
		SDL_SetHint(SDL_HINT_MOUSE_DPI_SCALE_CURSORS, "1");
	}
#endif
	m_cursorCurrent = m_cursorArrow = CreateGameCursor(&arrow_cursor, 1, 1, SDL_SYSTEM_CURSOR_DEFAULT, 1.0f);
	m_cursorBusy = CreateGameCursor(&busy_cursor, 16, 16, SDL_SYSTEM_CURSOR_WAIT, 1.0f);
	m_cursorNo = CreateGameCursor(&no_cursor, 16, 16, SDL_SYSTEM_CURSOR_NOT_ALLOWED, 1.0f);
	SDL_SetCursor(m_cursorCurrent);
	m_cursorCurrentBitmap = m_cursorArrowBitmap = &arrow_cursor;
	m_cursorBusyBitmap = &busy_cursor;
	m_cursorNoBitmap = &no_cursor;

	const bool resizeWindow = !m_fullScreen && (m_xRes != windowWidth || m_yRes != windowHeight);
	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, windowWidth);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, windowHeight);
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, resizeWindow);
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, m_fullScreen);
	SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, WINDOW_TITLE);
	Platform()->SetWindowProperties(props);
#ifdef MINIWIN
	Miniwin_SetupWindowCreateProperties(props);
#endif

	window = SDL_CreateWindowWithProperties(props);
	bool displayModeSet = Platform()->OnWindowCreated(window);

	SDL_PropertiesID windowProps = SDL_GetWindowProperties(window);
	SDL_SetNumberProperty(windowProps, MINIWIN_PROP_WINDOW_MSAA_SAMPLES_NUMBER, m_msaaSamples);
	SDL_SetFloatProperty(windowProps, MINIWIN_PROP_WINDOW_ANISOTROPIC_FLOAT, m_anisotropic);
	SDL_SetNumberProperty(windowProps, MINIWIN_PROP_WINDOW_LIGHTING_MODEL_NUMBER, m_lightingModel);
	SDL_SetNumberProperty(windowProps, MINIWIN_PROP_WINDOW_RENDER_STYLE_NUMBER, m_renderStyle);

	if (!displayModeSet && m_exclusiveFullScreen && m_fullScreen) {
		SDL_DisplayMode closestMode;
		SDL_DisplayID displayID = SDL_GetDisplayForWindow(window);
		if (SDL_GetClosestFullscreenDisplayMode(
				displayID,
				m_exclusiveXRes,
				m_exclusiveYRes,
				m_exclusiveFrameRate,
				true,
				&closestMode
			)) {
			SDL_SetWindowFullscreenMode(window, &closestMode);
		}
	}

#ifdef MINIWIN
	m_windowHandle = reinterpret_cast<HWND>(window);
#else
	m_windowHandle =
		(HWND) SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
#endif

	SDL_DestroyProperties(props);

	if (!m_windowHandle) {
		return FAILURE;
	}

	UpdateCursorScale(SDL_GetWindowDisplayScale(window));

	SDL_IOStream* icon_stream = SDL_IOFromMem(isle_bmp, isle_bmp_len);

	if (icon_stream) {
		SDL_Surface* icon = SDL_LoadBMP_IO(icon_stream, true);

		if (icon) {
			SDL_SetWindowIcon(window, icon);
			SDL_DestroySurface(icon);
		}
		else {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to load icon: %s", SDL_GetError());
		}
	}
	else {
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to open SDL_IOStream for icon: %s", SDL_GetError());
	}

	BOOL omniReady = SetupLegoOmni();
	if (!omniReady) {
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to create LegoOmni");
		return FAILURE;
	}

	if (resizeWindow) {
		SDL_SetWindowSize(window, m_xRes, m_yRes);
		SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
		SDL_ShowWindow(window);
	}

	GameState()->SetSavePath(m_savePath);

	if (VerifyFilesystem() != SUCCESS) {
		return FAILURE;
	}

	Lego()->LoadSiLoader();

	DetectGameVersion();
	GameState()->SerializePlayersInfo(LegoStorage::c_read);
	GameState()->SerializeScoreHistory(LegoStorage::c_read);

	int iVar10;
	switch (m_islandQuality) {
	case 0:
		iVar10 = 1;
		break;
	case 1:
		iVar10 = 2;
		break;
	default:
		iVar10 = c_defaultPartsThreshold;
	}

	int uVar1 = (m_islandTexture == 0);
	LegoModelPresenter::configureLegoModelPresenter(uVar1);
	LegoPartPresenter::configureLegoPartPresenter(uVar1, iVar10);
	LegoWorldPresenter::configureLegoWorldPresenter(m_islandQuality);
	LegoBuildingManager::configureLegoBuildingManager(m_islandQuality);
	LegoROI::configureLegoROI(iVar10);
	LegoAnimationManager::configureLegoAnimationManager(m_maxAllowedExtras);
	MxTransitionManager::configureMxTransitionManager(m_transitionType);
	RealtimeView::SetUserMaxLOD(m_maxLod);
	if (LegoOmni::GetInstance()) {
		if (
			LegoOmni::GetInstance()->GetVideoManager()
#ifdef EXTENSIONS
			&& (m_drawCursor || !Extensions::KioskExt::IsEnabled())
#endif
		) {
			LegoOmni::GetInstance()->GetVideoManager()->SetCursorBitmap(m_cursorCurrentBitmap);
		}
		MxDirect3D* d3d = LegoOmni::GetInstance()->GetVideoManager()->GetDirect3D();
		if (d3d) {
			SDL_Log(
				"Direct3D driver name=\"%s\" description=\"%s\"",
				d3d->GetDeviceName().c_str(),
				d3d->GetDeviceDescription().c_str()
			);
		}
		else {
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Failed to get D3D device name and description");
		}
		if (LegoOmni::GetInstance()->GetInputManager()) {
			LegoOmni::GetInstance()->GetInputManager()->SetUseJoystick(m_useJoystick);
			LegoOmni::GetInstance()->GetInputManager()->SetJoystickIndex(m_joystickIndex);
			InputDevices()->SetWasd(m_wasd);
		}
	}

	return SUCCESS;
}

// FUNCTION: ISLE 0x402c20
bool IsleApp::Tick(BOOL sleepIfNotNextFrame)
{
	// GLOBAL: ISLE 0x4101c0
	static MxLong g_lastFrameTime = 0;

	// GLOBAL: ISLE 0x4101bc
	static int g_startupDelay = 1;

	if (!m_windowActive) {
		SDL_Delay(1);
		return true;
	}

	if (!Lego()) {
		return true;
	}
#ifdef EXTENSIONS
	if (Extensions::IsMultiplayerRejected()) {
		g_closed = TRUE;
		return true;
	}
#endif
	if (!TickleManager()) {
		return true;
	}
	if (!Timer()) {
		return true;
	}

	MxLong currentTime = Timer()->GetRealTime();
	if (currentTime < g_lastFrameTime) {
		g_lastFrameTime = -m_frameDelta;
	}

	if (m_frameDelta + g_lastFrameTime < currentTime) {
		if (!Lego()->IsPaused()) {
			TickleManager()->Tickle();
		}
		g_lastFrameTime = currentTime;

#ifdef EXTENSIONS
		Extensions::KioskExt::Tick();

		if (!m_gameStarted && Extensions::KioskExt::IsBooted()) {
			m_gameStarted = TRUE;
			Platform()->OnGameStarted((SDL_Window*) m_windowHandle);
		}
#endif

		if (g_startupDelay == 0) {
			return true;
		}

		g_startupDelay--;
		if (g_startupDelay != 0) {
			return true;
		}

		LegoOmni::GetInstance()->CreateBackgroundAudio();
		BackgroundAudioManager()->Enable(this->m_useMusic);

		MxStreamController* stream = Streamer()->Open("\\lego\\scripts\\isle\\isle", MxStreamer::e_diskStream);
		MxDSAction ds;

		if (!stream) {
			stream = Streamer()->Open("\\lego\\scripts\\nocd", MxStreamer::e_diskStream);
			if (!stream) {
				SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to open NOCD.si: Streamer failed to load");
				if (Platform()->GetDataErrorMessage()) {
					SDL_strlcpy(g_startupError, Platform()->GetDataErrorMessage(), sizeof(g_startupError));
				}
				return false;
			}

			ds.SetAtomId(stream->GetAtom());
			ds.SetInstance(-1);
			ds.SetObjectId(0);
			VideoManager()->EnableFullScreenMovie(TRUE, TRUE);

			if (Start(&ds) != SUCCESS) {
				SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to open NOCD.si: Failed to start initial action");
				return false;
			}
		}
		else {
			ds.SetAtomId(stream->GetAtom());
			ds.SetInstance(-1);
			ds.SetObjectId(0);
			if (Start(&ds) != SUCCESS) {
				SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to open ISLE.si: Failed to start initial action");
				return false;
			}
		}
	}
	else if (sleepIfNotNextFrame != 0) {
		SDL_Delay(1);
	}

	return true;
}

// FUNCTION: ISLE 0x402e80
void IsleApp::SetupCursor(WPARAM wParam)
{
	switch (wParam) {
	case e_cursorArrow:
		m_cursorCurrent = m_cursorArrow;
		m_cursorCurrentBitmap = m_cursorArrowBitmap;
		break;
	case e_cursorBusy:
		m_cursorCurrent = m_cursorBusy;
		m_cursorCurrentBitmap = m_cursorBusyBitmap;
		break;
	case e_cursorNo:
		m_cursorCurrent = m_cursorNo;
		m_cursorCurrentBitmap = m_cursorNoBitmap;
		break;
	case e_cursorNone:
		m_cursorCurrent = NULL;
		m_cursorCurrentBitmap = NULL;
	case e_cursorUnused3:
	case e_cursorUnused4:
	case e_cursorUnused5:
	case e_cursorUnused6:
	case e_cursorUnused7:
	case e_cursorUnused8:
	case e_cursorUnused9:
	case e_cursorUnused10:
		break;
	}

	if (g_isle->GetDrawCursor()) {
		VideoManager()->SetCursorBitmap(m_cursorCurrentBitmap);
	}
	else {
		if (m_cursorCurrent != NULL) {
			SDL_SetCursor(m_cursorCurrent);
			SDL_ShowCursor();
		}
		else {
			SDL_HideCursor();
		}
	}
}

static int ScaleCursorSource(int p_coordinate, int p_size, int p_scaledSize)
{
	Uint64 step = ((Uint64) p_size << 16) / p_scaledSize;
	return (int) ((step / 2 + p_coordinate * step) >> 16);
}

static int ScaleCursorCoordinate(int p_coordinate, int p_size, int p_scaledSize)
{
	for (int i = 0; i < p_scaledSize; i++) {
		if (ScaleCursorSource(i, p_size, p_scaledSize) == p_coordinate) {
			return i;
		}
	}

	return p_coordinate * p_scaledSize / p_size;
}

static SDL_Surface* RenderCursor(const CursorBitmap* p_bitmap, int p_width, int p_height)
{
	SDL_Surface* surface = SDL_CreateSurface(p_width, p_height, SDL_PIXELFORMAT_ARGB8888);
	if (!surface) {
		return NULL;
	}

	for (int y = 0; y < p_height; y++) {
		Uint32* row = (Uint32*) ((Uint8*) surface->pixels + y * surface->pitch);
		int sourceY = ScaleCursorSource(y, p_bitmap->height, p_height);

		for (int x = 0; x < p_width; x++) {
			int bit = sourceY * p_bitmap->width + ScaleCursorSource(x, p_bitmap->width, p_width);
			Uint8 mask = 0x80 >> (bit % 8);

			if (p_bitmap->mask[bit / 8] & mask) {
				row[x] = (p_bitmap->data[bit / 8] & mask) ? 0xff000000 : 0xffffffff;
			}
		}
	}

	return surface;
}

SDL_Cursor* IsleApp::CreateGameCursor(
	const CursorBitmap* p_bitmap,
	int p_hotX,
	int p_hotY,
	SDL_SystemCursor p_systemCursor,
	float p_scale
)
{
	SDL_Cursor* systemCursor = SDL_CreateSystemCursor(p_systemCursor);
	const char* driver = SDL_GetCurrentVideoDriver();
	if (!systemCursor || m_systemCursors || (driver && !SDL_strcmp(driver, "winrt"))) {
		return systemCursor;
	}

	SDL_Surface* surface = RenderCursor(p_bitmap, p_bitmap->width, p_bitmap->height);
	if (!surface) {
		return systemCursor;
	}

	SDL_Cursor* cursor = NULL;
	int width = (int) SDL_roundf(surface->w * p_scale);
	int height = (int) SDL_roundf(surface->h * p_scale);

	if (width > surface->w && height > surface->h) {
		SDL_Surface* scaled = RenderCursor(p_bitmap, width, height);
		if (scaled) {
			int hotX = ScaleCursorCoordinate(p_hotX, surface->w, width);
			int hotY = ScaleCursorCoordinate(p_hotY, surface->h, height);
#ifdef SDL_PROP_SURFACE_HOTSPOT_X_NUMBER
			SDL_PropertiesID props = SDL_GetSurfaceProperties(scaled);
			SDL_SetNumberProperty(props, SDL_PROP_SURFACE_HOTSPOT_X_NUMBER, hotX);
			SDL_SetNumberProperty(props, SDL_PROP_SURFACE_HOTSPOT_Y_NUMBER, hotY);
#endif
			if (driver && (!SDL_strcmp(driver, "x11") || !SDL_strcmp(driver, "android"))) {
				cursor = SDL_CreateColorCursor(scaled, hotX, hotY);
			}

			if (!cursor) {
				SDL_AddSurfaceAlternateImage(surface, scaled);
			}

			SDL_DestroySurface(scaled);
		}
	}

	if (!cursor) {
		cursor = SDL_CreateColorCursor(surface, p_hotX, p_hotY);
	}

	SDL_DestroySurface(surface);

	if (!cursor) {
		return systemCursor;
	}

	SDL_DestroyCursor(systemCursor);
	return cursor;
}

void IsleApp::UpdateCursorScale(float p_scale)
{
	static float g_cursorScale = 1.0f;

	if (m_systemCursors || p_scale <= 0.0f || p_scale == g_cursorScale) {
		return;
	}

	g_cursorScale = p_scale;

	SDL_Cursor* oldArrow = m_cursorArrow;
	SDL_Cursor* oldBusy = m_cursorBusy;
	SDL_Cursor* oldNo = m_cursorNo;

	m_cursorArrow = CreateGameCursor(&arrow_cursor, 1, 1, SDL_SYSTEM_CURSOR_DEFAULT, p_scale);
	m_cursorBusy = CreateGameCursor(&busy_cursor, 16, 16, SDL_SYSTEM_CURSOR_WAIT, p_scale);
	m_cursorNo = CreateGameCursor(&no_cursor, 16, 16, SDL_SYSTEM_CURSOR_NOT_ALLOWED, p_scale);

	if (m_cursorCurrent == oldArrow) {
		m_cursorCurrent = m_cursorArrow;
	}
	else if (m_cursorCurrent == oldBusy) {
		m_cursorCurrent = m_cursorBusy;
	}
	else if (m_cursorCurrent == oldNo) {
		m_cursorCurrent = m_cursorNo;
	}

	if (m_cursorCurrent) {
		SDL_SetCursor(m_cursorCurrent);
	}

	SDL_DestroyCursor(oldArrow);
	SDL_DestroyCursor(oldBusy);
	SDL_DestroyCursor(oldNo);
}
