#include "extensions/kiosk/scenarios.h"

#include <SDL3/SDL_stdinc.h>

namespace Extensions
{
namespace KioskScenarios
{
const Scenario* const g_scenarios[] = {
	&g_jetskiBuildRace,
	&g_jetskiRace,
	&g_pizzaBrickster,
	&g_ambulance,
	&g_towTrack,
	&g_freeRoam,
};

const size_t g_scenarioCount = sizeof(g_scenarios) / sizeof(g_scenarios[0]);

const Scenario* FindScenario(const char* p_id)
{
	for (size_t i = 0; i < g_scenarioCount; i++) {
		if (p_id && !SDL_strcasecmp(g_scenarios[i]->id, p_id)) {
			return g_scenarios[i];
		}
	}

	return NULL;
}
} // namespace KioskScenarios
} // namespace Extensions
