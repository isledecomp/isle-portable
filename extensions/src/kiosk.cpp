#include "extensions/kiosk.h"

#include "actions/copter_actions.h"
#include "actions/infomain_actions.h"
#include "actions/isle_actions.h"
#include "actions/jetrace_actions.h"
#include "actions/jetski_actions.h"
#include "actions/jukebox_actions.h"
#include "extensions/kiosk/scenarios.h"
#include "extensions/kiosk/session.h"
#include "infocenter.h"
#include "legoactor.h"
#include "legocontrolmanager.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legosoundmanager.h"
#include "legoutils.h"
#include "legovideomanager.h"
#include "legoworld.h"
#include "misc.h"
#include "mxactionnotificationparam.h"
#include "mxaudiopresenter.h"
#include "mxbackgroundaudiomanager.h"
#include "mxdsaction.h"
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
using KioskScenarios::Scenario;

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

const Uint64 c_settleTime = 750;
const MxS32 c_showFrames = 4;
const Uint64 c_revealHold = 350;
const Uint64 c_setupTimeout = 60000;
const Uint64 c_quitDelay = 1500;
const Uint64 c_idleWarning = 10000;
const MxS32 c_maxSeconds = 86400;
const MxS32 c_maxLaps = 9;

const Scenario* g_scenario = NULL;
Phase g_phase = e_booting;
MxS32 g_step = 0;
Uint64 g_stepTime = 0;
Uint64 g_readySince = 0;
MxS32 g_readyFrames = 0;
Uint64 g_setupStart = 0;
Uint64 g_playStart = 0;
Uint64 g_lastActivity = 0;
Uint64 g_endTime = 0;
Uint64 g_timeLimit = 0;
Uint64 g_idleTimeout = 60000;
MxBool g_waitForStart = FALSE;
MxBool g_finale = FALSE;
MxBool g_holdScenes = FALSE;
MxBool g_covered = TRUE;
MxBool g_muted = FALSE;
Uint64 g_revealEnd = 0;
MxBool g_holdHorn = FALSE;
MxBool g_finaleDone = FALSE;
Uint64 g_finaleStart = 0;
Uint64 g_finaleTimeout = 0;
MxBool g_quitSent = FALSE;
MxBool g_idleWarned = FALSE;
MxS32 g_laps = 0;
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

MxBool ScenarioBusy()
{
	if (!KioskScenarios::TransitionIdle() || (InputManager() && InputManager()->IsInputProcessingDisabled())) {
		return TRUE;
	}

	return g_scenario->isBusy && g_scenario->isBusy();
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
	case SDLK_KP_8:
	case SDLK_KP_2:
	case SDLK_KP_4:
	case SDLK_KP_6:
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
			SDL_SCANCODE_D,
			SDL_SCANCODE_KP_8,
			SDL_SCANCODE_KP_2,
			SDL_SCANCODE_KP_4,
			SDL_SCANCODE_KP_6
		};

		for (SDL_Scancode scancode : held) {
			if (scancode < numKeys && keys[scancode]) {
				return TRUE;
			}
		}
	}

	return FALSE;
}

void TrackIdle(Uint64 p_now)
{
	if (InputHeld() || ScenarioBusy()) {
		g_lastActivity = p_now;
	}

	if (g_idleWarned && p_now - g_lastActivity < g_idleTimeout - c_idleWarning) {
		g_idleWarned = FALSE;
		Emit("active", NULL);
	}
	else if (
		!g_idleWarned && !g_finale && g_idleTimeout > c_idleWarning &&
		p_now - g_lastActivity >= g_idleTimeout - c_idleWarning
	) {
		g_idleWarned = TRUE;
		char extra[64];
		SDL_snprintf(
			extra,
			sizeof(extra),
			"\"secondsLeft\":%llu",
			(unsigned long long) ((g_idleTimeout - (p_now - g_lastActivity) + 999) / 1000)
		);
		Emit("idleWarning", extra);
	}
}

void SetMixVolume(LONG p_volume)
{
	LPDIRECTSOUND directSound = SoundManager()->GetDirectSound();
	if (!directSound) {
		return;
	}

	DSBUFFERDESC desc;
	SDL_zero(desc);
	desc.dwSize = sizeof(desc);
	desc.dwFlags = DSBCAPS_PRIMARYBUFFER | DSBCAPS_CTRLVOLUME;

	LPDIRECTSOUNDBUFFER primary;
	if (directSound->CreateSoundBuffer(&desc, &primary, NULL) == DS_OK) {
		primary->SetVolume(p_volume);
		primary->Release();
	}
}

void UpdateVolume()
{
	MxBool muted = g_covered || g_revealEnd || g_phase == e_ended;
	if (muted == g_muted || !Lego() || !SoundManager() || !SoundManager()->GetDirectSound()) {
		return;
	}

	SetMixVolume(muted ? DSBVOLUME_MIN : DSBVOLUME_MAX);
	g_muted = muted;
}
} // namespace

namespace Extensions
{
namespace KioskSession
{
MxS32 GetStep()
{
	return g_step;
}

Uint64 GetStepTime()
{
	return g_stepTime;
}

void SetStep(MxS32 p_step, Uint64 p_now)
{
	g_step = p_step;
	g_stepTime = p_now;
	g_readySince = 0;
	g_readyFrames = 0;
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

MxBool ReadyToShow(MxBool p_ready)
{
	if (!p_ready) {
		g_readyFrames = 0;
		return FALSE;
	}

	return ++g_readyFrames > c_showFrames;
}

void Playing(const char* p_phase, Uint64 p_now)
{
	char extra[256];

	if (g_covered) {
		g_covered = FALSE;
		g_revealEnd = p_now + c_revealHold;

		if (Lego()) {
			Lego()->MxOmni::Pause();
		}
	}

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

void Cover(const char* p_phase)
{
	g_covered = TRUE;
	UpdateVolume();

	char extra[96];
	SDL_snprintf(extra, sizeof(extra), "\"phase\":\"%s\"", p_phase);
	Emit("phase", extra);
}

void HoldScenes(MxBool p_hold)
{
	g_holdScenes = p_hold;
}

void BeginFinale(const char* p_phase, Uint64 p_now, Uint64 p_timeout)
{
	g_finale = TRUE;
	g_finaleDone = FALSE;
	g_finaleStart = p_now;
	g_finaleTimeout = p_timeout;

	char extra[96];
	SDL_snprintf(extra, sizeof(extra), "\"phase\":\"%s\",\"finale\":true", p_phase);
	Emit("phase", extra);
}

MxBool FinaleOver(Uint64 p_now)
{
	return g_finale && (g_finaleDone || p_now - g_finaleStart > g_finaleTimeout);
}

void MarkFinaleDone()
{
	g_finaleDone = TRUE;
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
	g_revealEnd = 0;
	g_holdHorn = FALSE;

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

		UpdateVolume();
		Lego()->Pause();
	}
}

const char* GetOption(const char* p_key)
{
	auto it = KioskExt::options.find(p_key);
	return it != KioskExt::options.end() && !it->second.empty() ? it->second.c_str() : NULL;
}
} // namespace KioskSession
} // namespace Extensions

void KioskExt::Initialize()
{
	using KioskSession::GetOption;

	g_scenario = KioskScenarios::FindScenario(GetOption("kiosk:scenario"));
	if (!g_scenario) {
		SDL_Log("[Kiosk] Unknown scenario '%s'", GetOption("kiosk:scenario") ? GetOption("kiosk:scenario") : "");
		ListScenarios();
		enabled = false;
		return;
	}

	const char* timeLimit = GetOption("kiosk:time limit");
	if (timeLimit && !IsValidNumber("time limit", timeLimit, 0, c_maxSeconds)) {
		timeLimit = NULL;
	}
	g_timeLimit = (Uint64) (timeLimit ? SDL_atoi(timeLimit) : g_scenario->timeLimit) * 1000;

	const char* idleTimeout = GetOption("kiosk:idle timeout");
	if (idleTimeout && IsValidNumber("idle timeout", idleTimeout, 0, c_maxSeconds)) {
		g_idleTimeout = (Uint64) SDL_atoi(idleTimeout) * 1000;
	}

	const char* laps = GetOption("kiosk:laps");
	if (laps && !IsValidNumber("laps", laps, 1, c_maxLaps)) {
		laps = NULL;
	}
	g_laps = laps ? SDL_atoi(laps) : g_scenario->laps;
	if (g_laps > 0) {
		g_lapsCount = g_laps;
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
		KioskSession::End("completed", g_scenario->goalResult);
	}
	else {
		char result[64];
		SDL_snprintf(result, sizeof(result), "{\"area\":%d}", (int) p_area);
		KioskSession::End("left", result);
	}

	return TRUE;
}

MxBool KioskExt::HandleSaveLoad()
{
	return TRUE;
}

MxBool KioskExt::HandleCameraTrigger()
{
	return g_phase != e_playing || g_finale || g_holdScenes;
}

MxBool KioskExt::HandleRegistered()
{
	return g_phase == e_setup || g_phase == e_playing;
}

MxBool KioskExt::HandleTickleControl(const char* p_controlName)
{
	return (g_phase == e_setup || g_phase == e_playing) && !g_scenario->allowsExits &&
		   !SDL_strcasecmp(p_controlName, "Exit_Ctl");
}

MxBool KioskExt::HandleBuildIntro(MxPresenter* p_music)
{
	if (!g_covered && !g_revealEnd) {
		return FALSE;
	}

	((MxAudioPresenter*) p_music)->SetVolume(0);

	if (!VideoManager()->GetRender3D()) {
		VideoManager()->SetRender3D(TRUE);
		VideoManager()->UpdateView(0, 0, 0, 0);
	}

	return TRUE;
}

MxBool KioskExt::HandleRaceStart()
{
	if (!g_covered && !g_revealEnd) {
		return FALSE;
	}

	g_holdHorn = TRUE;
	return TRUE;
}

void KioskExt::HandleNotifyCurrentEntity(LegoWorld* p_world, const MxNotificationParam& p_param)
{
	if (!g_finale || !g_scenario->isFinaleAction ||
		((MxNotificationParam&) p_param).GetNotification() != c_notificationEndAction) {
		return;
	}

	MxDSAction* action = ((MxEndActionNotificationParam&) p_param).GetAction();
	if (action && action->GetAtomId() == *g_isleScript && g_scenario->isFinaleAction(action->GetObjectId())) {
		KioskSession::MarkFinaleDone();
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
		KioskSession::End("aborted", NULL);
	}

	if (g_revealEnd && now >= g_revealEnd) {
		g_revealEnd = 0;

		if (Lego()) {
			Lego()->MxOmni::Resume();
		}

		if (g_holdHorn) {
			g_holdHorn = FALSE;

			if (CurrentWorld() && CurrentWorld()->IsA("JetskiRace")) {
				InvokeAction(Extra::e_start, *g_jetraceScript, JetraceScript::c_AirHorn_PlayWav, NULL);
			}
		}
	}

	UpdateVolume();

	switch (g_phase) {
	case e_booting:
		break;
	case e_waitingForStart:
		if (!g_waitForStart || g_startRequested.load()) {
			g_phase = e_setup;
			g_setupStart = now;
			Emit("starting", NULL);
			KioskSession::SetStep(0, now);
			g_scenario->step(now);
		}
		break;
	case e_setup:
		g_scenario->step(now);

		if (g_phase == e_setup && now - g_setupStart > c_setupTimeout) {
			char result[64];
			SDL_snprintf(result, sizeof(result), "{\"step\":%d}", g_step);
			KioskSession::End("error", result);
		}
		break;
	case e_playing:
		TrackIdle(now);

		if (!g_finale) {
			if (g_timeLimit && now - g_playStart >= g_timeLimit) {
				KioskSession::End("timeout", NULL);
				break;
			}

			if (g_idleTimeout && now - g_lastActivity >= g_idleTimeout) {
				KioskSession::End("idle", NULL);
				break;
			}
		}

		if (!g_revealEnd) {
			g_scenario->step(now);
		}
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
	MxBool activity = TRUE;

	switch (p_event->type) {
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		return TRUE;
	case SDL_EVENT_KEY_DOWN:
	case SDL_EVENT_KEY_UP:
		block = !IsAllowedKey(p_event->key.key);
#ifndef __EMSCRIPTEN__
		if (g_phase == e_waitingForStart && p_event->type == SDL_EVENT_KEY_DOWN &&
			(p_event->key.key == SDLK_RETURN || p_event->key.key == SDLK_KP_ENTER || p_event->key.key == SDLK_SPACE)) {
			KioskExt::RequestStart();
		}
#endif
		break;
	case SDL_EVENT_FINGER_DOWN:
		g_fingersDown++;
#ifndef __EMSCRIPTEN__
		if (g_phase == e_waitingForStart) {
			KioskExt::RequestStart();
		}
#endif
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
		MxBool outside = p_event->gaxis.value < -8000 || p_event->gaxis.value > 8000;
		activity = outside || (g_gamepadAxes & bit);
		if (outside) {
			g_gamepadAxes |= bit;
		}
		else {
			g_gamepadAxes &= ~bit;
		}
		break;
	}
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
#ifndef __EMSCRIPTEN__
		if (g_phase == e_waitingForStart) {
			KioskExt::RequestStart();
		}
#endif
		break;
	case SDL_EVENT_MOUSE_MOTION:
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

	if (g_phase == e_playing && activity) {
		g_lastActivity = SDL_GetTicks();
	}

	return g_phase != e_playing || block;
}

bool KioskExt::IsKnownScenario(const char* p_id)
{
	return KioskScenarios::FindScenario(p_id) != NULL;
}

void KioskExt::ListScenarios()
{
	SDL_Log("Kiosk scenarios:");
	for (size_t i = 0; i < KioskScenarios::g_scenarioCount; i++) {
		const Scenario* scenario = KioskScenarios::g_scenarios[i];
		SDL_Log("	%-20s %s (%d s)", scenario->id, scenario->title, scenario->timeLimit);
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

	MxBool lockExits = !g_scenario->allowsExits;
	MxBool block = FALSE;
	if (is(g_jetraceScript)) {
		block = (lockExits && id == JetraceScript::c_JetskiArms_Ctl) || id == JetraceScript::c_JetskiInfo_Ctl;
	}
	else if (is(g_isleScript)) {
		switch (id) {
		case IsleScript::c_BikeInfo_Ctl:
		case IsleScript::c_Helicopter_Info_Ctl:
		case IsleScript::c_JetskiInfo_Ctl:
		case IsleScript::c_MotoBikeInfo_Ctl:
		case IsleScript::c_AmbulanceInfo_Ctl:
		case IsleScript::c_TowInfo_Ctl:
		case IsleScript::c_DuneCarInfo_Ctl:
			block = TRUE;
			break;
		case IsleScript::c_BikeArms_Ctl:
		case IsleScript::c_HelicopterArms_Ctl:
		case IsleScript::c_JetskiArms_Ctl:
		case IsleScript::c_MotoBikeArms_Ctl:
		case IsleScript::c_AmbulanceArms_Ctl:
		case IsleScript::c_TowTrackArms_Ctl:
		case IsleScript::c_DuneCarArms_Ctl:
		case IsleScript::c_SkateArms_Ctl:
			block = lockExits;
			break;
		}
	}
	else if (is(g_copterScript) || is(g_dunecarScript) || is(g_jetskiScript) || is(g_racecarScript)) {
		block = id == JetskiScript::c_Info_Ctl || (lockExits && id == JetskiScript::c_Exit_Ctl);
	}
	else if (is(g_infomainScript)) {
		block = id == InfomainScript::c_Book_Ctl || id == InfomainScript::c_Door_Ctl;
	}

	if (block) {
		SDL_Log("[Kiosk] Blocked control %d (%s)", id, atom);
	}

	return block;
}

MxBool KioskExt::HandleROIClick()
{
	if (!g_scenario || g_scenario->allowsExits) {
		return FALSE;
	}

	LegoWorld* world = CurrentWorld();
	if (world && world->IsA("LegoCarBuild")) {
		return FALSE;
	}

	SDL_Log("[Kiosk] Blocked a click in the world");
	return TRUE;
}

MxBool KioskExt::PickInfocenterDestination(MxU8 p_actorId, LegoGameState::Area p_destination)
{
	LegoWorld* world = CurrentWorld();
	if (!world || !world->IsA("Infocenter") || !world->GetWorldStarted()) {
		return FALSE;
	}

	InfomainScript::Script dialogue;
	switch (p_actorId) {
	case LegoActor::e_pepper:
		dialogue = InfomainScript::c_avo901in_RunAnim;
		break;
	case LegoActor::e_mama:
		dialogue = InfomainScript::c_avo902in_RunAnim;
		break;
	case LegoActor::e_papa:
		dialogue = InfomainScript::c_avo903in_RunAnim;
		break;
	case LegoActor::e_nick:
		dialogue = InfomainScript::c_avo904in_RunAnim;
		break;
	case LegoActor::e_laura:
		dialogue = InfomainScript::c_avo905in_RunAnim;
		break;
	default:
		return FALSE;
	}

	Infocenter* infocenter = (Infocenter*) world;
	infocenter->m_selectedCharacter = p_actorId;
	infocenter->m_destLocation = p_destination;
	infocenter->m_state->m_step = InfocenterState::e_selectedCharacterAndDestination;
	GameState()->SetActorId(p_actorId);
	Disable(FALSE, LegoOmni::c_disableInput | LegoOmni::c_disable3d | LegoOmni::c_clearScreen);
	PlayMusic(JukeboxScript::c_InformationCenter_Music);
	infocenter->PlayAction(dialogue);
	InputManager()->DisableInputProcessing();
	InputManager()->SetSpaceKeyEnabled(TRUE);
	return TRUE;
}

MxBool KioskExt::IsValidNumber(const char* p_name, const char* p_value, MxS32 p_min, MxS32 p_max)
{
	char* end = NULL;
	long value = p_value && *p_value ? SDL_strtol(p_value, &end, 10) : -1;
	if (!end || *end != '\0' || value < p_min || value > p_max) {
		SDL_Log(
			"[Kiosk] Invalid value for %s: '%s' (expected a whole number from %d to %d)",
			p_name,
			p_value ? p_value : "",
			(int) p_min,
			(int) p_max
		);
		return FALSE;
	}

	return TRUE;
}
