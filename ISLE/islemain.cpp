#include "isleapp.h"
#include "isleinput.h"
#include "legogamestate.h"
#include "legoinputdevices.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legoutils.h"
#include "legovideomanager.h"
#include "misc.h"
#include "mxdsaction.h"
#include "mxmisc.h"
#include "mxticklemanager.h"
#include "mxtimer.h"
#include "mxutilities.h"
#include "platform/platform.h"

#include <extensions/kiosk.h>
#include <extensions/thirdpersoncamera.h>

#define SDL_MAIN_USE_CALLBACKS
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_revision.h>

char g_startupError[1024] = "";

#ifdef EXTENSIONS
std::map<std::string, std::string> g_kioskOptions;
bool g_kioskLaunch = false;
static bool IsKioskLaunch(int argc, char** argv);
#endif

static void ShowFatalError(const char* p_message)
{
	if (g_isle) {
		MxOmni::DestroyInstance();
		delete g_isle;
		g_isle = NULL;
	}
	if (window) {
		Platform()->Shutdown();
		SDL_DestroyWindow(window);
		window = NULL;
	}
#ifdef EXTENSIONS
	if (g_kioskLaunch || Extensions::KioskExt::IsEnabled()) {
		SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", p_message);
		return;
	}
#endif
	Platform()->ShowMessageBox(SDL_MESSAGEBOX_ERROR, "LEGO® Island Error", p_message, NULL);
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

static void DisplayArgumentHelp(const char* p_execName)
{
	SDL_Log("Usage: %s [options]", p_execName);
	SDL_Log("Options:");
	SDL_Log("	--ini <path>		Set custom path to .ini config");
#ifdef EXTENSIONS
	SDL_Log("	--scenario <id>		Run a bounded kiosk scenario (see --list-scenarios)");
	SDL_Log("	--time-limit <s>	Kiosk play time limit in seconds (0 = none)");
	SDL_Log("	--idle-timeout <s>	End the kiosk scenario after this many idle seconds (0 = none)");
	SDL_Log("	--laps <n>		Race laps in kiosk race scenarios");
	SDL_Log("	--build-time <s>	Seconds of building before the kiosk places the remaining parts (0 = never)");
	SDL_Log("	--wait-for-start	Hold the kiosk scenario until the page starts it, or Enter, Space or a click");
	SDL_Log("	--list-scenarios	List kiosk scenarios");
#endif
	SDL_Log("	--help			Show this help message");
}

static SDL_AppResult ParseArguments(int argc, char** argv)
{
	for (int i = 1, consumed; i < argc; i += consumed) {
		consumed = -1;

		if (strcmp(argv[i], "--ini") == 0 && i + 1 < argc) {
			g_isle->SetIniPath(argv[i + 1]);
			consumed = 2;
		}
		else if (strcmp(argv[i], "--help") == 0) {
			DisplayArgumentHelp(argv[0]);
			return SDL_APP_SUCCESS;
		}
#ifdef EXTENSIONS
		else if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) {
			g_kioskOptions["kiosk:scenario"] = argv[i + 1];
			if (!Extensions::KioskExt::IsKnownScenario(argv[i + 1])) {
				SDL_Log("Unknown scenario: %s", argv[i + 1]);
				Extensions::KioskExt::ListScenarios();
				return SDL_APP_FAILURE;
			}

			consumed = 2;
		}
		else if (strcmp(argv[i], "--time-limit") == 0 && i + 1 < argc) {
			g_kioskOptions["kiosk:time limit"] = argv[i + 1];
			if (!Extensions::KioskExt::IsValidNumber("--time-limit", argv[i + 1], 0, 86400)) {
				return SDL_APP_FAILURE;
			}

			consumed = 2;
		}
		else if (strcmp(argv[i], "--idle-timeout") == 0 && i + 1 < argc) {
			g_kioskOptions["kiosk:idle timeout"] = argv[i + 1];
			if (!Extensions::KioskExt::IsValidNumber("--idle-timeout", argv[i + 1], 0, 86400)) {
				return SDL_APP_FAILURE;
			}

			consumed = 2;
		}
		else if (strcmp(argv[i], "--laps") == 0 && i + 1 < argc) {
			g_kioskOptions["kiosk:laps"] = argv[i + 1];
			if (!Extensions::KioskExt::IsValidNumber("--laps", argv[i + 1], 1, 9)) {
				return SDL_APP_FAILURE;
			}

			consumed = 2;
		}
		else if (strcmp(argv[i], "--build-time") == 0 && i + 1 < argc) {
			g_kioskOptions["kiosk:build time"] = argv[i + 1];
			if (!Extensions::KioskExt::IsValidNumber("--build-time", argv[i + 1], 0, 86400)) {
				return SDL_APP_FAILURE;
			}

			consumed = 2;
		}
		else if (strcmp(argv[i], "--wait-for-start") == 0) {
			g_kioskOptions["kiosk:wait for start"] = "true";
			consumed = 1;
		}
		else if (strcmp(argv[i], "--list-scenarios") == 0) {
			Extensions::KioskExt::ListScenarios();
			return SDL_APP_SUCCESS;
		}
#endif
		if (consumed <= 0) {
			SDL_Log("Invalid argument(s): %s", argv[i]);
			DisplayArgumentHelp(argv[0]);
			return SDL_APP_FAILURE;
		}
	}

	return SDL_APP_CONTINUE;
}

static void CloseIsle()
{
	if (!g_closed) {
		FinishLoadingWorlds();
		delete g_isle;
		g_isle = NULL;
		g_closed = TRUE;
	}
}

static void HandleWindowMessage(UINT p_message, WPARAM p_wParam, LPARAM p_lParam)
{
	switch (p_message) {
	case WM_ISLE_SETCURSOR:
		g_isle->SetupCursor(p_wParam);
		break;
	case WM_TIMER:
		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationTimer, (MxU8) p_wParam, 0, 0, 0);
		}
		break;
	case WM_CLOSE:
		CloseIsle();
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

static void HandleFocusGained()
{
	if (!g_isle->GetActiveInBackground()) {
		g_isle->SetWindowActive(TRUE);
		Lego()->Resume();
	}
}

static void HandleFocusLost()
{
	if (!g_isle->GetActiveInBackground() && g_isle->GetGameStarted()) {
		g_isle->SetWindowActive(FALSE);
		Lego()->Pause();
		Platform()->OnFocusLost();
	}
}

static void HandlePresenterProgress(MxDSAction* p_action, MxPresenter::TickleState p_state)
{
	if (!g_isle->GetGameStarted()) {
		Platform()->OnPresenterProgress(p_action, p_state);
	}

	if (!g_isle->GetGameStarted() && p_action && p_state == MxPresenter::e_ready &&
		!SDL_strncmp(p_action->GetObjectName(), "Lego_Smk", 8)) {
		g_isle->SetGameStarted(TRUE);
		Platform()->OnGameStarted((SDL_Window*) g_isle->GetWindowHandle());
		SDL_Log("Game started");
	}
}

static void Rumble(float p_strength, float p_lowFrequencyRumble, float p_highFrequencyRumble, MxU32 p_milliseconds)
{
	if (g_isle->GetHaptic() &&
		!InputDevices()->HandleRumbleEvent(p_strength, p_lowFrequencyRumble, p_highFrequencyRumble, p_milliseconds)) {
		Platform()->Rumble(p_lowFrequencyRumble, p_highFrequencyRumble, p_milliseconds);
	}
}

static void HandleGameEvent(MxS32 p_event, void* p_data)
{
	switch (p_event) {
	case e_hitActor:
		Rumble(0.5f, 0.5f, 0.5f, 700);
		break;
	case e_skeletonKick:
		Rumble(0.8f, 0.8f, 0.8f, 2500);
		break;
	case e_raceFinished:
	case e_goodEnding:
	case e_badEnding:
		Rumble(1.0f, 1.0f, 1.0f, 3000);
		break;
	}

	Platform()->OnGameEvent(p_event, p_data);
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

#ifdef EXTENSIONS
	g_kioskLaunch = IsKioskLaunch(argc, argv);
#endif

	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

	SDL_InitFlags initFlags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD | SDL_INIT_HAPTIC;
	Platform()->PreInit(initFlags);

	if (!SDL_Init(initFlags)) {
		char buffer[256];
		SDL_snprintf(
			buffer,
			sizeof(buffer),
			"\"LEGO® Island\" failed to start.\nPlease quit all other applications and try again.\nSDL error: %s",
			SDL_GetError()
		);
#ifdef EXTENSIONS
		if (g_kioskLaunch) {
			SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", buffer);
			return SDL_APP_FAILURE;
		}
#endif
		Platform()->ShowMessageBox(SDL_MESSAGEBOX_ERROR, "LEGO® Island Error", buffer, NULL);
		return SDL_APP_FAILURE;
	}

	// [library:window]
	// Original game checks for an existing instance here.
	// We don't really need that.

	// Create global app instance
	g_isle = new IsleApp();

	Platform()->PreWindowInit(g_isle);

	switch (ParseArguments(argc, argv)) {
	case SDL_APP_FAILURE:
#ifdef EXTENSIONS
		if (g_kioskLaunch) {
			return SDL_APP_FAILURE;
		}
#endif
		Platform()->ShowMessageBox(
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

	Platform()->OnStartup();
	return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate)
{
	IslePlatform::FrameLock lock;

	if (g_closed) {
		return SDL_APP_SUCCESS;
	}

	if (!g_isle->Tick(TRUE)) {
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
			if (!g_isle->Tick(TRUE)) {
				ShowStartupError();
				return SDL_APP_FAILURE;
			}
		}

		if (g_mousemoved) {
			g_mousemoved = FALSE;
		}

		IsleInput::MoveVirtualMouseViaJoystick();
	}

	return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event)
{
	if (!Platform()->AcceptEvent(event)) {
		return SDL_APP_CONTINUE;
	}

	IslePlatform::FrameLock lock;

	if (!g_isle) {
		return SDL_APP_CONTINUE;
	}

#ifdef EXTENSIONS
	if (Extensions::KioskExt::FilterSDLEvent(event)) {
		return SDL_APP_CONTINUE;
	}
#endif

	if (InputManager()) {
		InputDevices()->UpdateLastInputMethod(event);
	}

	IsleInput::ConvertEventToRenderCoordinates(event);

	if (!Platform()->FilterEvent(event)) {
		return SDL_APP_CONTINUE;
	}

	switch (event->type) {
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
		HandleFocusGained();
		break;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		HandleFocusLost();
		break;
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
	case SDL_EVENT_QUIT:
		CloseIsle();
		break;
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
		if (g_isle) {
			g_isle->UpdateCursorScale(SDL_GetWindowDisplayScale(window));
		}
		break;
	case SDL_EVENT_KEY_DOWN:
		IsleInput::HandleKeyDown(event->key);
		break;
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
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		IsleInput::HandleGamepadButtonDown(event->gbutton);
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		IsleInput::HandleGamepadButtonUp(event->gbutton);
		break;
	case SDL_EVENT_GAMEPAD_AXIS_MOTION:
		IsleInput::HandleGamepadAxisMotion(event->gaxis);
		break;
	case SDL_EVENT_MOUSE_MOTION:
		IsleInput::HandleMouseMotion(event->motion);
		break;
	case SDL_EVENT_FINGER_MOTION:
		IsleInput::HandleFingerMotion(event);
		break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		IsleInput::HandleMouseButtonDown(event->button);
		break;
	case SDL_EVENT_FINGER_DOWN:
		IsleInput::HandleFingerDown(event);
		break;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		IsleInput::HandleMouseButtonUp(event->button);
		break;
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		IsleInput::HandleFingerUp(event);
		break;
	}

#ifdef MINIWIN
	MSG msg;
	if (Miniwin_TranslateEvent(event, &msg)) {
		HandleWindowMessage(msg.message, msg.wParam, msg.lParam);
	}
	else
#endif
		if (event->user.type == g_legoSdlEvents.m_presenterProgress) {
		HandlePresenterProgress(
			static_cast<MxDSAction*>(event->user.data1),
			static_cast<MxPresenter::TickleState>(event->user.code)
		);
	}
	else if (event->user.type == g_legoSdlEvents.m_gameEvent) {
		HandleGameEvent(event->user.code, event->user.data1);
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
		Platform()->Shutdown();
		SDL_DestroyWindow(window);
		window = NULL;
	}

	SDL_Quit();
}

#ifdef EXTENSIONS
static bool IsKioskLaunch(int argc, char** argv)
{
	const char* switches[] =
		{"--scenario", "--time-limit", "--idle-timeout", "--laps", "--build-time", "--wait-for-start"};
	for (int i = 1; i < argc; i++) {
		for (const char* option : switches) {
			if (!SDL_strcmp(argv[i], option)) {
				return true;
			}
		}
	}

	return false;
}
#endif
