#define INITGUID

#include "isleapp.h"

#include "realtime/matrix4d.inl.h"
#include "realtime/vectorlength.inl.h"
#include "realtime/orientableroi.h"

#include "legoanimationmanager.h"
#include "3dmanager/lego3dmanager.h"
#include "decomp.h"
#include "legobuildingmanager.h"
#include "legogamestate.h"
#include "legoinputdevices.h"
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
#include "mxutilities.h"
#include "mxvariabletable.h"
#include "res/arrow_bmp.h"
#include "res/busy_bmp.h"
#include "res/isle_bmp.h"
#include "res/no_bmp.h"
#include "res/resource.h"
#include "roi/legoroi.h"
#include "viewmanager/viewmanager.h"

#include <array>
#include <extensions/multiplayer.h>
#include <extensions/thirdpersoncamera.h>
#include <miniwin/miniwindevice.h>
#include <type_traits>
#include <vec.h>

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_revision.h>
#include <errno.h>
#include <iniparser.h>
#include <stdlib.h>
#include <time.h>

#ifdef __EMSCRIPTEN__
#include "emscripten/config.h"
#include "emscripten/events.h"
#include "emscripten/filesystem.h"
#include "emscripten/haptic.h"
#include "emscripten/messagebox.h"
#include "emscripten/window.h"

#include <emscripten/html5.h>
#include <emscripten/threading.h>
#endif

#ifdef __3DS__
#include "3ds/apthooks.h"
#include "3ds/config.h"
#endif

#ifdef __SWITCH__
#include "switch/config.h"

#include <switch.h>
#endif

#ifdef WINDOWS_STORE
#include "xbox_one_series/config.h"
#endif

#ifdef IOS
#include "ios/config.h"
#include "ios/filepicker.h"
#endif

#ifdef ANDROID
#include "android/config.h"
#include "android/filepicker.h"
#endif

#ifdef __vita__
#include "vita/config.h"
#include "vita/messagebox.h"

#include <psp2/appmgr.h>
#include <psp2/kernel/clib.h>
#endif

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
MxU8 g_mousedown = FALSE;

// GLOBAL: ISLE 0x410038
MxU8 g_mousemoved = FALSE;

// GLOBAL: ISLE 0x41003c
MxS32 g_closed = FALSE;

static char g_startupError[1024] = "";

#ifdef __EMSCRIPTEN__
static SDL_Mutex* g_gameStateMutex = NULL;

struct GameStateLock {
	GameStateLock() { SDL_LockMutex(g_gameStateMutex); }
	~GameStateLock() { SDL_UnlockMutex(g_gameStateMutex); }
};

static void SaveOnTerminate()
{
	Uint64 deadline = SDL_GetTicks() + 1500;
	while (!SDL_TryLockMutex(g_gameStateMutex)) {
		if (SDL_GetTicks() >= deadline) {
			return;
		}

		emscripten_current_thread_process_queued_calls();
	}

	if (g_isle && g_isle->GetGameStarted()) {
		GameState()->Save(0);
	}

	SDL_UnlockMutex(g_gameStateMutex);
}
#endif

// GLOBAL: ISLE 0x410050
MxS32 g_rmDisabled = FALSE;

// GLOBAL: ISLE 0x410054
MxS32 g_waitingForTargetDepth = TRUE;

// GLOBAL: ISLE 0x410058
MxS32 g_targetWidth = c_defaultWidth;

// GLOBAL: ISLE 0x41005c
MxS32 g_targetHeight = c_defaultHeight;

// GLOBAL: ISLE 0x410060
MxS32 g_targetDepth = c_defaultDepth;

// GLOBAL: ISLE 0x410064
MxS32 g_reqEnableRMDevice = FALSE;

MxFloat g_lastJoystickMouseX = 0;
MxFloat g_lastJoystickMouseY = 0;
MxFloat g_lastMouseX = 320;
MxFloat g_lastMouseY = 240;
MxBool g_mouseWarped = FALSE;

bool g_dpadUp = false;
bool g_dpadDown = false;
bool g_dpadLeft = false;
bool g_dpadRight = false;

// STRING: ISLE 0x4101dc
#define WINDOW_TITLE "LEGO®"

SDL_Window* window;

extern const char* g_files[46];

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
#ifdef __DJGPP__
	m_drawCursor = TRUE;
#else
	m_drawCursor = FALSE;
#endif
	m_use3dSound = TRUE;
	m_useMusic = TRUE;
	m_wideViewAngle = TRUE;
#ifdef __DJGPP__
	m_islandQuality = 1;
#else
	m_islandQuality = 2;
#endif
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
	m_cursorArrowBitmap = NULL;
	m_cursorBusyBitmap = NULL;
	m_cursorNoBitmap = NULL;
	m_cursorCurrentBitmap = NULL;

	LegoOmni::CreateInstance();

	m_mediaPath = NULL;
	m_iniPath = NULL;
	m_maxLod = RealtimeView::GetUserMaxLOD();
#ifdef __DJGPP__
	m_maxLod = 1.0f;
#endif
	m_maxAllowedExtras = m_islandQuality <= 1 ? 10 : 20;
	m_transitionType = MxTransitionManager::e_mosaic;
	m_cursorSensitivity = 4;
	m_touchScheme = LegoInputDevices::e_gamepad;
	m_haptic = TRUE;
	m_wasd = FALSE;
#ifdef __DJGPP__
	m_xRes = 320;
	m_yRes = 200;
#else
	m_xRes = 640;
	m_yRes = 480;
#endif
	m_exclusiveXRes = m_xRes;
	m_exclusiveYRes = m_yRes;
	m_exclusiveFrameRate = 60.00f;
	m_frameRate = 100.0f;
	m_exclusiveFullScreen = FALSE;
	m_msaaSamples = 0;
	m_anisotropic = 16.0f;
	m_lightingModel = 0;
	m_renderStyle = 0;
	m_activeInBackground = FALSE;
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
MxS32 IsleApp::SetupLegoOmni()
{
	MxS32 result = FALSE;

#ifdef COMPAT_MODE
	MxS32 failure;
	{
		MxOmniCreateParam param(m_mediaPath, m_windowHandle, m_videoParam, MxOmniCreateFlags());
		failure = Lego()->Create(param) == FAILURE;
	}
#else
	MxS32 failure =
		Lego()->Create(MxOmniCreateParam(m_mediaPath, m_windowHandle, m_videoParam, MxOmniCreateFlags())) == FAILURE;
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
	MxS32 fullScreen,
	MxS32 flipSurfaces,
	MxS32 backBuffers,
	MxS32 using8bit,
	MxS32 using16bit,
	MxS32 hasLightSupport,
	MxS32 param_7,
	MxS32 wideViewAngle,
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

static void ShowFatalError(const char* p_message)
{
	if (g_isle) {
		MxOmni::DestroyInstance();
		delete g_isle;
		g_isle = NULL;
	}
	if (window) {
#ifdef __EMSCRIPTEN__
		Emscripten_ClearDroppedFiles();
#endif
		SDL_DestroyWindow(window);
		window = NULL;
	}
	Any_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "LEGO® Island Error", p_message, NULL);
}

static void FinishLoadingWorlds()
{
	if (!Lego() || !Lego()->IsWorldLoading()) {
		return;
	}

	Lego()->Resume();

	do {
		Timer()->GetRealTime();
		TickleManager()->Tickle();
	} while (Lego()->IsWorldLoading());
}

static void ShowStartupError()
{
	ShowFatalError(
		g_startupError[0] != '\0'
			? g_startupError
			: "\"LEGO® Island\" failed to start.\nPlease quit all other applications and try again."
			  "\nFailed to initialize; see logs for details"
	);
}

static void HandleWindowMessage(UINT p_message, WPARAM p_wParam, LPARAM p_lParam)
{
	switch (p_message) {
	case WM_ISLE_SETCURSOR:
		g_isle->SetupCursor((Cursor) p_wParam);
		break;
	case WM_TIMER:
		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationTimer, (MxU8) p_wParam, 0, 0, 0);
		}
		break;
	case WM_CLOSE:
		if (!g_closed) {
			FinishLoadingWorlds();
			delete g_isle;
			g_isle = NULL;
			g_closed = TRUE;
		}
		break;
	default:
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Unknown window message: 0x%x", p_message);
		break;
	}
}

#if defined(_WIN32) && !defined(MINIWIN)
static bool SDLCALL FilterWindowsMessage(void* p_userdata, MSG* p_msg)
{
	if (g_isle && p_msg->hwnd == g_isle->GetWindowHandle() &&
		((p_msg->message == WM_TIMER && p_msg->wParam == 1) || p_msg->message == WM_ISLE_SETCURSOR)) {
		HandleWindowMessage(p_msg->message, p_msg->wParam, p_msg->lParam);
		return false;
	}

	return true;
}
#endif

static const struct {
	SDL_Keycode m_keycode;
	MxU8 m_virtualKey;
} g_virtualKeys[] = {
	{SDLK_BACKSPACE, VK_BACK},
	{SDLK_TAB, VK_TAB},
	{SDLK_CLEAR, VK_CLEAR},
	{SDLK_RETURN, VK_RETURN},
	{SDLK_KP_ENTER, VK_RETURN},
	{SDLK_LSHIFT, VK_SHIFT},
	{SDLK_RSHIFT, VK_SHIFT},
	{SDLK_LCTRL, VK_CONTROL},
	{SDLK_RCTRL, VK_CONTROL},
	{SDLK_LALT, VK_MENU},
	{SDLK_RALT, VK_MENU},
	{SDLK_PAUSE, VK_PAUSE},
	{SDLK_CAPSLOCK, VK_CAPITAL},
	{SDLK_ESCAPE, VK_ESCAPE},
	{SDLK_SPACE, VK_SPACE},
	{SDLK_PAGEUP, VK_PRIOR},
	{SDLK_PAGEDOWN, VK_NEXT},
	{SDLK_END, VK_END},
	{SDLK_HOME, VK_HOME},
	{SDLK_LEFT, VK_LEFT},
	{SDLK_UP, VK_UP},
	{SDLK_RIGHT, VK_RIGHT},
	{SDLK_DOWN, VK_DOWN},
	{SDLK_SELECT, VK_SELECT},
	{SDLK_EXECUTE, VK_EXECUTE},
	{SDLK_PRINTSCREEN, VK_SNAPSHOT},
	{SDLK_INSERT, VK_INSERT},
	{SDLK_DELETE, VK_DELETE},
	{SDLK_HELP, VK_HELP},
	{SDLK_LGUI, VK_LWIN},
	{SDLK_RGUI, VK_RWIN},
	{SDLK_APPLICATION, VK_APPS},
	{SDLK_KP_0, VK_NUMPAD0},
	{SDLK_KP_MULTIPLY, VK_MULTIPLY},
	{SDLK_KP_PLUS, VK_ADD},
	{SDLK_KP_MINUS, VK_SUBTRACT},
	{SDLK_KP_PERIOD, VK_DECIMAL},
	{SDLK_KP_DIVIDE, VK_DIVIDE},
	{SDLK_NUMLOCKCLEAR, VK_NUMLOCK},
	{SDLK_SCROLLLOCK, VK_SCROLL},
	{SDLK_SEMICOLON, VK_OEM_1},
	{SDLK_EQUALS, VK_OEM_PLUS},
	{SDLK_PLUS, VK_OEM_PLUS},
	{SDLK_COMMA, VK_OEM_COMMA},
	{SDLK_MINUS, VK_OEM_MINUS},
	{SDLK_PERIOD, VK_OEM_PERIOD},
	{SDLK_SLASH, VK_OEM_2},
	{SDLK_HASH, VK_OEM_2},
	{SDLK_GRAVE, VK_OEM_3},
	{SDLK_LEFTBRACKET, VK_OEM_4},
	{SDLK_BACKSLASH, VK_OEM_5},
	{SDLK_RIGHTBRACKET, VK_OEM_6},
	{SDLK_APOSTROPHE, VK_OEM_7},
	{SDLK_LESS, VK_OEM_102},
};

static MxU8 TranslateKeycodeToVirtualKey(SDL_Keycode p_key)
{
	if (p_key >= SDLK_A && p_key <= SDLK_Z) {
		return 'A' + (p_key - SDLK_A);
	}

	if (p_key >= SDLK_0 && p_key <= SDLK_9) {
		return '0' + (p_key - SDLK_0);
	}

	if (p_key >= SDLK_F1 && p_key <= SDLK_F12) {
		return VK_F1 + (p_key - SDLK_F1);
	}

	if (p_key >= SDLK_F13 && p_key <= SDLK_F24) {
		return VK_F13 + (p_key - SDLK_F13);
	}

	if (p_key >= SDLK_KP_1 && p_key <= SDLK_KP_9) {
		return VK_NUMPAD1 + (p_key - SDLK_KP_1);
	}

	if (p_key >= 0xc0 && p_key <= 0xff) {
		return p_key;
	}

	for (const auto& key : g_virtualKeys) {
		if (key.m_keycode == p_key) {
			return key.m_virtualKey;
		}
	}

	return 0;
}

SDL_AppResult SDL_AppInit(void** appstate, int argc, char** argv)
{
	*appstate = NULL;

	{
		int version = SDL_GetVersion();
		SDL_Log(
			"SDL version %d.%d.%d (%s)",
			SDL_VERSIONNUM_MAJOR(version),
			SDL_VERSIONNUM_MINOR(version),
			SDL_VERSIONNUM_MICRO(version),
			SDL_GetRevision()
		);
	}

	SDL_SetAppMetadata("Isle Portable", NULL, "org.legoisland.Isle");

	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#ifdef __DJGPP__
	SDL_SetHint("SDL_DOS_ALLOW_DIRECT_FRAMEBUFFER", "1");
#endif

	Uint32 initFlags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD;
#ifndef __DJGPP__
	initFlags |= SDL_INIT_HAPTIC;
#endif

	if (!SDL_Init(initFlags)) {
		char buffer[256];
		SDL_snprintf(
			buffer,
			sizeof(buffer),
			"\"LEGO® Island\" failed to start.\nPlease quit all other applications and try again.\nSDL error: %s",
			SDL_GetError()
		);
		Any_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "LEGO® Island Error", buffer, NULL);
		return SDL_APP_FAILURE;
	}

#ifdef __EMSCRIPTEN__
	SDL_SetEventEnabled(SDL_EVENT_PINCH_UPDATE, false);
#endif

	// [library:window]
	// Original game checks for an existing instance here.
	// We don't really need that.

	// Create global app instance
	g_isle = new IsleApp();

#ifdef __vita__
	SceAppUtilInitParam appUtilInitParam = {0};
	SceAppUtilBootParam appUtilBootParam = {0};
	sceAppUtilInit(&appUtilInitParam, &appUtilBootParam);
	SceAppUtilAppEventParam eventParam = {0};
	sceAppUtilReceiveAppEvent(&eventParam);
	if (eventParam.type == 0x05) {
		g_isle->LoadConfig();
		char buffer[2048];
		sceAppUtilAppEventParseLiveArea(&eventParam, buffer);
		if (strstr(buffer, "-config")) {
			sceClibPrintf("Loading Config App.\n");
			sceAppMgrLoadExec("app0:/isle-config.self", NULL, NULL);
		}
	}
#endif

	switch (g_isle->ParseArguments(argc, argv)) {
	case SDL_APP_FAILURE:
		Any_ShowSimpleMessageBox(
			SDL_MESSAGEBOX_ERROR,
			"LEGO® Island Error",
			"\"LEGO® Island\" failed to start.  Invalid CLI arguments.",
			window
		);
		return SDL_APP_FAILURE;
	case SDL_APP_SUCCESS:
		return SDL_APP_SUCCESS;
	case SDL_APP_CONTINUE:
		break;
	}

	// Create window
	if (g_isle->SetupWindow() != SUCCESS) {
		ShowStartupError();
		return SDL_APP_FAILURE;
	}

	// Get reference to window
	*appstate = g_isle->GetWindowHandle();

#if defined(_WIN32) && !defined(MINIWIN)
	SDL_SetWindowsMessageHook(FilterWindowsMessage, NULL);
#endif

#ifdef __EMSCRIPTEN__
	g_gameStateMutex = SDL_CreateMutex();
	emscripten_set_beforeunload_callback(NULL, NULL);
	emscripten_set_beforeunload_callback(NULL, [](int, const void*, void*) -> const char* {
		if (g_isle && g_isle->GetGameStarted()) {
			SaveOnTerminate();
		}

		return NULL;
	});
#endif
#ifdef __3DS__
	N3DS_SetupAptHooks();
#endif
	return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate)
{
#ifdef __EMSCRIPTEN__
	GameStateLock lock;
#endif
	if (g_closed) {
		return SDL_APP_SUCCESS;
	}

	if (!g_isle->Tick()) {
		ShowStartupError();
		return SDL_APP_FAILURE;
	}

	if (!g_closed) {
		if (g_reqEnableRMDevice) {
			g_reqEnableRMDevice = FALSE;
			VideoManager()->EnableRMDevice();
			g_rmDisabled = FALSE;
			Lego()->Resume();
		}

		if (g_closed) {
			return SDL_APP_SUCCESS;
		}

		if (g_mousedown && g_mousemoved && g_isle) {
			if (!g_isle->Tick()) {
				ShowStartupError();
				return SDL_APP_FAILURE;
			}
		}

		if (g_mousemoved) {
			g_mousemoved = FALSE;
		}

		g_isle->MoveVirtualMouseViaJoystick();
	}

	return SDL_APP_CONTINUE;
}

static SDL_GamepadButton GetGamepadClickButton(SDL_JoystickID p_joystickID)
{
	SDL_Gamepad* gamepad = SDL_GetGamepadFromID(p_joystickID);
	if (gamepad && SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_EAST) == SDL_GAMEPAD_BUTTON_LABEL_A) {
		return SDL_GAMEPAD_BUTTON_EAST;
	}
	return SDL_GAMEPAD_BUTTON_SOUTH;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event)
{
#ifdef __EMSCRIPTEN__
	if (emscripten_is_main_browser_thread()) {
		return SDL_APP_CONTINUE;
	}

	GameStateLock lock;
#endif
	if (!g_isle) {
		return SDL_APP_CONTINUE;
	}

	if (InputManager()) {
		InputDevices()->UpdateLastInputMethod(event);
	}

	switch (event->type) {
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
	case SDL_EVENT_MOUSE_MOTION:
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		IDirect3DRMMiniwinDevice* device = GetD3DRMMiniwinDevice();
		if (device) {
			if (!device->ConvertEventToRenderCoordinates(event)) {
				SDL_Log("Failed to convert event coordinates: %s", SDL_GetError());
			}

			device->Release();
		}

#ifdef __EMSCRIPTEN__
		Emscripten_ConvertEventToRenderCoordinates(event);
#endif
		break;
	}

#ifdef __vita__
	// reject back touch panel
	switch (event->type) {
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		if (event->tfinger.touchID == 2) {
			return SDL_APP_CONTINUE;
		}
	}
#endif

	switch (event->type) {
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
		if (!g_isle->GetActiveInBackground()) {
			g_isle->SetWindowActive(TRUE);
			Lego()->Resume();
		}
		break;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		if (!g_isle->GetActiveInBackground() && g_isle->GetGameStarted()) {
			g_isle->SetWindowActive(FALSE);
			Lego()->Pause();
#ifdef __EMSCRIPTEN__
			GameState()->Save(0);
#endif
		}
		break;
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
	case SDL_EVENT_QUIT:
		if (!g_closed) {
			FinishLoadingWorlds();
			delete g_isle;
			g_isle = NULL;
			g_closed = TRUE;
		}
		break;
	case SDL_EVENT_KEY_DOWN: {
		if (event->key.repeat) {
			break;
		}

		SDL_Keycode keyCode = event->key.key;

		if ((event->key.mod & SDL_KMOD_LALT) && keyCode == SDLK_RETURN) {
			SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
		}
		else {
			if (InputManager()) {
				InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, TranslateKeycodeToVirtualKey(keyCode));
			}
		}
		break;
	}
	case SDL_EVENT_MOUSE_ADDED:
		if (InputManager()) {
			InputDevices()->AddMouse(event->mdevice.which);
		}
		break;
	case SDL_EVENT_MOUSE_REMOVED:
		if (InputManager()) {
			InputDevices()->RemoveMouse(event->mdevice.which);
		}
		break;
	case SDL_EVENT_GAMEPAD_ADDED:
		if (InputManager()) {
			InputDevices()->AddJoystick(event->jdevice.which);
		}
		break;
	case SDL_EVENT_GAMEPAD_REMOVED:
		if (InputManager()) {
			InputDevices()->RemoveJoystick(event->jdevice.which);
		}
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
		switch (event->gbutton.button) {
		case SDL_GAMEPAD_BUTTON_DPAD_UP:
			g_dpadUp = true;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
			g_dpadDown = true;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
			g_dpadLeft = true;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
			g_dpadRight = true;
			break;
		case SDL_GAMEPAD_BUTTON_EAST:
		case SDL_GAMEPAD_BUTTON_SOUTH:
			if (event->gbutton.button == GetGamepadClickButton(event->gbutton.which)) {
				g_mousedown = TRUE;
				if (InputManager()) {
					InputManager()->QueueEvent(
						c_notificationButtonDown,
						LegoEventNotificationParam::c_lButtonState,
						g_lastMouseX,
						g_lastMouseY,
						0
					);
				}
			}
			else if (InputManager()) {
				InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_SPACE);
			}
			break;

		case SDL_GAMEPAD_BUTTON_BACK:
			if (InputManager()) {
				InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_ESCAPE);
			}
			break;

#ifndef __vita__ // conflicts with screenshot button combination
		case SDL_GAMEPAD_BUTTON_START:
			if (InputManager()) {
				InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_PAUSE);
			}
			break;
#endif
		}
		break;
	}

	case SDL_EVENT_GAMEPAD_BUTTON_UP: {
		switch (event->gbutton.button) {
		case SDL_GAMEPAD_BUTTON_DPAD_UP:
			g_dpadUp = false;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
			g_dpadDown = false;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
			g_dpadLeft = false;
			break;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
			g_dpadRight = false;
			break;
		case SDL_GAMEPAD_BUTTON_EAST:
		case SDL_GAMEPAD_BUTTON_SOUTH:
			if (event->gbutton.button == GetGamepadClickButton(event->gbutton.which)) {
				g_mousedown = FALSE;
				if (InputManager()) {
					InputManager()->QueueEvent(
						c_notificationButtonUp,
						LegoEventNotificationParam::c_lButtonState,
						g_lastMouseX,
						g_lastMouseY,
						0
					);
				}
			}
			break;
		}
		break;
	}
	case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
		MxS16 axisValue = 0;
		if (event->gaxis.value < -8000 || event->gaxis.value > 8000) {
			// Ignore small axis values
			axisValue = event->gaxis.value;
		}
#ifdef __3DS__
		// The circle pad (left stick) doubles as a cursor stick since only
		// New 3DS models have a C-stick; both contribute to cursor movement
		static MxS32 g_cpadX = 0, g_cpadY = 0, g_cstickX = 0, g_cstickY = 0;
		switch (event->gaxis.axis) {
		case SDL_GAMEPAD_AXIS_LEFTX:
			g_cpadX = axisValue;
			break;
		case SDL_GAMEPAD_AXIS_LEFTY:
			g_cpadY = axisValue;
			break;
		case SDL_GAMEPAD_AXIS_RIGHTX:
			g_cstickX = axisValue;
			break;
		case SDL_GAMEPAD_AXIS_RIGHTY:
			g_cstickY = axisValue;
			break;
		}
		MxS32 combinedX = SDL_clamp(g_cpadX + g_cstickX, -SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MAX);
		MxS32 combinedY = SDL_clamp(g_cpadY + g_cstickY, -SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MAX);
		g_lastJoystickMouseX = ((MxFloat) combinedX) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
		g_lastJoystickMouseY = ((MxFloat) combinedY) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
#endif
#ifndef __3DS__
		if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX) {
			g_lastJoystickMouseX = ((MxFloat) axisValue) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
		}
		else if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY) {
			g_lastJoystickMouseY = ((MxFloat) axisValue) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
		}
#endif
		if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
			if (axisValue != 0 && !g_mousedown) {
				g_mousedown = TRUE;

				if (InputManager()) {
					InputManager()->QueueEvent(
						c_notificationButtonDown,
						LegoEventNotificationParam::c_lButtonState,
						g_lastMouseX,
						g_lastMouseY,
						0
					);
				}
			}
			else if (axisValue == 0 && g_mousedown) {
				g_mousedown = FALSE;

				if (InputManager()) {
					InputManager()->QueueEvent(
						c_notificationButtonUp,
						LegoEventNotificationParam::c_lButtonState,
						g_lastMouseX,
						g_lastMouseY,
						0
					);
				}
			}
		}
		break;
	}
	case SDL_EVENT_MOUSE_MOTION:
		if (g_mouseWarped) {
			g_mouseWarped = FALSE;
			break;
		}

		g_mousemoved = TRUE;

		if (InputManager()) {
			InputManager()->QueueEvent(
				c_notificationMouseMove,
				IsleApp::MapMouseButtonFlagsToModifier(event->motion.state),
				event->motion.x,
				event->motion.y,
				0
			);
		}

		g_lastMouseX = event->motion.x;
		g_lastMouseY = event->motion.y;

#ifdef __DJGPP__
		if (VideoManager()) {
			VideoManager()->MoveCursor(Min((MxS32) g_lastMouseX, 639), Min((MxS32) g_lastMouseY, 479));
		}
#else
		SDL_ShowCursor();
		g_isle->SetDrawCursor(FALSE);
		if (VideoManager()) {
			VideoManager()->SetCursorBitmap(NULL);
		}
#endif
		break;
	case SDL_EVENT_FINGER_MOTION: {
		g_mousemoved = TRUE;

		float x = event->tfinger.x * g_targetWidth;
		float y = event->tfinger.y * g_targetHeight;
		bool emulateMouse = true;
#ifdef __EMSCRIPTEN__
		Emscripten_ClampToRenderArea(x, y);
		emulateMouse = Emscripten_DidTouchStartInRenderArea(event);
#endif

		if (InputManager()) {
			MxU8 modifier = LegoEventNotificationParam::c_lButtonState;
			if (InputDevices()->HandleTouchEvent(event, g_isle->GetTouchScheme())) {
				modifier |= LegoEventNotificationParam::c_motionHandled;
			}

			if (emulateMouse) {
				InputManager()->QueueEvent(c_notificationMouseMove, modifier, x, y, 0);
			}
		}

		g_lastMouseX = x;
		g_lastMouseY = y;

		SDL_HideCursor();
		g_isle->SetDrawCursor(FALSE);
		if (VideoManager()) {
			VideoManager()->SetCursorBitmap(NULL);
		}
		break;
	}
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		g_mousedown = TRUE;

		if (InputManager()) {
			InputManager()->QueueEvent(
				c_notificationButtonDown,
				IsleApp::MapMouseButtonFlagsToModifier(SDL_GetMouseState(NULL, NULL)),
				event->button.x,
				event->button.y,
				0
			);
		}
		break;
	case SDL_EVENT_FINGER_DOWN: {
		g_mousedown = TRUE;

		float x = event->tfinger.x * g_targetWidth;
		float y = event->tfinger.y * g_targetHeight;
		bool emulateMouse = true;
#ifdef __EMSCRIPTEN__
		Emscripten_ClampToRenderArea(x, y);
		emulateMouse = Emscripten_DidTouchStartInRenderArea(event);
#endif

		if (InputManager()) {
			InputDevices()->HandleTouchEvent(event, g_isle->GetTouchScheme());
			if (emulateMouse) {
				InputManager()
					->QueueEvent(c_notificationButtonDown, LegoEventNotificationParam::c_lButtonState, x, y, 0);
			}
		}

		g_lastMouseX = x;
		g_lastMouseY = y;

		SDL_HideCursor();
		g_isle->SetDrawCursor(FALSE);
		if (VideoManager()) {
			VideoManager()->SetCursorBitmap(NULL);
		}
		break;
	}
	case SDL_EVENT_MOUSE_BUTTON_UP:
		g_mousedown = FALSE;

		if (InputManager()) {
			InputManager()->QueueEvent(
				c_notificationButtonUp,
				IsleApp::MapMouseButtonFlagsToModifier(SDL_GetMouseState(NULL, NULL)),
				event->button.x,
				event->button.y,
				0
			);
		}
		break;
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED: {
		g_mousedown = FALSE;

		float x = event->tfinger.x * g_targetWidth;
		float y = event->tfinger.y * g_targetHeight;
		bool emulateMouse = true;
#ifdef __EMSCRIPTEN__
		Emscripten_ClampToRenderArea(x, y);
		emulateMouse = Emscripten_DidTouchStartInRenderArea(event);
#endif

		g_isle->DetectDoubleTap(event->tfinger);

		if (InputManager()) {
			InputDevices()->HandleTouchEvent(event, g_isle->GetTouchScheme());
			if (emulateMouse) {
				InputManager()->QueueEvent(c_notificationButtonUp, 0, x, y, 0);
			}
		}
		break;
	}
	}

#ifdef MINIWIN
	MSG msg;
	if (Miniwin_TranslateEvent(event, &msg)) {
		HandleWindowMessage(msg.message, msg.wParam, msg.lParam);
	}
	else
#endif
		if (event->user.type == g_legoSdlEvents.m_presenterProgress) {
		MxDSAction* action = static_cast<MxDSAction*>(event->user.data1);
		MxPresenter::TickleState state = static_cast<MxPresenter::TickleState>(event->user.code);

#ifdef __EMSCRIPTEN__
		if (!g_isle->GetGameStarted()) {
			Emscripten_SendPresenterProgress(action, state);
		}
#endif

		if (!g_isle->GetGameStarted() && action && state == MxPresenter::e_ready &&
			!SDL_strncmp(action->GetObjectName(), "Lego_Smk", 8)) {
			g_isle->SetGameStarted(TRUE);

#ifdef __EMSCRIPTEN__
			Emscripten_SetupWindow((SDL_Window*) g_isle->GetWindowHandle());
#endif

			SDL_Log("Game started");
		}
	}
	else if (event->user.type == g_legoSdlEvents.m_gameEvent) {
		auto rumble = [](float p_strength, float p_lowFrequencyRumble, float p_highFrequencyRumble, MxU32 p_milliseconds
					  ) {
			if (g_isle->GetHaptic() &&
				!InputDevices()
					 ->HandleRumbleEvent(p_strength, p_lowFrequencyRumble, p_highFrequencyRumble, p_milliseconds)) {
// Platform-specific handling
#ifdef __EMSCRIPTEN__
				Emscripten_HandleRumbleEvent(p_lowFrequencyRumble, p_highFrequencyRumble, p_milliseconds);
#endif
			}
		};

		switch (event->user.code) {
		case e_hitActor:
			rumble(0.5f, 0.5f, 0.5f, 700);
			break;
		case e_skeletonKick:
			rumble(0.8f, 0.8f, 0.8f, 2500);
			break;
		case e_raceFinished:
		case e_goodEnding:
		case e_badEnding:
			rumble(1.0f, 1.0f, 1.0f, 3000);
			break;
#ifdef __EMSCRIPTEN__
		case e_saveSlotWritten:
			Emscripten_SendSaveSlotWritten((MxS32) (intptr_t) event->user.data1);
			break;
		case e_saveStateChanged:
			Emscripten_SendSaveStateChanged();
			break;
#endif
		}
	}

#ifdef EXTENSIONS
	if (g_isle) {
		Extensions::ThirdPersonCameraExt::HandleSDLEvent(event);
	}
#endif

	return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult result)
{
	if (Lego() && InputManager()) {
		InputManager()->StopAutoDragTimer();
	}

#ifdef MINIWIN
	Miniwin_KillTimers();
#endif

	LegoInputDevices::DestroyInstance();

	if (window) {
#ifdef __EMSCRIPTEN__
		Emscripten_ClearDroppedFiles();
#endif
		SDL_DestroyWindow(window);
		window = NULL;
	}

	SDL_Quit();
}

MxU8 IsleApp::MapMouseButtonFlagsToModifier(SDL_MouseButtonFlags p_flags)
{
	// [library:window]
	// Map button states to Windows button states (LegoEventNotificationParam)
	// Not mapping mod keys SHIFT and CTRL since they are not used by the game.

	MxU8 modifier = 0;
	if (p_flags & SDL_BUTTON_LMASK) {
		modifier |= LegoEventNotificationParam::c_lButtonState;
	}
	if (p_flags & SDL_BUTTON_RMASK) {
		modifier |= LegoEventNotificationParam::c_rButtonState;
	}

	return modifier;
}

// FUNCTION: ISLE 0x4023e0
MxResult IsleApp::SetupWindow()
{
	if (!LoadConfig()) {
		return FAILURE;
	}

#if defined(MINIWIN)
	// MINIWIN: window/VESA mode matches the game's rendering resolution.
	g_targetWidth = m_xRes;
	g_targetHeight = m_yRes;
#else
	// DX5: fullscreen uses exclusive resolution for display mode switching.
	if (m_fullScreen) {
		g_targetWidth = m_exclusiveXRes;
		g_targetHeight = m_exclusiveYRes;
	}
	else {
		g_targetWidth = m_xRes;
		g_targetHeight = m_yRes;
	}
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

	// [library:window] Use original game cursors in the resources instead?
	m_cursorCurrent = m_cursorArrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
	m_cursorBusy = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_WAIT);
	m_cursorNo = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NOT_ALLOWED);
	SDL_SetCursor(m_cursorCurrent);
	m_cursorCurrentBitmap = m_cursorArrowBitmap = &arrow_cursor;
	m_cursorBusyBitmap = &busy_cursor;
	m_cursorNoBitmap = &no_cursor;

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, g_targetWidth);
	SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, g_targetHeight);
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, m_fullScreen);
	SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, WINDOW_TITLE);
#ifndef __EMSCRIPTEN__
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
#endif
#if defined(MINIWIN) && !defined(__EMSCRIPTEN__)
	SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
#endif
#ifdef MINIWIN
	Miniwin_SetupWindowCreateProperties(props);
#endif

	window = SDL_CreateWindowWithProperties(props);

#ifdef __EMSCRIPTEN__
	// Force correct window size since SDL3 may have picked up CSS dimensions
	SDL_SetWindowSize(window, g_targetWidth, g_targetHeight);
#endif

	SDL_PropertiesID windowProps = SDL_GetWindowProperties(window);
	SDL_SetNumberProperty(windowProps, MINIWIN_PROP_WINDOW_MSAA_SAMPLES_NUMBER, m_msaaSamples);
	SDL_SetFloatProperty(windowProps, MINIWIN_PROP_WINDOW_ANISOTROPIC_FLOAT, m_anisotropic);
	SDL_SetNumberProperty(windowProps, MINIWIN_PROP_WINDOW_LIGHTING_MODEL_NUMBER, m_lightingModel);
	SDL_SetNumberProperty(windowProps, MINIWIN_PROP_WINDOW_RENDER_STYLE_NUMBER, m_renderStyle);

#ifdef __DJGPP__
	// DOS: request an 8-bit (INDEX8) fullscreen mode so the VESA
	// framebuffer is paletted and we can blit INDEX8 surfaces directly.
	{
		SDL_DisplayMode mode = {};
		mode.w = g_targetWidth;
		mode.h = g_targetHeight;
		mode.format = SDL_PIXELFORMAT_INDEX8;
		SDL_SetWindowFullscreenMode(window, &mode);
	}
#else
	if (m_exclusiveFullScreen && m_fullScreen) {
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
#endif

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
		return FAILURE;
	}

	GameState()->SetSavePath(m_savePath);

	if (VerifyFilesystem() != SUCCESS) {
		return FAILURE;
	}

	Lego()->LoadSiLoader();

	DetectGameVersion();
	GameState()->SerializePlayersInfo(LegoStorage::c_read);
	GameState()->SerializeScoreHistory(LegoStorage::c_read);

	MxS32 iVar10;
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

	MxS32 uVar1 = (m_islandTexture == 0);
	LegoModelPresenter::configureLegoModelPresenter(uVar1);
	LegoPartPresenter::configureLegoPartPresenter(uVar1, iVar10);
	LegoWorldPresenter::configureLegoWorldPresenter(m_islandQuality);
	LegoBuildingManager::configureLegoBuildingManager(m_islandQuality);
	LegoROI::configureLegoROI(iVar10);
	LegoAnimationManager::configureLegoAnimationManager(m_maxAllowedExtras);
	MxTransitionManager::configureMxTransitionManager(m_transitionType);
	RealtimeView::SetUserMaxLOD(m_maxLod);
	if (LegoOmni::GetInstance()) {
		if (LegoOmni::GetInstance()->GetVideoManager()) {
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
			InputDevices()->SetWasd(m_wasd);
		}
	}

	return SUCCESS;
}

// FUNCTION: ISLE 0x4028d0
bool IsleApp::LoadConfig()
{
#ifdef IOS
	const char* prefPath = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
#elif defined(ANDROID)
	MxString androidPath = MxString(SDL_GetAndroidExternalStoragePath()) + "/";
	const char* prefPath = androidPath.GetData();
#elif defined(EMSCRIPTEN)
	if (m_iniPath && !Emscripten_SetupConfig(m_iniPath)) {
		m_iniPath = NULL;
	}
	char* prefPath = SDL_GetPrefPath("isledecomp", "isle");
#else
	char* prefPath = SDL_GetPrefPath("isledecomp", "isle");
#endif

	MxString iniConfig;
	if (m_iniPath) {
		iniConfig = m_iniPath;
	}
	else if (prefPath) {
		iniConfig = prefPath;
		iniConfig += "isle.ini";
	}
	else {
		iniConfig = "isle.ini";
	}

	SDL_Log("Reading configuration from \"%s\"", iniConfig.GetData());

	dictionary* dict = iniparser_load(iniConfig.GetData());

	// [library:config]
	// Load sane defaults if dictionary failed to load
	if (!dict || dict->n == 0) {
		iniparser_freedict(dict);

		if (m_iniPath) {
#ifdef __EMSCRIPTEN__
			SDL_Log("Invalid config path '%s', falling back to defaults", m_iniPath);
			m_iniPath = NULL;
			if (prefPath) {
				iniConfig = prefPath;
				iniConfig += "isle.ini";
			}
			else {
				iniConfig = "isle.ini";
			}
#else
			SDL_Log("Invalid config path '%s'", m_iniPath);
			return false;
#endif
		}

		SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Loading sane defaults");
		FILE* iniFP = fopen(iniConfig.GetData(), "wb");

		if (!iniFP) {
			SDL_LogError(
				SDL_LOG_CATEGORY_APPLICATION,
				"Failed to write config at '%s': %s",
				iniConfig.GetData(),
				strerror(errno)
			);
			return false;
		}

		char buf[32];
		dict = dictionary_new(0);
		iniparser_set(dict, "isle", NULL);

		iniparser_set(dict, "isle:diskpath", SDL_GetBasePath());
		iniparser_set(dict, "isle:cdpath", MxOmni::GetCD());
		iniparser_set(dict, "isle:mediapath", SDL_GetBasePath());
		iniparser_set(dict, "isle:savepath", prefPath);

		iniparser_set(dict, "isle:Flip Surfaces", m_flipSurfaces ? "true" : "false");
		iniparser_set(dict, "isle:Full Screen", m_fullScreen ? "true" : "false");
		iniparser_set(dict, "isle:Exclusive Full Screen", m_exclusiveFullScreen ? "true" : "false");
		iniparser_set(dict, "isle:Wide View Angle", m_wideViewAngle ? "true" : "false");

		iniparser_set(dict, "isle:3DSound", m_use3dSound ? "true" : "false");
		iniparser_set(dict, "isle:Music", m_useMusic ? "true" : "false");

		SDL_snprintf(buf, sizeof(buf), "%f", m_cursorSensitivity);
		iniparser_set(dict, "isle:Cursor Sensitivity", buf);

		iniparser_set(dict, "isle:Back Buffers in Video RAM", "-1");

		iniparser_set(dict, "isle:Island Quality", SDL_itoa(m_islandQuality, buf, 10));
		iniparser_set(dict, "isle:Island Texture", SDL_itoa(m_islandTexture, buf, 10));
		SDL_snprintf(buf, sizeof(buf), "%f", m_maxLod);
		iniparser_set(dict, "isle:Max LOD", buf);
		iniparser_set(dict, "isle:Max Allowed Extras", SDL_itoa(m_maxAllowedExtras, buf, 10));
		iniparser_set(dict, "isle:Transition Type", SDL_itoa(m_transitionType, buf, 10));
		iniparser_set(dict, "isle:Touch Scheme", SDL_itoa(m_touchScheme, buf, 10));
		iniparser_set(dict, "isle:Haptic", m_haptic ? "true" : "false");
		iniparser_set(dict, "isle:WASD", m_wasd ? "true" : "false");
		iniparser_set(dict, "isle:Horizontal Resolution", SDL_itoa(m_xRes, buf, 10));
		iniparser_set(dict, "isle:Vertical Resolution", SDL_itoa(m_yRes, buf, 10));
		iniparser_set(dict, "isle:Exclusive X Resolution", SDL_itoa(m_exclusiveXRes, buf, 10));
		iniparser_set(dict, "isle:Exclusive Y Resolution", SDL_itoa(m_exclusiveYRes, buf, 10));
		iniparser_set(dict, "isle:Exclusive Framerate", SDL_itoa(m_exclusiveFrameRate, buf, 10));
		iniparser_set(dict, "isle:Frame Delta", SDL_itoa(m_frameDelta, buf, 10));
		iniparser_set(dict, "isle:MSAA", SDL_itoa(m_msaaSamples, buf, 10));
		iniparser_set(dict, "isle:Anisotropic", SDL_itoa(m_anisotropic, buf, 10));
		iniparser_set(dict, "isle:Lighting Model", SDL_itoa(m_lightingModel, buf, 10));
		iniparser_set(dict, "isle:Render Style", SDL_itoa(m_renderStyle, buf, 10));
		iniparser_set(dict, "isle:Active in background", m_activeInBackground ? "true" : "false");

#ifdef EXTENSIONS
		iniparser_set(dict, "extensions", NULL);
		for (const char* key : Extensions::availableExtensions) {
			iniparser_set(dict, key, "false");
		}
#endif

#ifdef __3DS__
		N3DS_SetupDefaultConfigOverrides(dict);
#endif
#ifdef __SWITCH__
		NX_SetupDefaultConfigOverrides(dict);
#endif
#ifdef WINDOWS_STORE
		XBONE_SetupDefaultConfigOverrides(dict);
#endif
#ifdef IOS
		IOS_SetupDefaultConfigOverrides(dict);
#endif
#ifdef ANDROID
		Android_SetupDefaultConfigOverrides(dict);
#endif

#ifdef __vita__
		VITA_SetupDefaultConfigOverrides(dict);
#endif
		iniparser_dump_ini(dict, iniFP);
		SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "New config written at '%s'", iniConfig.GetData());
		fclose(iniFP);
	}

#ifdef __EMSCRIPTEN__
	Emscripten_SetupDefaultConfigOverrides(dict);
#endif
#ifdef __3DS__
	N3DS_ApplyConfig(dict);
#endif
#ifdef IOS
	// [library:config]
	// iOS relocates both the app bundle and the data container on every app update,
	// so absolute paths stored in the config go stale. Re-derive them on every launch.
	IOS_SetupDefaultConfigOverrides(dict);
#endif

	MxOmni::SetHD((m_hdPath = SDL_strdup(iniparser_getstring(dict, "isle:diskpath", SDL_GetBasePath()))));
	MxOmni::SetCD((m_cdPath = SDL_strdup(iniparser_getstring(dict, "isle:cdpath", MxOmni::GetCD()))));
	m_savePath = SDL_strdup(iniparser_getstring(dict, "isle:savepath", prefPath));
	m_mediaPath = SDL_strdup(iniparser_getstring(dict, "isle:mediapath", m_hdPath));
	m_flipSurfaces = iniparser_getboolean(dict, "isle:Flip Surfaces", m_flipSurfaces);
	m_fullScreen = iniparser_getboolean(dict, "isle:Full Screen", m_fullScreen);
	m_exclusiveFullScreen = iniparser_getboolean(dict, "isle:Exclusive Full Screen", m_exclusiveFullScreen);
	m_wideViewAngle = iniparser_getboolean(dict, "isle:Wide View Angle", m_wideViewAngle);
	m_use3dSound = iniparser_getboolean(dict, "isle:3DSound", m_use3dSound);
	m_useMusic = iniparser_getboolean(dict, "isle:Music", m_useMusic);
	m_cursorSensitivity = iniparser_getdouble(dict, "isle:Cursor Sensitivity", m_cursorSensitivity);

	MxS32 backBuffersInVRAM = iniparser_getboolean(dict, "isle:Back Buffers in Video RAM", -1);
	if (backBuffersInVRAM != -1) {
		m_backBuffersInVram = !backBuffersInVRAM;
	}

	MxS32 bitDepth = iniparser_getint(dict, "isle:Display Bit Depth", -1);
	if (bitDepth != -1) {
		if (bitDepth == c_bitDepth8) {
			m_using8bit = TRUE;
		}
		else if (bitDepth == c_bitDepth16) {
			m_using16bit = TRUE;
		}
	}

	m_islandQuality = iniparser_getint(dict, "isle:Island Quality", m_islandQuality);
	m_islandTexture = iniparser_getint(dict, "isle:Island Texture", m_islandTexture);
	m_maxLod = iniparser_getdouble(dict, "isle:Max LOD", m_maxLod);
	m_maxAllowedExtras = SDL_clamp(iniparser_getint(dict, "isle:Max Allowed Extras", m_maxAllowedExtras), 0, 40);
	m_transitionType =
		(MxTransitionManager::TransitionType) iniparser_getint(dict, "isle:Transition Type", m_transitionType);
	m_touchScheme = (LegoInputDevices::TouchScheme) iniparser_getint(dict, "isle:Touch Scheme", m_touchScheme);
	m_haptic = iniparser_getboolean(dict, "isle:Haptic", m_haptic);
	m_wasd = iniparser_getboolean(dict, "isle:WASD", m_wasd);
	m_xRes = iniparser_getint(dict, "isle:Horizontal Resolution", m_xRes);
	m_yRes = iniparser_getint(dict, "isle:Vertical Resolution", m_yRes);
	m_exclusiveXRes = iniparser_getint(dict, "isle:Exclusive X Resolution", m_exclusiveXRes);
	m_exclusiveYRes = iniparser_getint(dict, "isle:Exclusive Y Resolution", m_exclusiveXRes);
	m_exclusiveFrameRate = iniparser_getdouble(dict, "isle:Exclusive Framerate", m_exclusiveFrameRate);
	if (!m_fullScreen) {
		m_videoParam.GetRect() = MxRect32(0, 0, (m_xRes - 1), (m_yRes - 1));
	}
	m_frameRate = (1000.0f / iniparser_getdouble(dict, "isle:Frame Delta", m_frameDelta));
	m_frameDelta = static_cast<int>(iniparser_getdouble(dict, "isle:Frame Delta", m_frameDelta));
	m_msaaSamples = iniparser_getint(dict, "isle:MSAA", m_msaaSamples);
	m_anisotropic = iniparser_getdouble(dict, "isle:Anisotropic", m_anisotropic);
	m_lightingModel = iniparser_getint(dict, "isle:Lighting Model", m_lightingModel);
	m_renderStyle = iniparser_getint(dict, "isle:Render Style", m_renderStyle);
	m_activeInBackground = iniparser_getboolean(dict, "isle:Active in Background", m_activeInBackground);

	const char* deviceId = iniparser_getstring(dict, "isle:3D Device ID", NULL);
	if (deviceId != NULL) {
		m_deviceId = SDL_strdup(deviceId);
	}

#ifdef EXTENSIONS
	for (const char* key : Extensions::availableExtensions) {
		if (iniparser_getboolean(dict, key, 0)) {
			std::vector<const char*> extensionKeys;
			const char* section = SDL_strchr(key, ':') + 1;
			extensionKeys.resize(iniparser_getsecnkeys(dict, section));
			iniparser_getseckeys(dict, section, extensionKeys.data());

			std::map<std::string, std::string> extensionDict;
			for (const char* key : extensionKeys) {
				extensionDict[key] = iniparser_getstring(dict, key, NULL);
			}

			Extensions::Enable(key, std::move(extensionDict));
		}
	}
#endif

	iniparser_freedict(dict);

	[](auto path) {
		if constexpr (std::is_same_v<decltype(path), char*>) {
			SDL_free(path);
		}
	}(prefPath);
	return true;
}

// FUNCTION: ISLE 0x402c20
inline bool IsleApp::Tick()
{
	// GLOBAL: ISLE 0x4101c0
	static MxLong g_lastFrameTime = 0;

	// GLOBAL: ISLE 0x4101bc
	static MxS32 g_startupDelay = 1;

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

	if (m_frameDelta + g_lastFrameTime >= currentTime) {
		SDL_Delay(1);
		return true;
	}

	if (!Lego()->IsPaused()) {
		TickleManager()->Tickle();
	}
	g_lastFrameTime = currentTime;

	if (g_startupDelay == 0) {
		return true;
	}

	g_startupDelay--;
	if (g_startupDelay != 0) {
		return true;
	}

	LegoOmni::GetInstance()->CreateBackgroundAudio();
	BackgroundAudioManager()->Enable(m_useMusic);

	MxStreamController* stream = Streamer()->Open("\\lego\\scripts\\isle\\isle", MxStreamer::e_diskStream);
	MxDSAction ds;

	if (!stream) {
		stream = Streamer()->Open("\\lego\\scripts\\nocd", MxStreamer::e_diskStream);
		if (!stream) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to open NOCD.si: Streamer failed to load");
#ifdef __EMSCRIPTEN__
			SDL_strlcpy(
				g_startupError,
				"\"LEGO® Island\" failed to start.\nThe game data could not be downloaded. Please check your internet "
				"connection and reload the page.",
				sizeof(g_startupError)
			);
#endif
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

	return true;
}

// FUNCTION: ISLE 0x402e80
void IsleApp::SetupCursor(Cursor p_cursor)
{
	switch (p_cursor) {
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

SDL_AppResult IsleApp::ParseArguments(int argc, char** argv)
{
	for (int i = 1, consumed; i < argc; i += consumed) {
		consumed = -1;

		if (strcmp(argv[i], "--ini") == 0 && i + 1 < argc) {
			m_iniPath = argv[i + 1];
			consumed = 2;
		}
		else if (strcmp(argv[i], "--help") == 0) {
			DisplayArgumentHelp(argv[0]);
			return SDL_APP_SUCCESS;
		}
		if (consumed <= 0) {
			SDL_Log("Invalid argument(s): %s", argv[i]);
			DisplayArgumentHelp(argv[0]);
			return SDL_APP_FAILURE;
		}
	}

	return SDL_APP_CONTINUE;
}

void IsleApp::DisplayArgumentHelp(const char* p_execName)
{
	SDL_Log("Usage: %s [options]", p_execName);
	SDL_Log("Options:");
	SDL_Log("	--ini <path>		Set custom path to .ini config");
	SDL_Log("	--help			Show this help message");
}

MxResult IsleApp::VerifyFilesystem()
{
#ifdef __EMSCRIPTEN__
	Emscripten_SetupFilesystem();
#else
	for (const char* file : g_files) {
		const char* searchPaths[] = {".", m_hdPath, m_cdPath};
		bool found = false;
		MxString attempts;

		for (const char* base : searchPaths) {
			MxString path(base);
			path += file;
			path.MapPathToFilesystem();

			if (SDL_GetPathInfo(path.GetData(), NULL)) {
				found = true;
				break;
			}

			attempts += "\n";
			attempts += path.GetData();
			attempts += " (";
			attempts += SDL_GetError();
			attempts += ")";
		}

		if (!found) {
#ifdef ANDROID
			if (Android_TryImportGameFiles(reinterpret_cast<SDL_Window*>(m_windowHandle), m_iniPath, &m_hdPath)) {
				MxOmni::SetHD(m_hdPath);
				MxOmni::SetCD(m_cdPath);
				return VerifyFilesystem();
			}
#endif
#ifdef IOS
			if (IOS_TryImportGameFiles(reinterpret_cast<SDL_Window*>(m_windowHandle), m_hdPath)) {
				MxOmni::SetHD(m_hdPath);
				MxOmni::SetCD(m_cdPath);
				return VerifyFilesystem();
			}
#endif

			char buffer[1024];
			SDL_snprintf(
				buffer,
				sizeof(buffer),
				"\"LEGO® Island\" failed to start.\nPlease make sure the file %s is located in either diskpath or "
				"cdpath.%s",
				file,
				attempts.GetData()
			);

			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", buffer);
			SDL_strlcpy(g_startupError, buffer, sizeof(g_startupError));
			return FAILURE;
		}
	}
#endif

	return SUCCESS;
}

void IsleApp::DetectGameVersion()
{
	const char* file = "/lego/scripts/infocntr/infomain.si";
	SDL_PathInfo info;
	bool success = false;

	MxString path = MxString(m_hdPath) + file;
	path.MapPathToFilesystem();
	if (!(success = SDL_GetPathInfo(path.GetData(), &info))) {
		path = MxString(m_cdPath) + file;
		path.MapPathToFilesystem();
		success = SDL_GetPathInfo(path.GetData(), &info);
	}

	assert(success);

	// File sizes of INFOMAIN.SI in English 1.0 and Japanese 1.0
	Lego()->SetVersion10(info.size == 58130432 || info.size == 57737216);

	if (Lego()->IsVersion10()) {
		SDL_Log("Detected game version 1.0");
		SDL_SetWindowTitle(reinterpret_cast<SDL_Window*>(m_windowHandle), "Lego Island");
	}
	else {
		SDL_Log("Detected game version 1.1");
	}
}

IDirect3DRMMiniwinDevice* GetD3DRMMiniwinDevice()
{
	LegoVideoManager* videoManager = LegoOmni::GetInstance()->GetVideoManager();
	if (!videoManager) {
		return nullptr;
	}
	Lego3DManager* lego3DManager = videoManager->Get3DManager();
	if (!lego3DManager) {
		return nullptr;
	}
	Lego3DView* lego3DView = lego3DManager->GetLego3DView();
	if (!lego3DView) {
		return nullptr;
	}
	Tgl::Device* tglDevice = lego3DView->GetDevice();
	if (!tglDevice) {
		return nullptr;
	}
	IDirect3DRMDevice2* d3drmdev = *(IDirect3DRMDevice2**) tglDevice->ImplementationDataPtr();
	if (!d3drmdev) {
		return nullptr;
	}
	IDirect3DRMMiniwinDevice* d3drmMiniwinDev = nullptr;
	if (!SUCCEEDED(d3drmdev->QueryInterface(IID_IDirect3DRMMiniwinDevice, (void**) &d3drmMiniwinDev))) {
		return nullptr;
	}
	return d3drmMiniwinDev;
}

void IsleApp::MoveVirtualMouseViaJoystick()
{
	// Cursor sensitivity is expressed in pixels per 60 Hz frame
	static Uint64 g_lastMoveTime = 0;
	Uint64 now = SDL_GetTicksNS();
	float frames = 1.0f;
	if (g_lastMoveTime != 0) {
		frames = SDL_min((float) (now - g_lastMoveTime), SDL_NS_PER_SECOND / 10.0f) * (60.0f / SDL_NS_PER_SECOND);
	}
	g_lastMoveTime = now;

	float dpadX = 0.0f;
	float dpadY = 0.0f;

#ifndef __3DS__
	if (g_dpadLeft) {
		dpadX -= m_cursorSensitivity;
	}
	if (g_dpadRight) {
		dpadX += m_cursorSensitivity;
	}
	if (g_dpadUp) {
		dpadY -= m_cursorSensitivity;
	}
	if (g_dpadDown) {
		dpadY += m_cursorSensitivity;
	}
#endif

	// Use joystick axis if non-zero, else fall back to dpad
	float moveX = ((g_lastJoystickMouseX != 0) ? g_lastJoystickMouseX : dpadX) * frames;
	float moveY = ((g_lastJoystickMouseY != 0) ? g_lastJoystickMouseY : dpadY) * frames;

	if (moveX != 0 || moveY != 0) {
		g_mousemoved = TRUE;

		g_lastMouseX = SDL_clamp(g_lastMouseX + moveX, 0, g_targetWidth);
		g_lastMouseY = SDL_clamp(g_lastMouseY + moveY, 0, g_targetHeight);

		if (InputManager()) {
			InputManager()->QueueEvent(
				c_notificationMouseMove,
				g_mousedown ? LegoEventNotificationParam::c_lButtonState : 0,
				g_lastMouseX,
				g_lastMouseY,
				0
			);
		}

		SDL_HideCursor();
		g_isle->SetDrawCursor(TRUE);
		if (VideoManager()) {
			VideoManager()->SetCursorBitmap(m_cursorCurrentBitmap);
			VideoManager()->MoveCursor(Min((MxS32) g_lastMouseX, 639), Min((MxS32) g_lastMouseY, 479));
		}
		IDirect3DRMMiniwinDevice* device = GetD3DRMMiniwinDevice();
		if (device) {
			Sint32 x, y;
			device->ConvertRenderToWindowCoordinates(g_lastMouseX, g_lastMouseY, x, y);
			g_mouseWarped = TRUE;
			SDL_WarpMouseInWindow(window, x, y);
		}
	}
}

void IsleApp::DetectDoubleTap(const SDL_TouchFingerEvent& p_event)
{
	typedef std::pair<Uint64, std::array<float, 2>> LastTap;

	const MxU32 doubleTapMs = 500;
	const float doubleTapDist = 0.001;
	static LastTap lastTap = {0, {0, 0}};

	LastTap currentTap = {p_event.timestamp, {p_event.x, p_event.y}};
	if (SDL_NS_TO_MS(currentTap.first - lastTap.first) < doubleTapMs &&
		DISTSQRD2(currentTap.second, lastTap.second) < doubleTapDist) {

		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_SPACE);
		}

		lastTap = {0, {0, 0}};
	}
	else {
		lastTap = currentTap;
	}
}
