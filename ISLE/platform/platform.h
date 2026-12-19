#ifndef ISLE_PLATFORM_H
#define ISLE_PLATFORM_H

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

struct _dictionary_;
class IsleApp;

class IslePlatform {
public:
	struct InputProfile {
		bool m_startIsPause;
		bool m_leftStickMovesCursor;
		bool m_dpadMovesCursor;
		bool m_drawCursorOnly;
	};

	virtual ~IslePlatform() = default;

	virtual void PreWindowInit(IsleApp* p_app) {}
	virtual char* GetPrefPath();
	virtual void WriteDefaultConfig(_dictionary_* p_dictionary) {}
	virtual void ApplyConfig(_dictionary_* p_dictionary) {}
	virtual bool TryImportGameFiles(SDL_Window* p_window, const char* p_iniPath, char** p_hdPath) { return false; }
	virtual void OnStartup() {}
	virtual bool FilterEvent(const SDL_Event* p_event) { return true; }
	virtual InputProfile GetInputProfile() { return {true, false, true, false}; }
};

IslePlatform* Platform();

#endif // ISLE_PLATFORM_H
