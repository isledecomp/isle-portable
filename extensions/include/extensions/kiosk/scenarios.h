#pragma once

#include "legogamestate.h"
#include "mxtypes.h"

#include <SDL3/SDL_stdinc.h>
#include <stddef.h>

class Act1State;
class Isle;
class LegoPathActor;
class LegoWorld;
class MxAtomId;

namespace Extensions
{
namespace KioskScenarios
{
struct Scenario {
	const char* id;
	const char* title;
	MxS32 timeLimit;
	MxS32 laps;
	void (*step)(Uint64 p_now);
	MxBool (*allowsArea)(LegoGameState::Area p_area);
	LegoGameState::Area goalArea;
	const char* goalResult;
	MxBool (*isBusy)();
	MxBool (*isFinaleAction)(MxS32 p_isleObjectId);
	MxBool allowsExits;
	MxBool (*isHandover)(LegoGameState::Area p_area);
};

extern const Scenario g_jetskiBuildRace;
extern const Scenario g_jetskiRace;
extern const Scenario g_pizzaBrickster;
extern const Scenario g_ambulance;
extern const Scenario g_towTrack;
extern const Scenario g_freeRoam;

extern const Scenario* const g_scenarios[];
extern const size_t g_scenarioCount;

const Scenario* FindScenario(const char* p_id);

Isle* GetIsle();
Act1State* GetAct1State();
MxBool TransitionIdle();
MxBool WorldReady(const char* p_className);
MxBool IsleReady();
MxBool DrivingMissionVehicle(MxU32 p_act1State, const char* p_className);

void BeginSetup();
void LeaveInfocenter(LegoGameState::Area p_area);
void StartMission(MxU32 p_act1Transition, LegoGameState::Area p_area);
void StartPrebuild(MxS32 p_regbookId);
LegoPathActor* FinishPrebuild(MxS32 p_regbookId, const MxAtomId& p_atom, MxS32 p_entityId);
void ClickEntity(LegoWorld* p_world, const MxAtomId& p_atom, MxS32 p_id);
const char* RatingResult(MxS16 p_score);
} // namespace KioskScenarios
} // namespace Extensions
