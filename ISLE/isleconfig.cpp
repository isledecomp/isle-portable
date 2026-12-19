#include "isleapp.h"
#include "mxmain.h"
#include "mxstring.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <extensions/extensions.h>
#include <iniparser.h>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

#ifdef __EMSCRIPTEN__
#include "emscripten/config.h"
#include "emscripten/filesystem.h"
#endif

#ifdef __3DS__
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
#endif

#ifdef ANDROID
#include "android/config.h"
#endif

#ifdef __vita__
#include "vita/config.h"
#endif

enum {
	c_bitDepth8 = 8,
	c_bitDepth16 = 16
};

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
		SDL_snprintf(buf, sizeof(buf), "%f", m_exclusiveFrameRate);
		iniparser_set(dict, "isle:Exclusive Framerate", buf);
		iniparser_set(dict, "isle:Frame Delta", SDL_itoa(m_frameDelta, buf, 10));
		iniparser_set(dict, "isle:MSAA", SDL_itoa(m_msaaSamples, buf, 10));
		SDL_snprintf(buf, sizeof(buf), "%f", m_anisotropic);
		iniparser_set(dict, "isle:Anisotropic", buf);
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
	m_exclusiveYRes = iniparser_getint(dict, "isle:Exclusive Y Resolution", m_exclusiveYRes);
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
