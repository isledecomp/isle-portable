#ifndef LEGOTRAIL_H
#define LEGOTRAIL_H

#include "mxtypes.h"

class MxDSAction;

#ifdef __EMSCRIPTEN__
struct LegoTrail {
	enum {
		c_entries = 64,
		c_entryLength = 48
	};

	MxU32 m_next;
	char m_entries[c_entries][c_entryLength];
};

const LegoTrail* Trail();

void TrailStart(MxDSAction& p_action, MxResult p_result);
void TrailStop(MxDSAction& p_action);
void TrailArea(MxS32 p_area);
#else
inline void TrailStart(MxDSAction& p_action, MxResult p_result)
{
}

inline void TrailStop(MxDSAction& p_action)
{
}

inline void TrailArea(MxS32 p_area)
{
}
#endif

#endif // LEGOTRAIL_H
