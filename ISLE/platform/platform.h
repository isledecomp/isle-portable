#ifndef ISLE_PLATFORM_H
#define ISLE_PLATFORM_H

#include "mxpresenter.h"
#include "mxtypes.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

struct _dictionary_;
class IsleApp;
class MxDSAction;

class IslePlatform {
public:
	struct Defaults {
		MxS32 m_drawCursor;
		MxS32 m_islandQuality;
		MxFloat m_maxLod;
		MxS32 m_xRes;
		MxS32 m_yRes;
	};

	struct InputProfile {
		bool m_startIsPause;
		bool m_leftStickMovesCursor;
		bool m_dpadMovesCursor;
		bool m_drawCursorOnly;
	};

	class FrameLock {
	public:
		FrameLock();
		~FrameLock();
	};

	virtual ~IslePlatform() = default;

	virtual void PreInit(SDL_InitFlags& p_flags) {}
	virtual void SetDefaults(Defaults& p_defaults) {}
	virtual void PreWindowInit(IsleApp* p_app) {}
	virtual char* GetPrefPath();
	virtual const char* ResolveIniPath(const char* p_iniPath) { return p_iniPath; }
	virtual bool FallBackToDefaultIni() { return false; }
	virtual void WriteDefaultConfig(_dictionary_* p_dictionary) {}
	virtual void ApplyConfig(_dictionary_* p_dictionary) {}
	virtual bool SetupFilesystem() { return false; }
	virtual bool TryImportGameFiles(SDL_Window* p_window, const char* p_iniPath, char** p_hdPath) { return false; }
	virtual void SetWindowProperties(SDL_PropertiesID p_props);
	virtual bool OnWindowCreated(SDL_Window* p_window) { return false; }
	virtual void OnStartup() {}
	virtual bool AcceptEvent(const SDL_Event* p_event) { return true; }
	virtual void ConvertEventToRenderCoordinates(SDL_Event* p_event) {}
	virtual bool FilterEvent(const SDL_Event* p_event) { return true; }
	virtual bool MapTouchPoint(const SDL_Event* p_event, float& p_x, float& p_y) { return true; }
	virtual void OnFocusLost() {}
	virtual void Rumble(float p_lowFrequencyRumble, float p_highFrequencyRumble, MxU32 p_milliseconds) {}
	virtual void OnGameEvent(MxS32 p_event, void* p_data) {}
	virtual void OnPresenterProgress(MxDSAction* p_action, MxPresenter::TickleState p_tickleState) {}
	virtual void OnGameStarted(SDL_Window* p_window) {}
	virtual const char* GetDataErrorMessage() { return NULL; }
	virtual void Lock() {}
	virtual void Unlock() {}
	virtual bool ShowMessageBox(
		SDL_MessageBoxFlags p_flags,
		const char* p_title,
		const char* p_message,
		SDL_Window* p_window
	);
	virtual void Shutdown() {}
	virtual InputProfile GetInputProfile() { return {true, false, true, false}; }
};

IslePlatform* Platform();

#endif // ISLE_PLATFORM_H
