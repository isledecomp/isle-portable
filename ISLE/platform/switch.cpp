#include "platform.h"

#include "../switch/config.h"

class SwitchPlatform : public IslePlatform {
public:
	void WriteDefaultConfig(_dictionary_* p_dictionary) override { NX_SetupDefaultConfigOverrides(p_dictionary); }
};

IslePlatform* Platform()
{
	static SwitchPlatform g_platform;
	return &g_platform;
}
