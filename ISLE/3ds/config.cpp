#include "config.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <iniparser.h>
#include <miniwin/windows.h>

#include <miniwin/miniwindevice.h>

void N3DS_SetupDefaultConfigOverrides(dictionary* p_dictionary)
{
	SDL_Log("Overriding default config for 3DS");

	// We are currently not bundling the assets into romfs.
	// User must place assets in sdmc:/3ds/isle where
	// sdmc:/3ds/isle/LEGO/SCRIPTS/CREDITS.si exists, for example.
	iniparser_set(p_dictionary, "isle:diskpath", "sdmc:/3ds/isle/LEGO/disk");
	iniparser_set(p_dictionary, "isle:cdpath", "sdmc:/3ds/isle");

	// TODO: Save path: can we use libctru FS save data functions? Would be neat, especially for CIA install
	// Extra / at the end causes some issues
	iniparser_set(p_dictionary, "isle:savepath", "sdmc:/3ds/isle");

	iniparser_set(p_dictionary, "isle:Top Screen", "true");
}

void N3DS_ApplyConfig(dictionary* p_dictionary)
{
	SDL_SetBooleanProperty(
		SDL_GetGlobalProperties(),
		MINIWIN_PROP_N3DS_TOP_SCREEN_BOOLEAN,
		iniparser_getboolean(p_dictionary, "isle:Top Screen", true)
	);
}
