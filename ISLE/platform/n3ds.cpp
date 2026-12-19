#include "platform.h"

#include "../3ds/apthooks.h"
#include "../3ds/config.h"

class N3DSPlatform : public IslePlatform {
public:
	void WriteDefaultConfig(_dictionary_* p_dictionary) override { N3DS_SetupDefaultConfigOverrides(p_dictionary); }

	void ApplyConfig(_dictionary_* p_dictionary) override { N3DS_ApplyConfig(p_dictionary); }

	void OnStartup() override { N3DS_SetupAptHooks(); }

	InputProfile GetInputProfile() override { return {true, true, false, false}; }
};

IslePlatform* Platform()
{
	static N3DSPlatform g_platform;
	return &g_platform;
}
