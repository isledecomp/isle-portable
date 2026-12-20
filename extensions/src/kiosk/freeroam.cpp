#include "extensions/kiosk.h"
#include "extensions/kiosk/scenarios.h"
#include "extensions/kiosk/session.h"
#include "legoactor.h"
#include "legoinputmanager.h"
#include "legopathactor.h"
#include "misc.h"

namespace Extensions
{
namespace KioskScenarios
{
using namespace KioskSession;

namespace
{
void FreeRoamStep(Uint64 p_now)
{
	switch (GetStep()) {
	case 0:
		BeginSetup();
		if (KioskExt::PickInfocenterDestination(LegoActor::e_pepper, LegoGameState::e_pizzeriaExterior)) {
			SetStep(1, p_now);
		}
		break;
	case 1:
		if (ReadyToShow(WorldReady("Infocenter"))) {
			Playing("welcome", p_now);
			SetStep(2, p_now);
		}
		break;
	case 2:
		if (Settled(
				IsleReady() && !InputManager()->IsInputProcessingDisabled() &&
					UserActor()->GetActorState() != LegoPathActor::c_disabled,
				p_now
			)) {
			Playing("explore", p_now);
			SetStep(3, p_now);
		}
		break;
	}
}

MxBool FreeRoamAllows(LegoGameState::Area p_area)
{
	switch (p_area) {
	case LegoGameState::e_regbook:
	case LegoGameState::e_act2main:
	case LegoGameState::e_act3script:
	case LegoGameState::e_helicopterLandedAct3:
	case LegoGameState::e_helicopterTakenOffAct3:
	case LegoGameState::e_pepperSpawnAct2:
		return FALSE;
	default:
		return TRUE;
	}
}
} // namespace

const Scenario g_freeRoam = {
	"free-roam",
	"Explore the island",
	180,
	0,
	FreeRoamStep,
	FreeRoamAllows,
	LegoGameState::e_undefined,
	NULL,
	NULL,
	NULL,
	TRUE
};
} // namespace KioskScenarios
} // namespace Extensions
