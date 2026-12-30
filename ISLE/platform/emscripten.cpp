#include "platform.h"

#include "../emscripten/audio.h"
#include "../emscripten/config.h"
#include "../emscripten/events.h"
#include "../emscripten/filesystem.h"
#include "../emscripten/haptic.h"
#include "../emscripten/messagebox.h"
#include "../emscripten/window.h"
#include "../isleapp.h"
#include "legogamestate.h"
#include "legoutils.h"
#include "misc.h"

#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_timer.h>
#include <emscripten/html5.h>
#include <emscripten/threading.h>

static SDL_Mutex* g_gameStateMutex = NULL;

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

class EmscriptenPlatform : public IslePlatform {
public:
	void PreWindowInit(IsleApp* p_app) override { SDL_SetEventEnabled(SDL_EVENT_PINCH_UPDATE, false); }

	const char* ResolveIniPath(const char* p_iniPath) override
	{
		if (p_iniPath && !Emscripten_SetupConfig(p_iniPath)) {
			return NULL;
		}

		return p_iniPath;
	}

	bool FallBackToDefaultIni() override { return true; }

	void ApplyConfig(_dictionary_* p_dictionary) override { Emscripten_SetupDefaultConfigOverrides(p_dictionary); }

	bool SetupFilesystem() override
	{
		Emscripten_SetupFilesystem();
		return true;
	}

	void SetWindowProperties(SDL_PropertiesID p_props) override {}

	bool OnWindowCreated(SDL_Window* p_window) override
	{
		// Force correct window size since SDL3 may have picked up CSS dimensions
		SDL_SetWindowSize(p_window, g_targetWidth, g_targetHeight);
		return false;
	}

	void OnStartup() override
	{
		g_gameStateMutex = SDL_CreateMutex();
		Emscripten_SetupTrail();
		emscripten_set_beforeunload_callback(NULL, NULL);
		emscripten_set_beforeunload_callback(NULL, [](int, const void*, void*) -> const char* {
			if (g_isle && g_isle->GetGameStarted()) {
				SaveOnTerminate();
			}

			return NULL;
		});
	}

	bool AcceptEvent(const SDL_Event* p_event) override { return !emscripten_is_main_browser_thread(); }

	void ConvertEventToRenderCoordinates(SDL_Event* p_event) override
	{
		Emscripten_ConvertEventToRenderCoordinates(p_event);
	}

	bool MapTouchPoint(const SDL_Event* p_event, float& p_x, float& p_y) override
	{
		Emscripten_ClampToRenderArea(p_x, p_y);
		return Emscripten_DidTouchStartInRenderArea(p_event);
	}

	bool FilterEvent(const SDL_Event* p_event) override
	{
		return p_event->type != SDL_EVENT_WINDOW_FOCUS_GAINED || !Emscripten_IsAudioInterrupted();
	}

	void OnFocusLost() override { GameState()->Save(0); }

	void Rumble(float p_lowFrequencyRumble, float p_highFrequencyRumble, MxU32 p_milliseconds) override
	{
		Emscripten_HandleRumbleEvent(p_lowFrequencyRumble, p_highFrequencyRumble, p_milliseconds);
	}

	void OnGameEvent(MxS32 p_event, void* p_data) override
	{
		switch (p_event) {
		case e_saveSlotWritten:
			Emscripten_SendSaveSlotWritten((MxS32) (intptr_t) p_data);
			break;
		case e_saveStateChanged:
			Emscripten_SendSaveStateChanged();
			break;
		}
	}

	void OnPresenterProgress(MxDSAction* p_action, MxPresenter::TickleState p_tickleState) override
	{
		Emscripten_SendPresenterProgress(p_action, p_tickleState);
	}

	void OnGameStarted(SDL_Window* p_window) override
	{
		Emscripten_SetupWindow(p_window);
		Emscripten_SetupAudioInterruption();
	}

	const char* GetDataErrorMessage() override
	{
		return "\"LEGO® Island\" failed to start.\nThe game data could not be downloaded. Please check your internet "
			   "connection and reload the page.";
	}

	void Lock() override { SDL_LockMutex(g_gameStateMutex); }

	void Unlock() override { SDL_UnlockMutex(g_gameStateMutex); }

	bool ShowMessageBox(SDL_MessageBoxFlags p_flags, const char* p_title, const char* p_message, SDL_Window* p_window)
		override
	{
		return Emscripten_ShowSimpleMessageBox(p_flags, p_title, p_message, p_window);
	}

	void Shutdown() override { Emscripten_ClearDroppedFiles(); }
};

IslePlatform* Platform()
{
	static EmscriptenPlatform g_platform;
	return &g_platform;
}
