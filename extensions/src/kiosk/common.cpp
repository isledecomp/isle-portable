#include "actions/isle_actions.h"
#include "actions/regbook_actions.h"
#include "extensions/kiosk/scenarios.h"
#include "isle.h"
#include "legoactor.h"
#include "legoeventnotificationparam.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legoutils.h"
#include "legoworld.h"
#include "misc.h"
#include "mxmisc.h"
#include "mxstreamer.h"
#include "mxtransitionmanager.h"
#include "scripts.h"

#include <SDL3/SDL_stdinc.h>

namespace Extensions
{
namespace KioskScenarios
{
Isle* GetIsle()
{
	return (Isle*) FindWorld(*g_isleScript, IsleScript::c__Isle);
}

Act1State* GetAct1State()
{
	Act1State* state = (Act1State*) GameState()->GetState("Act1State");
	if (!state) {
		state = (Act1State*) GameState()->CreateState("Act1State");
	}
	return state;
}

MxBool TransitionIdle()
{
	return TransitionManager() && TransitionManager()->GetTransitionType() == MxTransitionManager::e_idle;
}

MxBool WorldReady(const char* p_className)
{
	LegoWorld* world = CurrentWorld();
	return world && world->IsA(p_className) && world->GetWorldStarted() && TransitionIdle();
}

MxBool IsleReady()
{
	Isle* isle = GetIsle();
	return isle && CurrentWorld() == isle && isle->GetWorldStarted() && TransitionIdle() && UserActor() &&
		   UserActor()->GetROI();
}

MxBool DrivingMissionVehicle(MxU32 p_act1State, const char* p_className)
{
	return IsleReady() && GetAct1State()->GetState() == p_act1State && UserActor()->IsA(p_className) &&
		   InputManager() && !InputManager()->IsInputProcessingDisabled();
}

void BeginSetup()
{
	GameState()->SetCurrentAct(LegoGameState::e_act1);
	GameState()->SetActor(LegoActor::e_pepper);
	GetAct1State();
}

void LeaveInfocenter(LegoGameState::Area p_area)
{
	GameState()->SwitchArea(p_area);
	InputManager()->EnableInputProcessing();
}

void StartMission(MxU32 p_act1Transition, LegoGameState::Area p_area)
{
	GetAct1State()->SetState(p_act1Transition);
	LeaveInfocenter(p_area);
}

void StartPrebuild(MxS32 p_regbookId)
{
	Streamer()->Open(g_regbookScript->GetInternal(), MxStreamer::e_diskStream);
	InvokeAction(Extra::e_start, *g_regbookScript, p_regbookId, NULL);
}

LegoPathActor* FinishPrebuild(MxS32 p_regbookId, const MxAtomId& p_atom, MxS32 p_entityId)
{
	LegoWorld* world = CurrentWorld();
	if (!world) {
		return NULL;
	}

	LegoPathActor* actor = (LegoPathActor*) world->Find(*g_regbookScript, p_regbookId);
	if (!actor || !actor->GetROI()) {
		return NULL;
	}

	actor->SetAtomId(p_atom);
	actor->SetEntityId(p_entityId);
	world->RemoveActor(actor);
	world->Remove(actor);
	return actor;
}

void ClickEntity(LegoWorld* p_world, const MxAtomId& p_atom, MxS32 p_id)
{
	MxCore* entity = p_world ? p_world->Find(p_atom, p_id) : NULL;
	if (entity) {
		LegoEventNotificationParam param(c_notificationClick, NULL, 0, 0, 0, 0);
		entity->Notify(param);
	}
}

const char* RatingResult(MxS16 p_score)
{
	switch (p_score) {
	case LegoState::e_red:
		return "{\"rating\":\"red\"}";
	case LegoState::e_blue:
		return "{\"rating\":\"blue\"}";
	case LegoState::e_yellow:
		return "{\"rating\":\"yellow\"}";
	default:
		return "{}";
	}
}
} // namespace KioskScenarios
} // namespace Extensions
