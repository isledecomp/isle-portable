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

struct IsleApp::Config {
	typedef void (*Accessor)(IsleApp& p_app, dictionary* p_dictionary, const char* p_key);

	struct Entry {
		const char* m_key;
		Accessor m_write;
		Accessor m_read;
	};

	template <typename T, T IsleApp::*Member>
	static void WriteBool(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		iniparser_set(p_dictionary, p_key, p_app.*Member ? "true" : "false");
	}

	template <typename T, T IsleApp::*Member>
	static void ReadBool(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		p_app.*Member = iniparser_getboolean(p_dictionary, p_key, p_app.*Member);
	}

	template <typename T, T IsleApp::*Member>
	static void WriteInt(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		char buf[32];
		iniparser_set(p_dictionary, p_key, SDL_itoa((int) (p_app.*Member), buf, 10));
	}

	template <typename T, T IsleApp::*Member>
	static void ReadInt(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		p_app.*Member = (T) iniparser_getint(p_dictionary, p_key, (int) (p_app.*Member));
	}

	template <typename T, T IsleApp::*Member>
	static void WriteFloat(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		char buf[32];
		SDL_snprintf(buf, sizeof(buf), "%f", (double) (p_app.*Member));
		iniparser_set(p_dictionary, p_key, buf);
	}

	template <typename T, T IsleApp::*Member>
	static void ReadFloat(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		p_app.*Member = (T) iniparser_getdouble(p_dictionary, p_key, p_app.*Member);
	}

	static void WriteBackBuffers(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		iniparser_set(p_dictionary, p_key, "-1");
	}

	static void ReadBackBuffers(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		MxS32 backBuffersInVRAM = iniparser_getboolean(p_dictionary, p_key, -1);
		if (backBuffersInVRAM != -1) {
			p_app.m_backBuffersInVram = !backBuffersInVRAM;
		}
	}

	static void ReadBitDepth(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		MxS32 bitDepth = iniparser_getint(p_dictionary, p_key, -1);
		if (bitDepth != -1) {
			if (bitDepth == c_bitDepth8) {
				p_app.m_using8bit = TRUE;
			}
			else if (bitDepth == c_bitDepth16) {
				p_app.m_using16bit = TRUE;
			}
		}
	}

	static void ReadFrameDelta(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		p_app.m_frameRate = (1000.0f / iniparser_getdouble(p_dictionary, p_key, p_app.m_frameDelta));
		p_app.m_frameDelta = static_cast<int>(iniparser_getdouble(p_dictionary, p_key, p_app.m_frameDelta));
	}

	static void ReadMaxAllowedExtras(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		p_app.m_maxAllowedExtras = SDL_clamp(iniparser_getint(p_dictionary, p_key, p_app.m_maxAllowedExtras), 0, 40);
	}

	static void ReadDeviceId(IsleApp& p_app, dictionary* p_dictionary, const char* p_key)
	{
		const char* deviceId = iniparser_getstring(p_dictionary, p_key, NULL);
		if (deviceId != NULL) {
			p_app.m_deviceId = SDL_strdup(deviceId);
		}
	}

	static const Entry g_entries[];

	static void WriteDefaults(IsleApp& p_app, dictionary* p_dictionary, const char* p_prefPath);
	static void Read(IsleApp& p_app, dictionary* p_dictionary, const char* p_prefPath);
};

#define CONFIG_BOOL(KEY, MEMBER)                                                                                       \
	{                                                                                                                  \
		KEY, &WriteBool<decltype(IsleApp::MEMBER), &IsleApp::MEMBER>,                                                  \
			&ReadBool<decltype(IsleApp::MEMBER), &IsleApp::MEMBER>                                                     \
	}
#define CONFIG_INT(KEY, MEMBER)                                                                                        \
	{                                                                                                                  \
		KEY, &WriteInt<decltype(IsleApp::MEMBER), &IsleApp::MEMBER>,                                                   \
			&ReadInt<decltype(IsleApp::MEMBER), &IsleApp::MEMBER>                                                      \
	}
#define CONFIG_FLOAT(KEY, MEMBER)                                                                                      \
	{                                                                                                                  \
		KEY, &WriteFloat<decltype(IsleApp::MEMBER), &IsleApp::MEMBER>,                                                 \
			&ReadFloat<decltype(IsleApp::MEMBER), &IsleApp::MEMBER>                                                    \
	}

const IsleApp::Config::Entry IsleApp::Config::g_entries[] = {
	CONFIG_BOOL("isle:Flip Surfaces", m_flipSurfaces),
	CONFIG_BOOL("isle:Full Screen", m_fullScreen),
	CONFIG_BOOL("isle:Exclusive Full Screen", m_exclusiveFullScreen),
	CONFIG_BOOL("isle:Wide View Angle", m_wideViewAngle),
	CONFIG_BOOL("isle:3DSound", m_use3dSound),
	CONFIG_BOOL("isle:Music", m_useMusic),
	CONFIG_FLOAT("isle:Cursor Sensitivity", m_cursorSensitivity),
	{"isle:Back Buffers in Video RAM", &WriteBackBuffers, &ReadBackBuffers},
	{"isle:Display Bit Depth", NULL, &ReadBitDepth},
	CONFIG_INT("isle:Island Quality", m_islandQuality),
	CONFIG_INT("isle:Island Texture", m_islandTexture),
	CONFIG_FLOAT("isle:Max LOD", m_maxLod),
	{"isle:Max Allowed Extras",
	 &WriteInt<decltype(IsleApp::m_maxAllowedExtras), &IsleApp::m_maxAllowedExtras>,
	 &ReadMaxAllowedExtras},
	CONFIG_INT("isle:Transition Type", m_transitionType),
	CONFIG_INT("isle:Touch Scheme", m_touchScheme),
	CONFIG_BOOL("isle:Haptic", m_haptic),
	CONFIG_BOOL("isle:WASD", m_wasd),
	CONFIG_INT("isle:Horizontal Resolution", m_xRes),
	CONFIG_INT("isle:Vertical Resolution", m_yRes),
	CONFIG_INT("isle:Exclusive X Resolution", m_exclusiveXRes),
	CONFIG_INT("isle:Exclusive Y Resolution", m_exclusiveYRes),
	CONFIG_FLOAT("isle:Exclusive Framerate", m_exclusiveFrameRate),
	{"isle:Frame Delta", &WriteInt<MxLong, &IsleApp::m_frameDelta>, &ReadFrameDelta},
	CONFIG_INT("isle:MSAA", m_msaaSamples),
	CONFIG_FLOAT("isle:Anisotropic", m_anisotropic),
	CONFIG_INT("isle:Lighting Model", m_lightingModel),
	CONFIG_INT("isle:Render Style", m_renderStyle),
	CONFIG_BOOL("isle:Active in Background", m_activeInBackground),
	{"isle:3D Device ID", NULL, &ReadDeviceId},
};

void IsleApp::Config::WriteDefaults(IsleApp& p_app, dictionary* p_dictionary, const char* p_prefPath)
{
	iniparser_set(p_dictionary, "isle", NULL);

	iniparser_set(p_dictionary, "isle:diskpath", SDL_GetBasePath());
	iniparser_set(p_dictionary, "isle:cdpath", MxOmni::GetCD());
	iniparser_set(p_dictionary, "isle:mediapath", SDL_GetBasePath());
	iniparser_set(p_dictionary, "isle:savepath", p_prefPath);

	for (const Entry& entry : g_entries) {
		if (entry.m_write) {
			entry.m_write(p_app, p_dictionary, entry.m_key);
		}
	}

#ifdef EXTENSIONS
	iniparser_set(p_dictionary, "extensions", NULL);
	for (const char* key : Extensions::availableExtensions) {
		iniparser_set(p_dictionary, key, "false");
	}
#endif
}

void IsleApp::Config::Read(IsleApp& p_app, dictionary* p_dictionary, const char* p_prefPath)
{
	MxOmni::SetHD((p_app.m_hdPath = SDL_strdup(iniparser_getstring(p_dictionary, "isle:diskpath", SDL_GetBasePath()))));
	MxOmni::SetCD((p_app.m_cdPath = SDL_strdup(iniparser_getstring(p_dictionary, "isle:cdpath", MxOmni::GetCD()))));
	p_app.m_savePath = SDL_strdup(iniparser_getstring(p_dictionary, "isle:savepath", p_prefPath));
	p_app.m_mediaPath = SDL_strdup(iniparser_getstring(p_dictionary, "isle:mediapath", p_app.m_hdPath));

	for (const Entry& entry : g_entries) {
		entry.m_read(p_app, p_dictionary, entry.m_key);
	}

	if (!p_app.m_fullScreen) {
		p_app.m_videoParam.GetRect() = MxRect32(0, 0, (p_app.m_xRes - 1), (p_app.m_yRes - 1));
	}

#ifdef EXTENSIONS
	for (const char* key : Extensions::availableExtensions) {
		if (iniparser_getboolean(p_dictionary, key, 0)) {
			std::vector<const char*> extensionKeys;
			const char* section = SDL_strchr(key, ':') + 1;
			extensionKeys.resize(iniparser_getsecnkeys(p_dictionary, section));
			iniparser_getseckeys(p_dictionary, section, extensionKeys.data());

			std::map<std::string, std::string> extensionDict;
			for (const char* key : extensionKeys) {
				extensionDict[key] = iniparser_getstring(p_dictionary, key, NULL);
			}

			Extensions::Enable(key, std::move(extensionDict));
		}
	}
#endif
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

		dict = dictionary_new(0);
		Config::WriteDefaults(*this, dict, prefPath);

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
	Config::Read(*this, dict, prefPath);

	iniparser_freedict(dict);

	[](auto path) {
		if constexpr (std::is_same_v<decltype(path), char*>) {
			SDL_free(path);
		}
	}(prefPath);
	return true;
}
