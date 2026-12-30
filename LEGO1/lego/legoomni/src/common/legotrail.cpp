#include "legotrail.h"

#include "mxdsaction.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

struct StoppedRange {
	const char* m_path;
	MxS32 m_first;
	MxS32 m_last;
	MxU32 m_entry;
};

static LegoTrail g_trail;
static StoppedRange g_stopped[4];
static MxU32 g_nextStopped = 0;

static char* Entry(MxU32 p_index)
{
	return g_trail.m_entries[p_index % LegoTrail::c_entries];
}

static const char* BaseName(const char* p_path)
{
	const char* name = p_path ? p_path : "-";

	for (const char* c = name; *c; c++) {
		if (*c == '\\' || *c == '/') {
			name = c + 1;
		}
	}

	return name;
}

const LegoTrail* Trail()
{
	return &g_trail;
}

void TrailStart(MxDSAction& p_action, MxResult p_result)
{
	const char* path = p_action.GetAtomId().GetInternal();
	MxS32 id = p_action.GetObjectId();

	for (StoppedRange& stopped : g_stopped) {
		if (stopped.m_path == path && id >= stopped.m_first && id <= stopped.m_last) {
			stopped.m_path = NULL;
		}
	}

	SDL_snprintf(
		Entry(g_trail.m_next),
		LegoTrail::c_entryLength,
		"%u %s %.16s:%d#%d",
		(MxU32) SDL_GetTicks(),
		p_result == SUCCESS ? "start" : "fail",
		BaseName(path),
		(int) id,
		(int) p_action.GetInstance()
	);
	g_trail.m_next++;
}

void TrailStop(MxDSAction& p_action)
{
	const char* path = p_action.GetAtomId().GetInternal();
	MxS32 id = p_action.GetObjectId();
	StoppedRange* range = NULL;

	for (StoppedRange& stopped : g_stopped) {
		if (stopped.m_path && stopped.m_path == path && id >= stopped.m_first && id <= stopped.m_last + 1 &&
			g_trail.m_next - stopped.m_entry <= 4) {
			range = &stopped;
			break;
		}
	}

	if (range && id <= range->m_last) {
		return;
	}

	if (!range) {
		range = &g_stopped[g_nextStopped++ % SDL_arraysize(g_stopped)];
		range->m_path = path;
		range->m_first = id;
		range->m_entry = g_trail.m_next++;
	}

	range->m_last = id;

	SDL_snprintf(
		Entry(range->m_entry),
		LegoTrail::c_entryLength,
		"%u stop %.16s:%d-%d",
		(MxU32) SDL_GetTicks(),
		BaseName(path),
		(int) range->m_first,
		(int) range->m_last
	);
}

void TrailArea(MxS32 p_area)
{
	SDL_snprintf(Entry(g_trail.m_next), LegoTrail::c_entryLength, "%u area %d", (MxU32) SDL_GetTicks(), (int) p_area);
	g_trail.m_next++;
}
