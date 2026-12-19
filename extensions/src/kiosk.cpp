#include "extensions/kiosk.h"

#include "actions/copter_actions.h"
#include "actions/isle_actions.h"
#include "actions/jetrace_actions.h"
#include "actions/jetski_actions.h"
#include "actions/regbook_actions.h"
#include "helicopter.h"
#include "isle.h"
#include "jetski.h"
#include "jetskirace.h"
#include "legoactor.h"
#include "legoanimationmanager.h"
#include "legocontrolmanager.h"
#include "legocarbuild.h"
#include "legoeventnotificationparam.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legoutils.h"
#include "legovideomanager.h"
#include "legoworld.h"
#include "misc.h"
#include "mxactionnotificationparam.h"
#include "mxbackgroundaudiomanager.h"
#include "mxdsaction.h"
#include "mxmisc.h"
#include "mxstreamer.h"
#include "mxtransitionmanager.h"
#include "pizza.h"
#include "pizzeria.h"
#include "scripts.h"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <atomic>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

using namespace Extensions;

std::map<std::string, std::string> KioskExt::options;
bool KioskExt::enabled = false;

extern MxS32 g_lapsCount;

namespace
{
enum Phase {
	e_booting,
	e_waitingForStart,
	e_setup,
	e_playing,
	e_ended
};

struct Scenario {
	const char* id;
	const char* title;
	MxS32 timeLimit;
	MxS32 laps;
	void (*step)(Uint64 p_now);
	MxBool (*allowsArea)(LegoGameState::Area p_area);
	LegoGameState::Area goalArea;
};

const Uint64 c_settleTime = 750;
const Uint64 c_setupTimeout = 60000;
const Uint64 c_finaleTimeout = 40000;
const Uint64 c_quitDelay = 1500;
const Uint64 c_assistInterval = 700;
const Uint64 c_idleWarning = 10000;

const Scenario* g_scenario = NULL;
Phase g_phase = e_booting;
MxS32 g_step = 0;
Uint64 g_stepTime = 0;
Uint64 g_readySince = 0;
Uint64 g_setupStart = 0;
Uint64 g_playStart = 0;
Uint64 g_lastActivity = 0;
Uint64 g_endTime = 0;
Uint64 g_timeLimit = 0;
Uint64 g_idleTimeout = 60000;
MxBool g_waitForStart = FALSE;
MxBool g_finale = FALSE;
MxBool g_finaleAnimDone = FALSE;
MxBool g_quitSent = FALSE;
MxBool g_idleWarned = FALSE;
Uint64 g_buildTime = 90000;
Uint64 g_buildStart = 0;
Uint64 g_lastAssist = 0;
MxS32 g_laps = 0;
MxS32 g_racePlace = 0;
MxS32 g_fingersDown = 0;
MxU32 g_gamepadAxes = 0;
MxS32 g_gamepadButtons = 0;
std::atomic<bool> g_startRequested(false);
std::atomic<bool> g_abortRequested(false);

void Emit(const char* p_type, const char* p_extra)
{
	char json[768];
	SDL_snprintf(
		json,
		sizeof(json),
		"{\"type\":\"%s\",\"scenario\":\"%s\"%s%s}",
		p_type,
		g_scenario ? g_scenario->id : "",
		p_extra && *p_extra ? "," : "",
		p_extra ? p_extra : ""
	);
	SDL_Log("[Kiosk] %s", json);

#ifdef __EMSCRIPTEN__
	// clang-format off
	MAIN_THREAD_EM_ASM({
		const detail = JSON.parse(UTF8ToString($0));
		const target = Module.canvas || window;
		target.dispatchEvent(new CustomEvent('kiosk', {detail : detail}));
	}, json);
	// clang-format on
#endif
}

void SetStep(MxS32 p_step, Uint64 p_now)
{
	g_step = p_step;
	g_stepTime = p_now;
	g_readySince = 0;
}

MxBool Settled(MxBool p_ready, Uint64 p_now)
{
	if (!p_ready) {
		g_readySince = 0;
		return FALSE;
	}

	if (!g_readySince) {
		g_readySince = p_now;
	}

	return p_now - g_readySince >= c_settleTime;
}

void End(const char* p_reason, const char* p_result)
{
	if (g_phase == e_ended) {
		return;
	}

	Uint64 now = SDL_GetTicks();
	Uint64 played = g_playStart ? now - g_playStart : 0;
	g_phase = e_ended;
	g_endTime = now;

	char extra[512];
	SDL_snprintf(
		extra,
		sizeof(extra),
		"\"reason\":\"%s\",\"playedMs\":%llu%s%s",
		p_reason,
		(unsigned long long) played,
		p_result ? ",\"result\":" : "",
		p_result ? p_result : ""
	);
	Emit("end", extra);

	if (Lego()) {
		if (BackgroundAudioManager()) {
			BackgroundAudioManager()->Stop();
		}

		Lego()->Pause();
	}
}

void Playing(const char* p_phase, Uint64 p_now)
{
	char extra[256];

	if (g_phase != e_playing) {
		g_phase = e_playing;
		g_playStart = p_now;
		g_lastActivity = p_now;
		SDL_snprintf(
			extra,
			sizeof(extra),
			"\"phase\":\"%s\",\"timeLimit\":%llu,\"idleTimeout\":%llu",
			p_phase,
			(unsigned long long) (g_timeLimit / 1000),
			(unsigned long long) (g_idleTimeout / 1000)
		);
		Emit("playing", extra);
	}
	else {
		SDL_snprintf(extra, sizeof(extra), "\"phase\":\"%s\"", p_phase);
		Emit("phase", extra);
	}
}

void BeginFinale(const char* p_phase)
{
	g_finale = TRUE;
	g_finaleAnimDone = FALSE;

	char extra[64];
	SDL_snprintf(extra, sizeof(extra), "\"phase\":\"%s\"", p_phase);
	Emit("phase", extra);
}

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

MxBool HasIsleJetski()
{
	Isle* isle = GetIsle();
	return isle && isle->Find(*g_jetskiScript, JetskiScript::c_Jetski_Actor) != NULL;
}

void StartJetskiRace()
{
	GetAct1State()->SetState(Act1State::e_transitionToJetski);
	GetIsle()->SetDestLocation(LegoGameState::e_jetrace);
	VideoManager()->SetRender3D(FALSE);
	AnimationManager()->StopAnimations(FALSE);
	TransitionManager()->StartTransition(MxTransitionManager::e_mosaic, 50, FALSE, FALSE);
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

	GetAct1State()->SetState(Act1State::e_none);
	GetIsle()->SetDestLocation(LegoGameState::e_jetskibuild);
	AnimationManager()->StopAnimations(FALSE);
	TransitionManager()->StartTransition(MxTransitionManager::e_mosaic, 50, FALSE, FALSE);
}

void ClickEntity(LegoWorld* p_world, const MxAtomId& p_atom, MxS32 p_id)
{
	MxCore* entity = p_world ? p_world->Find(p_atom, p_id) : NULL;
	if (entity) {
		LegoEventNotificationParam param(c_notificationClick, NULL, 0, 0, 0, 0);
		entity->Notify(param);
	}
}

void FailSetup(Uint64 p_now)
{
	if (p_now - g_setupStart > c_setupTimeout) {
		char result[64];
		SDL_snprintf(result, sizeof(result), "{\"step\":%d}", g_step);
		End("error", result);
	}
}

enum {
	c_raceWaitWorld = 40,
	c_raceRacing = 41,
	c_raceFinale = 42,
};

void RaceSteps(Uint64 p_now)
{
	switch (g_step) {
	case c_raceWaitWorld:
		if (Settled(WorldReady("JetskiRace"), p_now)) {
			Playing("race", p_now);
			SetStep(c_raceRacing, p_now);
		}
		break;
	case c_raceRacing: {
		RaceState* state = (RaceState*) GameState()->GetState("JetskiRaceState");
		if (state && state->m_state == RaceState::e_finished) {
			RaceState::Entry* entry = state->GetState(GameState()->GetActorId());
			g_racePlace = entry ? 4 - entry->GetLastScore() : 0;
			BeginFinale("raceResult");
			SetStep(c_raceFinale, p_now);
		}
		break;
	}
	case c_raceFinale:
		if (g_finaleAnimDone || p_now - g_stepTime > c_finaleTimeout) {
			char result[64];
			SDL_snprintf(result, sizeof(result), "{\"place\":%d}", g_racePlace);
			End("completed", result);
		}
		break;
	}
}

MxBool ScenarioBusy()
{
	if (!TransitionIdle() || (InputManager() && InputManager()->IsInputProcessingDisabled())) {
		return TRUE;
	}

	LegoWorld* world = CurrentWorld();
	if (world && world->IsA("LegoCarBuild")) {
		LegoVehicleBuildState* state = ((LegoCarBuild*) world)->GetBuildState();
		return state && state->m_animationState != LegoVehicleBuildState::e_none;
	}

	PizzaMissionState* mission = (PizzaMissionState*) GameState()->GetState("PizzaMissionState");
	return mission && (mission->m_state == PizzaMissionState::e_introduction ||
					   mission->m_state == PizzaMissionState::e_waitAcceptingQuest ||
					   mission->m_state == PizzaMissionState::e_started);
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

void JetskiBuildRaceStep(Uint64 p_now)
{
	switch (g_step) {
	case 0:
		BeginSetup();
		LeaveInfocenter(LegoGameState::e_jetskibuildExited);
		SetStep(1, p_now);
		break;
	case 1:
		if (Settled(IsleReady(), p_now)) {
			StartJetskiBuild();
			SetStep(2, p_now);
		}
		break;
	case 2:
		if (Settled(WorldReady("LegoCarBuild"), p_now)) {
			Playing("build", p_now);
			g_buildStart = 0;
			SetStep(3, p_now);
		}
		break;
	case 3:
		AssistBuild(p_now);

		if (Settled(IsleReady(), p_now)) {
			if (!HasIsleJetski()) {
				End("left", "{\"built\":false}");
				break;
			}

			Playing("toRace", p_now);
			StartJetskiRace();
			SetStep(c_raceWaitWorld, p_now);
		}
		break;
	default:
		RaceSteps(p_now);
		break;
	}

	if (g_phase == e_setup) {
		FailSetup(p_now);
	}
}

void JetskiRaceStep(Uint64 p_now)
{
	switch (g_step) {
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

	if (g_phase == e_setup) {
		FailSetup(p_now);
	}
}

Uint64 g_lastClick = 0;

void PizzaStep(Uint64 p_now)
{
	PizzaMissionState* mission = (PizzaMissionState*) GameState()->GetState("PizzaMissionState");

	switch (g_step) {
	case 0:
		BeginSetup();
		StartPrebuild(RegbookScript::c_RB_Helicopter_Actor);
		SetStep(1, p_now);
		break;
	case 1: {
		LegoPathActor* actor =
			FinishPrebuild(RegbookScript::c_RB_Helicopter_Actor, *g_copterScript, CopterScript::c_Helicopter_Actor);
		if (actor) {
			GetAct1State()->m_helicopter = (Helicopter*) actor;
			LeaveInfocenter(LegoGameState::e_pizzeriaExterior);
			SetStep(2, p_now);
		}
		break;
	}
	case 2:
		if (Settled(IsleReady() && GetIsle()->HasHelicopter(), p_now)) {
			PizzeriaState* pizzeria = (PizzeriaState*) GameState()->GetState("PizzeriaState");
			if (pizzeria && pizzeria->m_playerPlaylists[LegoActor::e_pepper - 1].m_nextIndex == 0) {
				pizzeria->m_playerPlaylists[LegoActor::e_pepper - 1].m_nextIndex = 1;
			}

			Playing("pizzeria", p_now);
			ClickEntity(GetIsle(), *g_isleScript, IsleScript::c_Pizzeria_Actor);
			g_lastClick = p_now;
			SetStep(3, p_now);
		}
		break;
	case 3:
		if (mission && mission->m_state != PizzaMissionState::e_none) {
			SetStep(4, p_now);
		}
		else if (p_now - g_lastClick > 2000) {
			ClickEntity(GetIsle(), *g_isleScript, IsleScript::c_Pizzeria_Actor);
			g_lastClick = p_now;
		}
		break;
	case 4:
		if (!mission || mission->m_state == PizzaMissionState::e_none ||
			mission->m_state == PizzaMissionState::e_timeoutAcceptingQuest) {
			End("left", "{\"delivered\":false}");
		}
		else if (mission->m_state == PizzaMissionState::e_waitAcceptingQuest) {
			ClickEntity(GetIsle(), *g_isleScript, IsleScript::c_Pizza_Actor);
		}
		else if (mission->m_state >= PizzaMissionState::e_started) {
			SetStep(5, p_now);
		}
		break;
	case 5:
		if (!mission || mission->m_state == PizzaMissionState::e_none) {
			End("failed", "{\"delivered\":false}");
		}
		else if (mission->m_state >= PizzaMissionState::e_delivering) {
			Playing("delivery", p_now);
			SetStep(6, p_now);
		}
		break;
	case 6:
		if (!mission || mission->m_state == PizzaMissionState::e_none) {
			End("failed", "{\"delivered\":false}");
		}
		else if (
			mission->m_state == PizzaMissionState::e_arrivedAtDestination ||
			mission->m_state == PizzaMissionState::e_transitionToAct2
		) {
			BeginFinale("brickster");
			SetStep(7, p_now);
		}
		break;
	case 7:
		if (p_now - g_stepTime > c_finaleTimeout * 2) {
			End("completed", "{\"delivered\":true}");
		}
		break;
	}

	if (g_phase == e_setup) {
		FailSetup(p_now);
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

MxBool PizzaAllows(LegoGameState::Area p_area)
{
	switch (p_area) {
	case LegoGameState::e_isle:
	case LegoGameState::e_vehicleExited:
	case LegoGameState::e_skateboard:
	case LegoGameState::e_bike:
	case LegoGameState::e_motocycle:
	case LegoGameState::e_dunecar:
	case LegoGameState::e_copter:
	case LegoGameState::e_pizzeriaExterior:
		return TRUE;
	default:
		return FALSE;
	}
}

const Scenario g_scenarios[] = {
	{"jetski-build-race",
	 "Build a jet ski, then race it",
	 300,
	 1,
	 JetskiBuildRaceStep,
	 JetskiBuildRaceAllows,
	 LegoGameState::e_undefined},
	{"jetski-race", "Jet ski race", 180, 1, JetskiRaceStep, JetskiRaceAllows, LegoGameState::e_undefined},
	{"pizza-brickster", "Pepper's pizza for the Brickster", 240, 0, PizzaStep, PizzaAllows, LegoGameState::e_act2main},
};

const Scenario* FindScenario(const char* p_id)
{
	for (const Scenario& scenario : g_scenarios) {
		if (p_id && !SDL_strcasecmp(scenario.id, p_id)) {
			return &scenario;
		}
	}

	return NULL;
}

const char* GetOption(const char* p_key)
{
	auto it = KioskExt::options.find(p_key);
	return it != KioskExt::options.end() && !it->second.empty() ? it->second.c_str() : NULL;
}

MxBool IsAllowedKey(SDL_Keycode p_key)
{
	switch (p_key) {
	case SDLK_UP:
	case SDLK_DOWN:
	case SDLK_LEFT:
	case SDLK_RIGHT:
	case SDLK_W:
	case SDLK_A:
	case SDLK_S:
	case SDLK_D:
	case SDLK_SPACE:
		return TRUE;
	default:
		return FALSE;
	}
}

MxBool InputHeld()
{
	if (g_fingersDown > 0 || g_gamepadAxes != 0 || g_gamepadButtons > 0) {
		return TRUE;
	}

	float x, y;
	if (SDL_GetMouseState(&x, &y) != 0) {
		return TRUE;
	}

	int numKeys = 0;
	const bool* keys = SDL_GetKeyboardState(&numKeys);
	if (keys) {
		const SDL_Scancode held[] = {
			SDL_SCANCODE_UP,
			SDL_SCANCODE_DOWN,
			SDL_SCANCODE_LEFT,
			SDL_SCANCODE_RIGHT,
			SDL_SCANCODE_W,
			SDL_SCANCODE_A,
			SDL_SCANCODE_S,
			SDL_SCANCODE_D
		};

		for (SDL_Scancode scancode : held) {
			if (scancode < numKeys && keys[scancode]) {
				return TRUE;
			}
		}
	}

	return FALSE;
}
} // namespace

void KioskExt::Initialize()
{
	g_scenario = FindScenario(GetOption("kiosk:scenario"));
	if (!g_scenario) {
		SDL_Log("[Kiosk] Unknown scenario '%s'", GetOption("kiosk:scenario") ? GetOption("kiosk:scenario") : "");
		ListScenarios();
		enabled = false;
		return;
	}

	const char* timeLimit = GetOption("kiosk:time limit");
	g_timeLimit = (Uint64) (timeLimit ? SDL_atoi(timeLimit) : g_scenario->timeLimit) * 1000;

	const char* idleTimeout = GetOption("kiosk:idle timeout");
	if (idleTimeout) {
		g_idleTimeout = (Uint64) SDL_atoi(idleTimeout) * 1000;
	}

	const char* laps = GetOption("kiosk:laps");
	g_laps = laps ? SDL_atoi(laps) : g_scenario->laps;
	if (g_laps > 0) {
		g_lapsCount = g_laps;
	}

	const char* buildTime = GetOption("kiosk:build time");
	if (buildTime) {
		g_buildTime = (Uint64) SDL_atoi(buildTime) * 1000;
	}

	const char* waitForStart = GetOption("kiosk:wait for start");
	g_waitForStart = waitForStart && (!SDL_strcasecmp(waitForStart, "true") || !SDL_strcmp(waitForStart, "1"));

	SDL_Log(
		"[Kiosk] Scenario '%s', time limit %llu s, idle timeout %llu s%s",
		g_scenario->id,
		(unsigned long long) (g_timeLimit / 1000),
		(unsigned long long) (g_idleTimeout / 1000),
		g_waitForStart ? ", waiting for start" : ""
	);
}

MxBool KioskExt::HandleInfocenterReady()
{
	if (g_phase != e_booting) {
		return FALSE;
	}

	g_phase = e_waitingForStart;

	char extra[256];
	SDL_snprintf(
		extra,
		sizeof(extra),
		"\"title\":\"%s\",\"timeLimit\":%llu,\"idleTimeout\":%llu,\"laps\":%d",
		g_scenario->title,
		(unsigned long long) (g_timeLimit / 1000),
		(unsigned long long) (g_idleTimeout / 1000),
		g_laps > 0 ? (int) g_laps : 0
	);
	Emit("ready", extra);
	return TRUE;
}

MxBool KioskExt::HandleSwitchArea(LegoGameState::Area p_area)
{
	if (g_phase == e_ended) {
		return TRUE;
	}

	if (g_phase != e_playing || g_scenario->allowsArea(p_area)) {
		return FALSE;
	}

	if (p_area == g_scenario->goalArea) {
		End("completed", g_scenario->step == PizzaStep ? "{\"delivered\":true}" : NULL);
	}
	else {
		char result[64];
		SDL_snprintf(result, sizeof(result), "{\"area\":%d}", (int) p_area);
		End("left", result);
	}

	return TRUE;
}

MxBool KioskExt::HandleSaveLoad()
{
	return TRUE;
}

void KioskExt::HandleNotifyCurrentEntity(LegoWorld* p_world, const MxNotificationParam& p_param)
{
	if (!g_finale || ((MxNotificationParam&) p_param).GetNotification() != c_notificationEndAction) {
		return;
	}

	MxDSAction* action = ((MxEndActionNotificationParam&) p_param).GetAction();
	if (!action || action->GetAtomId() != *g_isleScript) {
		return;
	}

	switch (action->GetObjectId()) {
	case IsleScript::c_sjs012in_RunAnim:
	case IsleScript::c_sjs013in_RunAnim:
	case IsleScript::c_sjs014in_RunAnim:
		g_finaleAnimDone = TRUE;
		break;
	}
}

bool KioskExt::IsEnabled()
{
	return enabled;
}

bool KioskExt::IsBooted()
{
	return enabled && g_phase != e_booting;
}

void KioskExt::Tick()
{
	if (!enabled) {
		return;
	}

	Uint64 now = SDL_GetTicks();

	if (g_abortRequested.exchange(false) && g_phase != e_ended) {
		End("aborted", NULL);
	}

	switch (g_phase) {
	case e_booting:
		break;
	case e_waitingForStart:
		if (!g_waitForStart || g_startRequested.load()) {
			g_phase = e_setup;
			g_setupStart = now;
			Emit("starting", NULL);
			SetStep(0, now);
			g_scenario->step(now);
		}
		break;
	case e_setup:
		g_scenario->step(now);
		break;
	case e_playing:
		if (InputHeld() || ScenarioBusy()) {
			g_lastActivity = now;
		}

		if (g_idleWarned && now - g_lastActivity < g_idleTimeout - c_idleWarning) {
			g_idleWarned = FALSE;
			Emit("active", NULL);
		}
		else if (
			!g_idleWarned && !g_finale && g_idleTimeout > c_idleWarning &&
			now - g_lastActivity >= g_idleTimeout - c_idleWarning
		) {
			g_idleWarned = TRUE;
			char extra[64];
			SDL_snprintf(
				extra,
				sizeof(extra),
				"\"secondsLeft\":%llu",
				(unsigned long long) ((g_idleTimeout - (now - g_lastActivity) + 999) / 1000)
			);
			Emit("idleWarning", extra);
		}

		if (!g_finale) {
			if (g_timeLimit && now - g_playStart >= g_timeLimit) {
				End("timeout", NULL);
				break;
			}

			if (g_idleTimeout && now - g_lastActivity >= g_idleTimeout) {
				End("idle", NULL);
				break;
			}
		}

		g_scenario->step(now);
		break;
	case e_ended:
#ifndef __EMSCRIPTEN__
		if (!g_quitSent && now - g_endTime >= c_quitDelay) {
			g_quitSent = TRUE;
			Lego()->CloseMainWindow();
		}
#endif
		break;
	}
}

MxBool KioskExt::FilterSDLEvent(SDL_Event* p_event)
{
	if (!enabled) {
		return FALSE;
	}

	MxBool input = TRUE;
	MxBool block = FALSE;

	switch (p_event->type) {
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		return TRUE;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
		block = !IsAllowedKey(p_event->key.key);
		break;
	case SDL_EVENT_FINGER_DOWN:
		g_fingersDown++;
		break;
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		g_fingersDown = SDL_max(g_fingersDown - 1, 0);
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		switch (p_event->gbutton.button) {
		case SDL_GAMEPAD_BUTTON_BACK:
		case SDL_GAMEPAD_BUTTON_START:
		case SDL_GAMEPAD_BUTTON_GUIDE:
			block = TRUE;
			break;
		default:
			g_gamepadButtons = SDL_max(g_gamepadButtons + (p_event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? 1 : -1), 0);
			break;
		}
		break;
	case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
		MxU32 bit = 1u << p_event->gaxis.axis;
		if (p_event->gaxis.value < -8000 || p_event->gaxis.value > 8000) {
			g_gamepadAxes |= bit;
		}
		else {
			g_gamepadAxes &= ~bit;
		}
		break;
	}
	case SDL_EVENT_MOUSE_MOTION:
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
	case SDL_EVENT_MOUSE_WHEEL:
	case SDL_EVENT_FINGER_MOTION:
		break;
	default:
		input = FALSE;
		break;
	}

	if (!input) {
		return FALSE;
	}

	if (g_phase == e_playing && !block) {
		g_lastActivity = SDL_GetTicks();
		return FALSE;
	}

	return TRUE;
}

bool KioskExt::IsKnownScenario(const char* p_id)
{
	return FindScenario(p_id) != NULL;
}

void KioskExt::ListScenarios()
{
	SDL_Log("Kiosk scenarios:");
	for (const Scenario& scenario : g_scenarios) {
		SDL_Log("	%-20s %s (%d s)", scenario.id, scenario.title, scenario.timeLimit);
	}
}

void KioskExt::RequestStart()
{
	g_startRequested.store(true);
}

void KioskExt::RequestAbort()
{
	g_abortRequested.store(true);
}

#ifdef __EMSCRIPTEN__
extern "C" EMSCRIPTEN_KEEPALIVE void Kiosk_Start()
{
	KioskExt::RequestStart();
}

extern "C" EMSCRIPTEN_KEEPALIVE void Kiosk_Abort()
{
	KioskExt::RequestAbort();
}
#endif

MxBool KioskExt::HandleControl(const LegoControlManagerNotificationParam& p_param)
{
	const char* atom = p_param.GetClickedAtom();
	if (!atom) {
		return FALSE;
	}

	MxS32 id = p_param.m_clickedObjectId;
	auto is = [atom](MxAtomId* p_script) { return p_script && !SDL_strcasecmp(atom, p_script->GetInternal()); };

	MxBool block = FALSE;
	if (is(g_jetraceScript)) {
		block = id == JetraceScript::c_JetskiArms_Ctl || id == JetraceScript::c_JetskiInfo_Ctl;
	}
	else if (is(g_isleScript)) {
		switch (id) {
		case IsleScript::c_BikeArms_Ctl:
		case IsleScript::c_BikeInfo_Ctl:
		case IsleScript::c_HelicopterArms_Ctl:
		case IsleScript::c_Helicopter_Info_Ctl:
		case IsleScript::c_JetskiArms_Ctl:
		case IsleScript::c_JetskiInfo_Ctl:
		case IsleScript::c_MotoBikeArms_Ctl:
		case IsleScript::c_MotoBikeInfo_Ctl:
		case IsleScript::c_AmbulanceArms_Ctl:
		case IsleScript::c_AmbulanceInfo_Ctl:
		case IsleScript::c_TowTrackArms_Ctl:
		case IsleScript::c_TowInfo_Ctl:
		case IsleScript::c_DuneCarArms_Ctl:
		case IsleScript::c_DuneCarInfo_Ctl:
		case IsleScript::c_SkateArms_Ctl:
			block = TRUE;
			break;
		}
	}
	else if (is(g_copterScript) || is(g_dunecarScript) || is(g_jetskiScript) || is(g_racecarScript)) {
		block = id == JetskiScript::c_Info_Ctl || id == JetskiScript::c_Exit_Ctl;
	}

	if (block) {
		SDL_Log("[Kiosk] Blocked control %d (%s)", id, atom);
	}

	return block;
}
