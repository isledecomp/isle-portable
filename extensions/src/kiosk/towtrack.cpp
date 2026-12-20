#include "actions/isle_actions.h"
#include "extensions/kiosk/scenarios.h"
#include "extensions/kiosk/session.h"
#include "isle.h"
#include "legoactor.h"
#include "misc.h"
#include "towtrack.h"

namespace Extensions
{
namespace KioskScenarios
{
using namespace KioskSession;

namespace
{
TowTrackMissionState* GetMission()
{
	return (TowTrackMissionState*) GameState()->GetState("TowTrackMissionState");
}

void TowTrackStep(Uint64 p_now)
{
	TowTrackMissionState* mission = GetMission();

	switch (GetStep()) {
	case 0:
		BeginSetup();
		StartMission(Act1State::e_transitionToTowtrack, LegoGameState::e_garageExterior);
		SetStep(1, p_now);
		break;
	case 1:
		if (ReadyToShow(
				IsleReady() && GetAct1State()->GetState() == Act1State::e_towtrack && mission &&
				mission->m_state == TowTrackMissionState::e_started
			)) {
			Playing("findCar", p_now);
			SetStep(2, p_now);
		}
		break;
	case 2:
		if (!mission || GetAct1State()->GetState() != Act1State::e_towtrack) {
			End("left", NULL);
		}
		else if (
			mission->m_state == TowTrackMissionState::e_hookedUp &&
			DrivingMissionVehicle(Act1State::e_towtrack, "TowTrack")
		) {
			Playing("towBack", p_now);
			SetStep(3, p_now);
		}
		break;
	case 3:
		if (!mission || GetAct1State()->GetState() != Act1State::e_towtrack) {
			End("left", NULL);
		}
		else if (mission->m_state == TowTrackMissionState::e_none) {
			BeginFinale("towDone", p_now);
			SetStep(4, p_now);
		}
		break;
	case 4:
		if (FinaleOver(p_now)) {
			End("completed", RatingResult(mission ? mission->m_peScore : 0));
		}
		break;
	}
}

MxBool TowTrackAllows(LegoGameState::Area p_area)
{
	switch (p_area) {
	case LegoGameState::e_isle:
	case LegoGameState::e_garageExterior:
	case LegoGameState::e_garageExited:
	case LegoGameState::e_towtrack:
	case LegoGameState::e_vehicleExited:
		return TRUE;
	default:
		return FALSE;
	}
}

MxBool TowTrackBusy()
{
	if (GetAct1State()->GetState() != Act1State::e_towtrack) {
		return FALSE;
	}

	TowTrackMissionState* mission = GetMission();
	return !UserActor() || !UserActor()->IsA("TowTrack") ||
		   (mission && mission->m_state == TowTrackMissionState::e_hookingUp);
}

MxBool IsTowTrackResult(MxS32 p_objectId)
{
	switch (p_objectId) {
	case IsleScript::c_wgs085nu_RunAnim:
	case IsleScript::c_wgs086nu_RunAnim:
	case IsleScript::c_wgs087nu_RunAnim:
	case IsleScript::c_wgs088nu_RunAnim:
	case IsleScript::c_wgs089nu_RunAnim:
	case IsleScript::c_wgs091nu_RunAnim:
	case IsleScript::c_wgs092nu_RunAnim:
	case IsleScript::c_wgs093nu_RunAnim:
	case IsleScript::c_wgs094nu_RunAnim:
	case IsleScript::c_wgs095nu_RunAnim:
	case IsleScript::c_wgs098nu_RunAnim:
	case IsleScript::c_wgs099nu_RunAnim:
	case IsleScript::c_wgs100nu_RunAnim:
	case IsleScript::c_wgs101nu_RunAnim:
	case IsleScript::c_wgs102nu_RunAnim:
		return TRUE;
	default:
		return FALSE;
	}
}
} // namespace

const Scenario g_towTrack = {
	"tow-truck",
	"Tow truck rescue",
	240,
	0,
	TowTrackStep,
	TowTrackAllows,
	LegoGameState::e_undefined,
	NULL,
	TowTrackBusy,
	IsTowTrackResult
};
} // namespace KioskScenarios
} // namespace Extensions
