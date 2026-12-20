#include "actions/isle_actions.h"
#include "actions/jetski_actions.h"
#include "actions/regbook_actions.h"
#include "extensions/kiosk.h"
#include "extensions/kiosk/scenarios.h"
#include "extensions/kiosk/session.h"
#include "isle.h"
#include "jetski.h"
#include "jetskirace.h"
#include "legoanimationmanager.h"
#include "legocarbuild.h"
#include "legocontrolmanager.h"
#include "legomain.h"
#include "legovideomanager.h"
#include "legoworld.h"
#include "misc.h"
#include "mxtransitionmanager.h"
#include "scripts.h"

#include <SDL3/SDL_stdinc.h>

namespace Extensions
{
namespace KioskScenarios
{
using namespace KioskSession;

namespace
{
enum {
	c_raceWaitWorld = 40,
	c_raceRacing = 41,
	c_raceFinale = 42,
};

const Uint64 c_assistInterval = 700;

Uint64 g_buildTime = 90000;
Uint64 g_buildStart = 0;
Uint64 g_lastAssist = 0;
MxS32 g_racePlace = 0;
MxBool g_leavingBuild = FALSE;

MxBool HasIsleJetski()
{
	Isle* isle = GetIsle();
	return isle && isle->Find(*g_jetskiScript, JetskiScript::c_Jetski_Actor) != NULL;
}

void StartJetskiRace()
{
	GetAct1State()->m_playedExitExplanation = TRUE;
	GetAct1State()->SetState(Act1State::e_transitionToJetski);
	GetIsle()->SetDestLocation(LegoGameState::e_jetrace);
	VideoManager()->SetRender3D(FALSE);
	AnimationManager()->StopAnimations(FALSE);
	TransitionManager()->StartTransition(MxTransitionManager::e_noAnimation, 50, FALSE, FALSE);
}

void StartJetskiBuild()
{
	LegoVehicleBuildState* buildState = (LegoVehicleBuildState*) GameState()->GetState("LegoJetskiBuildState");
	if (!buildState) {
		buildState = (LegoVehicleBuildState*) GameState()->CreateState("LegoJetskiBuildState");
	}

	if (buildState && buildState->m_introductionCounter == 0) {
		buildState->m_introductionCounter = 2;
	}

	if (buildState) {
		buildState->m_playedExitScript = TRUE;
	}

	HoldScenes(TRUE);

	GetAct1State()->SetState(Act1State::e_none);
	GetIsle()->SetDestLocation(LegoGameState::e_jetskibuild);
	AnimationManager()->StopAnimations(FALSE);
	TransitionManager()->StartTransition(MxTransitionManager::e_mosaic, 50, FALSE, FALSE);
}

void AssistBuild(Uint64 p_now)
{
	LegoWorld* world = CurrentWorld();
	if (!g_buildTime || !world || !world->IsA("LegoCarBuild") || !world->GetWorldStarted()) {
		return;
	}

	LegoCarBuild* build = (LegoCarBuild*) world;
	LegoVehicleBuildState* state = build->GetBuildState();
	if (!state || state->m_animationState != LegoVehicleBuildState::e_none) {
		return;
	}

	if (!g_buildStart) {
		g_buildStart = p_now;
		return;
	}

	if (p_now - g_buildStart < g_buildTime || p_now - g_lastAssist < c_assistInterval) {
		return;
	}

	if (g_lastAssist == 0) {
		Playing("buildAssist", p_now);
	}

	g_lastAssist = p_now;
	build->PlaceNextPart();
}

void FinishVersion10Build()
{
	LegoWorld* world = CurrentWorld();
	if (!Lego()->IsVersion10() || !world || !world->IsA("LegoCarBuild") || !world->GetWorldStarted()) {
		return;
	}

	LegoCarBuild* build = (LegoCarBuild*) world;
	LegoVehicleBuildState* state = build->GetBuildState();
	if (!state || state->m_finishedBuild || state->m_animationState != LegoVehicleBuildState::e_none ||
		!build->AllPartsPlaced()) {
		return;
	}

	LegoControlManagerNotificationParam param;
	param.SetNotification(c_notificationControl);
	param.m_clickedObjectId = JetskiScript::c_Exit_Ctl;
	param.m_enabledChild = 1;
	build->Notify(param);
}

void RaceSteps(Uint64 p_now)
{
	switch (GetStep()) {
	case c_raceWaitWorld:
		if (WorldReady("JetskiRace")) {
			Playing("race", p_now);
			SetStep(c_raceRacing, p_now);
		}
		break;
	case c_raceRacing: {
		RaceState* state = (RaceState*) GameState()->GetState("JetskiRaceState");
		if (state && state->m_state == RaceState::e_finished) {
			RaceState::Entry* entry = state->GetState(GameState()->GetActorId());
			g_racePlace = entry ? 4 - entry->GetLastScore() : 0;
			BeginFinale("raceResult", p_now);
			SetStep(c_raceFinale, p_now);
		}
		break;
	}
	case c_raceFinale:
		if (FinaleOver(p_now)) {
			char result[64];
			SDL_snprintf(result, sizeof(result), "{\"place\":%d}", g_racePlace);
			End("completed", result);
		}
		break;
	}
}

void JetskiBuildRaceStep(Uint64 p_now)
{
	switch (GetStep()) {
	case 0: {
		const char* buildTime = GetOption("kiosk:build time");
		if (buildTime && KioskExt::IsValidNumber("build time", buildTime, 0, 86400)) {
			g_buildTime = (Uint64) SDL_atoi(buildTime) * 1000;
		}

		BeginSetup();
		g_leavingBuild = FALSE;
		LeaveInfocenter(LegoGameState::e_jetskibuildExited);
		SetStep(1, p_now);
		break;
	}
	case 1:
		if (Settled(IsleReady(), p_now)) {
			StartJetskiBuild();
			SetStep(2, p_now);
		}
		break;
	case 2:
		if (WorldReady("LegoCarBuild")) {
			Playing("build", p_now);
			g_buildStart = 0;
			SetStep(3, p_now);
		}
		break;
	case 3:
		AssistBuild(p_now);
		FinishVersion10Build();

		if (!g_leavingBuild && !TransitionIdle() && CurrentWorld() && CurrentWorld()->IsA("LegoCarBuild")) {
			g_leavingBuild = TRUE;
			Playing("toRace", p_now);
		}

		if (Settled(IsleReady(), p_now)) {
			if (!HasIsleJetski()) {
				End("left", "{\"built\":false}");
				break;
			}

			if (!g_leavingBuild) {
				g_leavingBuild = TRUE;
				Playing("toRace", p_now);
			}
			StartJetskiRace();
			SetStep(c_raceWaitWorld, p_now);
		}
		break;
	default:
		RaceSteps(p_now);
		break;
	}
}

void JetskiRaceStep(Uint64 p_now)
{
	switch (GetStep()) {
	case 0:
		BeginSetup();
		StartPrebuild(RegbookScript::c_RB_Jetski_Actor);
		SetStep(1, p_now);
		break;
	case 1: {
		LegoPathActor* actor =
			FinishPrebuild(RegbookScript::c_RB_Jetski_Actor, *g_jetskiScript, JetskiScript::c_Jetski_Actor);
		if (actor) {
			GetAct1State()->m_jetski = (Jetski*) actor;
			LeaveInfocenter(LegoGameState::e_jetraceExterior);
			SetStep(2, p_now);
		}
		break;
	}
	case 2:
		if (Settled(IsleReady() && HasIsleJetski(), p_now)) {
			StartJetskiRace();
			SetStep(c_raceWaitWorld, p_now);
		}
		break;
	default:
		RaceSteps(p_now);
		break;
	}
}

MxBool JetskiBuildRaceAllows(LegoGameState::Area p_area)
{
	switch (p_area) {
	case LegoGameState::e_isle:
	case LegoGameState::e_jetskibuild:
	case LegoGameState::e_jetskibuildExited:
	case LegoGameState::e_jetrace:
	case LegoGameState::e_jetraceFinished:
	case LegoGameState::e_jetski:
	case LegoGameState::e_vehicleExited:
		return TRUE;
	default:
		return FALSE;
	}
}

MxBool JetskiRaceAllows(LegoGameState::Area p_area)
{
	switch (p_area) {
	case LegoGameState::e_isle:
	case LegoGameState::e_jetrace:
	case LegoGameState::e_jetraceFinished:
	case LegoGameState::e_jetski:
	case LegoGameState::e_vehicleExited:
		return TRUE;
	default:
		return FALSE;
	}
}

MxBool BuildBusy()
{
	LegoWorld* world = CurrentWorld();
	if (world && world->IsA("LegoCarBuild")) {
		LegoVehicleBuildState* state = ((LegoCarBuild*) world)->GetBuildState();
		return state && state->m_animationState != LegoVehicleBuildState::e_none;
	}

	return FALSE;
}

MxBool IsJetskiHandover(LegoGameState::Area p_area)
{
	return p_area == LegoGameState::e_jetraceExterior || p_area == LegoGameState::e_jetskibuildExited;
}

MxBool IsRaceResult(MxS32 p_objectId)
{
	switch (p_objectId) {
	case IsleScript::c_sjs012in_RunAnim:
	case IsleScript::c_sjs013in_RunAnim:
	case IsleScript::c_sjs014in_RunAnim:
		return TRUE;
	default:
		return FALSE;
	}
}
} // namespace

const Scenario g_jetskiBuildRace = {
	"jetski-build-race",
	"Build a jet ski, then race it",
	300,
	1,
	JetskiBuildRaceStep,
	JetskiBuildRaceAllows,
	LegoGameState::e_undefined,
	NULL,
	BuildBusy,
	IsRaceResult,
	FALSE,
	IsJetskiHandover
};

const Scenario g_jetskiRace = {
	"jetski-race",
	"Jet ski race",
	180,
	1,
	JetskiRaceStep,
	JetskiRaceAllows,
	LegoGameState::e_undefined,
	NULL,
	NULL,
	IsRaceResult,
	FALSE,
	IsJetskiHandover
};
} // namespace KioskScenarios
} // namespace Extensions
