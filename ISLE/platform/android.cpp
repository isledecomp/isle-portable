#include "platform.h"

#include "../android/config.h"
#include "../android/filepicker.h"
#include "mxstring.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_system.h>

class AndroidPlatform : public IslePlatform {
public:
	char* GetPrefPath() override
	{
		MxString androidPath = MxString(SDL_GetAndroidExternalStoragePath()) + "/";
		return SDL_strdup(androidPath.GetData());
	}

	void WriteDefaultConfig(_dictionary_* p_dictionary) override { Android_SetupDefaultConfigOverrides(p_dictionary); }

	bool TryImportGameFiles(SDL_Window* p_window, const char* p_iniPath, char** p_hdPath) override
	{
		return Android_TryImportGameFiles(p_window, p_iniPath, p_hdPath);
	}
};

IslePlatform* Platform()
{
	static AndroidPlatform g_platform;
	return &g_platform;
}
