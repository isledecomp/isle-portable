#include "platform.h"

class DesktopPlatform : public IslePlatform {};

IslePlatform* Platform()
{
	static DesktopPlatform g_platform;
	return &g_platform;
}
