#ifndef ISLEAPP_H
#define ISLEAPP_H

#include "cursor.h"
#include "legoinputdevices.h"
#include "mxtransitionmanager.h"
#include "mxtypes.h"
#include "mxvideoparam.h"

#include <SDL3/SDL.h>
#ifdef EXTENSIONS
#include <map>
#include <string>
#endif
#ifdef MINIWIN
#include "miniwin/windows.h"
#else
#include <windows.h>
#endif

// SIZE 0x8c
class IsleApp {
public:
	IsleApp();
	~IsleApp();

	void Close();

	BOOL SetupLegoOmni();
	void SetupVideoFlags(
		BOOL fullScreen,
		BOOL flipSurfaces,
		BOOL backBuffers,
		BOOL using8bit,
		BOOL using16bit,
		BOOL param_6,
		BOOL param_7,
		BOOL wideViewAngle,
		char* deviceId
	);
	MxResult SetupWindow();

	bool LoadConfig();
	bool Tick(BOOL sleepIfNotNextFrame);
	void SetupCursor(WPARAM wParam);

	HWND GetWindowHandle() { return m_windowHandle; }
	MxLong GetFrameDelta() { return m_frameDelta; }
	BOOL GetFullScreen() { return m_fullScreen; }
	SDL_Cursor* GetCursorCurrent() { return m_cursorCurrent; }
	SDL_Cursor* GetCursorBusy() { return m_cursorBusy; }
	SDL_Cursor* GetCursorNo() { return m_cursorNo; }
	BOOL GetDrawCursor() { return m_drawCursor; }

	void SetWindowActive(BOOL p_windowActive) { m_windowActive = p_windowActive; }

	BOOL GetGameStarted() { return m_gameStarted; }
	const CursorBitmap* GetCursorCurrentBitmap() { return m_cursorCurrentBitmap; }
	MxFloat GetCursorSensitivity() { return m_cursorSensitivity; }
	LegoInputDevices::TouchScheme GetTouchScheme() { return m_touchScheme; }
	MxBool GetHaptic() { return m_haptic; }
	MxBool GetActiveInBackground() { return m_activeInBackground; }
	const char* GetIniPath() { return m_iniPath; }

	void SetGameStarted(BOOL p_gameStarted) { m_gameStarted = p_gameStarted; }
	void SetDrawCursor(BOOL p_drawCursor) { m_drawCursor = p_drawCursor; }
	void SetIniPath(const char* p_iniPath) { m_iniPath = p_iniPath; }

	MxResult VerifyFilesystem();
	void DetectGameVersion();
	SDL_Cursor* CreateGameCursor(
		const CursorBitmap* p_bitmap,
		int p_hotX,
		int p_hotY,
		SDL_SystemCursor p_systemCursor,
		float p_scale
	);
	void UpdateCursorScale(float p_scale);

private:
	struct Config;

	LPSTR m_hdPath;              // 0x00
	LPSTR m_cdPath;              // 0x04
	LPSTR m_deviceId;            // 0x08
	LPSTR m_savePath;            // 0x0c
	BOOL m_fullScreen;           // 0x10
	BOOL m_flipSurfaces;         // 0x14
	BOOL m_backBuffersInVram;    // 0x18
	BOOL m_using8bit;            // 0x1c
	BOOL m_using16bit;           // 0x20
	BOOL m_hasLightSupport;      // 0x24
	BOOL m_use3dSound;           // 0x28
	BOOL m_useMusic;             // 0x2c
	BOOL m_useJoystick;          // 0x30
	int m_joystickIndex;         // 0x34
	BOOL m_wideViewAngle;        // 0x38
	int m_islandQuality;         // 0x3c
	int m_islandTexture;         // 0x40
	BOOL m_gameStarted;          // 0x44
	MxLong m_frameDelta;         // 0x48
	MxVideoParam m_videoParam;   // 0x4c
	BOOL m_windowActive;         // 0x70
	HWND m_windowHandle;         // 0x74
	BOOL m_drawCursor;           // 0x78
	SDL_Cursor* m_cursorArrow;   // 0x7c
	SDL_Cursor* m_cursorBusy;    // 0x80
	SDL_Cursor* m_cursorNo;      // 0x84
	SDL_Cursor* m_cursorCurrent; // 0x88

	const CursorBitmap* m_cursorArrowBitmap = NULL;
	const CursorBitmap* m_cursorBusyBitmap = NULL;
	const CursorBitmap* m_cursorNoBitmap = NULL;
	const CursorBitmap* m_cursorCurrentBitmap = NULL;
	char* m_mediaPath = NULL;
	const char* m_iniPath = NULL;
	MxFloat m_cursorSensitivity = 4;
	MxFloat m_maxLod;
	MxU32 m_maxAllowedExtras;
	MxTransitionManager::TransitionType m_transitionType = MxTransitionManager::e_mosaic;
	LegoInputDevices::TouchScheme m_touchScheme = LegoInputDevices::e_gamepad;
	MxBool m_haptic = TRUE;
	MxBool m_wasd = FALSE;
	MxS32 m_xRes;
	MxS32 m_yRes;
	MxS32 m_exclusiveXRes;
	MxS32 m_exclusiveYRes;
	MxFloat m_exclusiveFrameRate = 60.0f;
	MxFloat m_frameRate = 100.0f;
	MxBool m_exclusiveFullScreen = FALSE;
	MxU32 m_msaaSamples = 0;
	MxFloat m_anisotropic = 16.0f;
	MxU32 m_lightingModel = 0;
	MxU32 m_renderStyle = 0;
	MxBool m_activeInBackground = FALSE;
	MxBool m_systemCursors = FALSE;
};

extern IsleApp* g_isle;
extern unsigned char g_mousedown;
extern unsigned char g_mousemoved;
extern BOOL g_closed;
extern BOOL g_rmDisabled;
extern int g_targetWidth;
extern int g_targetHeight;
extern BOOL g_reqEnableRMDevice;
extern SDL_Window* window;
extern char g_startupError[1024];

#ifdef EXTENSIONS
extern std::map<std::string, std::string> g_kioskOptions;
extern bool g_kioskLaunch;
#endif

#endif // ISLEAPP_H
