#pragma once

#include "miniwin/windows.h"

#ifdef _WIN32
#include <process.h>
#endif
#include <stdint.h>

// --- Defines and Macros ---
#define _P_NOWAIT 1
#define _beginthreadex Miniwin_beginthreadex

// --- Functions ---
intptr_t _spawnl(
	int mode,
	const char* cmdname,
	const char* arg0,
	const char* arg1,
	const char* arg2,
	const char* arg3,
	...
);

uintptr_t _beginthreadex(
	void* security,
	unsigned stack_size,
	unsigned(__stdcall* start_address)(void*),
	void* arglist,
	unsigned initflag,
	unsigned* thrdaddr
);
