#include "actions/copter_actions.h"
#include "actions/isle_actions.h"
#include "actions/regbook_actions.h"
#include "extensions/kiosk/scenarios.h"
#include "extensions/kiosk/session.h"
#include "helicopter.h"
#include "isle.h"
#include "misc.h"
#include "pizza.h"
#include "scripts.h"

namespace Extensions
{
namespace KioskScenarios
{
using namespace KioskSession;

namespace
{
const Uint64 c_clickRetry = 2000;
const Uint64 c_bricksterTimeout = 80000;

Uint64 g_lastClick = 0;

PizzaMissionState* GetMission()
{
	return (PizzaMissionState*) GameState()->GetState("PizzaMissionState");
}

void PizzaStep(Uint64 p_now)
{
	PizzaMissionState* mission = GetMission();

	switch (GetStep()) {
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
		if (Settled(IsleReady(), p_now)) {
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
		else if (p_now - g_lastClick > c_clickRetry) {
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
		else if (
			mission->m_state > PizzaMissionState::e_delivering ||
			(mission->m_state == PizzaMissionState::e_delivering &&
			 DrivingMissionVehicle(Act1State::e_pizza, "SkateBoard"))
		) {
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
			BeginFinale("brickster", p_now, c_bricksterTimeout);
			SetStep(7, p_now);
		}
		break;
	case 7:
		if (FinaleOver(p_now)) {
			End("completed", "{\"delivered\":true}");
		}
		break;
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

MxBool PizzaBusy()
{
	PizzaMissionState* mission = GetMission();
	return mission && (mission->m_state == PizzaMissionState::e_introduction ||
					   mission->m_state == PizzaMissionState::e_waitAcceptingQuest ||
					   mission->m_state == PizzaMissionState::e_started);
}
} // namespace

const Scenario g_pizzaBrickster = {
	"pizza-brickster",
	"Pepper's pizza for the Brickster",
	240,
	0,
	PizzaStep,
	PizzaAllows,
	LegoGameState::e_act2main,
	"{\"delivered\":true}",
	PizzaBusy,
	NULL
};
} // namespace KioskScenarios
} // namespace Extensions
