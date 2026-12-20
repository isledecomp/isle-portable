#include "actions/isle_actions.h"
#include "ambulance.h"
#include "extensions/kiosk/scenarios.h"
#include "extensions/kiosk/session.h"
#include "isle.h"
#include "legoactor.h"
#include "misc.h"
#include "roi/legoroi.h"

namespace Extensions
{
namespace KioskScenarios
{
using namespace KioskSession;

namespace
{
const Uint64 c_pickupAssist = 5000;

Ambulance* g_ambulance = NULL;
MxS32 g_patients = 0;
Uint64 g_waitingSince = 0;

AmbulanceMissionState* GetMission()
{
	return (AmbulanceMissionState*) GameState()->GetState("AmbulanceMissionState");
}

MxS32 CountPatients()
{
	return (g_ambulance->GetAtPoliceTask() != 0) + (g_ambulance->GetAtBeachTask() != 0);
}

MxBool IntroVisible()
{
	LegoROI* roi = FindROI("ambul");
	return !roi || roi->GetVisibility();
}

void AmbulanceStep(Uint64 p_now)
{
	AmbulanceMissionState* mission = GetMission();

	switch (GetStep()) {
	case 0:
		BeginSetup();
		StartMission(Act1State::e_transitionToAmbulance, LegoGameState::e_hospitalExited);
		SetStep(1, p_now);
		break;
	case 1:
		if (ReadyToShow(IsleReady() && GetAct1State()->GetState() == Act1State::e_ambulance && IntroVisible())) {
			Playing("doctor", p_now);
			SetStep(2, p_now);
		}
		break;
	case 2:
		if (DrivingMissionVehicle(Act1State::e_ambulance, "Ambulance") && mission &&
			mission->m_state != AmbulanceMissionState::e_prepareAmbulance) {
			g_ambulance = (Ambulance*) UserActor();
			g_patients = 0;
			g_waitingSince = 0;
			Playing("patients", p_now);
			SetStep(3, p_now);
		}
		break;
	case 3:
		if (!mission || GetAct1State()->GetState() != Act1State::e_ambulance) {
			End("left", NULL);
		}
		else if (mission->m_state == AmbulanceMissionState::e_prepareAmbulance) {
			BeginFinale("ambulanceDone", p_now);
			SetStep(4, p_now);
		}
		else if (DrivingMissionVehicle(Act1State::e_ambulance, "Ambulance")) {
			MxS32 patients = CountPatients();
			if (patients != g_patients) {
				g_patients = patients;
				g_waitingSince = 0;
				Playing(patients == 1 ? "lastPatient" : "toHospital", p_now);
			}
		}
		else if (g_ambulance->IsWaitingAtTask()) {
			if (!g_waitingSince) {
				g_waitingSince = p_now;
				Playing("pickup", p_now);
			}
			else if (p_now - g_waitingSince > c_pickupAssist) {
				g_ambulance->FinishTask();
			}
		}
		break;
	case 4:
		if (FinaleOver(p_now)) {
			End("completed", RatingResult(mission ? mission->m_peScore : 0));
		}
		break;
	}
}

MxBool AmbulanceAllows(LegoGameState::Area p_area)
{
	switch (p_area) {
	case LegoGameState::e_isle:
	case LegoGameState::e_hospitalExited:
	case LegoGameState::e_hospitalExterior:
	case LegoGameState::e_policeExited:
	case LegoGameState::e_pizzeriaExterior:
	case LegoGameState::e_ambulance:
	case LegoGameState::e_vehicleExited:
		return TRUE;
	default:
		return FALSE;
	}
}

MxBool AmbulanceBusy()
{
	if (GetAct1State()->GetState() != Act1State::e_ambulance) {
		return FALSE;
	}

	AmbulanceMissionState* mission = GetMission();
	return !UserActor() || !UserActor()->IsA("Ambulance") ||
		   (mission && mission->m_state == AmbulanceMissionState::e_prepareAmbulance);
}

MxBool IsAmbulanceResult(MxS32 p_objectId)
{
	switch (p_objectId) {
	case IsleScript::c_hho142cl_RunAnim:
	case IsleScript::c_hho143cl_RunAnim:
	case IsleScript::c_hho144cl_RunAnim:
		return TRUE;
	default:
		return FALSE;
	}
}
} // namespace

const Scenario g_ambulance = {
	"ambulance",
	"Ambulance rescue",
	360,
	0,
	AmbulanceStep,
	AmbulanceAllows,
	LegoGameState::e_undefined,
	NULL,
	AmbulanceBusy,
	IsAmbulanceResult
};
} // namespace KioskScenarios
} // namespace Extensions
