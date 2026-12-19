#include "platform.h"

#include "../vita/config.h"
#include "../vita/messagebox.h"
#include "../isleapp.h"

#include <psp2/appmgr.h>
#include <psp2/apputil.h>
#include <psp2/kernel/clib.h>
#include <string.h>

class VitaPlatform : public IslePlatform {
public:
	void PreWindowInit(IsleApp* p_app) override
	{
		SceAppUtilInitParam appUtilInitParam = {0};
		SceAppUtilBootParam appUtilBootParam = {0};
		sceAppUtilInit(&appUtilInitParam, &appUtilBootParam);
		SceAppUtilAppEventParam eventParam = {0};
		sceAppUtilReceiveAppEvent(&eventParam);
		if (eventParam.type == 0x05) {
			p_app->LoadConfig();
			char buffer[2048];
			sceAppUtilAppEventParseLiveArea(&eventParam, buffer);
			if (strstr(buffer, "-config")) {
				sceClibPrintf("Loading Config App.\n");
				sceAppMgrLoadExec("app0:/isle-config.self", NULL, NULL);
			}
		}
	}

	void WriteDefaultConfig(_dictionary_* p_dictionary) override { VITA_SetupDefaultConfigOverrides(p_dictionary); }

	bool FilterEvent(const SDL_Event* p_event) override
	{
		// reject back touch panel
		switch (p_event->type) {
		case SDL_EVENT_FINGER_MOTION:
		case SDL_EVENT_FINGER_DOWN:
		case SDL_EVENT_FINGER_UP:
		case SDL_EVENT_FINGER_CANCELED:
			if (p_event->tfinger.touchID == 2) {
				return false;
			}
		}

		return true;
	}

	bool ShowMessageBox(SDL_MessageBoxFlags p_flags, const char* p_title, const char* p_message, SDL_Window* p_window)
		override
	{
		return Vita_ShowSimpleMessageBox(p_flags, p_title, p_message, p_window);
	}

	// Start: conflicts with screenshot button combination
	InputProfile GetInputProfile() override { return {false, false, true, false}; }
};

IslePlatform* Platform()
{
	static VitaPlatform g_platform;
	return &g_platform;
}
