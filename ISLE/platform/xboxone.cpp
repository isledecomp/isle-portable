#include "platform.h"

#include "../xbox_one_series/config.h"

class XboxOnePlatform : public IslePlatform {
public:
	void WriteDefaultConfig(_dictionary_* p_dictionary) override { XBONE_SetupDefaultConfigOverrides(p_dictionary); }
};

IslePlatform* Platform()
{
	static XboxOnePlatform g_platform;
	return &g_platform;
}
