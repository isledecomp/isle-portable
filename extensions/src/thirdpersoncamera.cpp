#include "extensions/thirdpersoncamera.h"

#include "extensions/common/arearestriction.h"
#include "extensions/common/charactercustomizer.h"
#include "extensions/common/constants.h"
#include "extensions/thirdpersoncamera/controller.h"
#include "islepathactor.h"
#include "legoeventnotificationparam.h"
#include "legoinputdevices.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legonavcontroller.h"
#include "legopathactor.h"
#include "legovideomanager.h"
#include "misc.h"
#include "mxcore.h"
#include "mxmisc.h"
#include "mxticklemanager.h"
#include "mxtimer.h"
#include "mxtransitionmanager.h"
#include "realtime/vector.h"
#include "roi/legoroi.h"

#include <string>

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_mouse.h>

using namespace Extensions;
using namespace Extensions::Common;

static constexpr float MAX_TICK_DELTA = 0.1f;

namespace
{
// Parse a "toggle key" config value into either a keyboard key or a mouse
// button. Keyboard values use SDL key names as returned by SDL_GetKeyName
// (case-sensitive, e.g. "Tab", "Space", "Escape", "F1", "Left Alt", "Q").
// SDL has no name for mouse buttons, so those use the fixed names below
// (case-insensitive): "Mouse Left", "Mouse Right", "Mouse Middle",
// "Mouse X1", "Mouse X2".
void ParseToggleBinding(const std::string& p_value)
{
	SDL_Keycode key = SDL_GetKeyFromName(p_value.c_str());
	if (key != SDLK_UNKNOWN) {
		ThirdPersonCamera::InputHandler::s_toggleKey = key;
		ThirdPersonCamera::InputHandler::s_toggleMouseButton = 0;
		return;
	}

	struct MouseName {
		const char* name;
		int button;
	};
	static const MouseName mouseNames[] = {
		{"Mouse Left", SDL_BUTTON_LEFT},
		{"Mouse Right", SDL_BUTTON_RIGHT},
		{"Mouse Middle", SDL_BUTTON_MIDDLE},
		{"Mouse X1", SDL_BUTTON_X1},
		{"Mouse X2", SDL_BUTTON_X2},
	};

	for (const MouseName& mouse : mouseNames) {
		if (SDL_strcasecmp(p_value.c_str(), mouse.name) == 0) {
			ThirdPersonCamera::InputHandler::s_toggleMouseButton = mouse.button;
			ThirdPersonCamera::InputHandler::s_toggleKey = SDLK_UNKNOWN;
			return;
		}
	}

	SDL_LogWarn(
		SDL_LOG_CATEGORY_APPLICATION,
		"third person camera: unrecognized toggle key \"%s\"; keeping default",
		p_value.c_str()
	);
}
} // namespace

std::map<std::string, std::string> ThirdPersonCameraExt::options;
bool ThirdPersonCameraExt::enabled = false;
ThirdPersonCamera::Controller* ThirdPersonCameraExt::s_camera = nullptr;
bool ThirdPersonCameraExt::s_registered = false;
bool ThirdPersonCameraExt::s_inIsleWorld = false;

namespace Extensions
{
namespace ThirdPersonCamera
{

class TickleAdapter : public MxCore {
public:
	TickleAdapter(Controller* p_camera) : m_camera(p_camera), m_lastTime(0) {}

	MxResult Tickle() override
	{
		MxLong time = Timer()->GetTime();
		float deltaTime = SDL_clamp((time - m_lastTime) / 1000.0f, 0.0f, MAX_TICK_DELTA);
		m_lastTime = time;

		if (m_camera) {
			m_camera->Tick(deltaTime);
		}
		return SUCCESS;
	}

	const char* ClassName() const override { return "ThirdPersonCamera::TickleAdapter"; }

private:
	Controller* m_camera;
	MxLong m_lastTime;
};

} // namespace ThirdPersonCamera
} // namespace Extensions

static Extensions::ThirdPersonCamera::TickleAdapter* s_tickleAdapter = nullptr;

void ThirdPersonCameraExt::Initialize()
{
	// Apply a positive float option to a sensitivity axis, leaving it untouched
	// if the option is absent, empty, or not a positive number.
	auto applySensitivity = [](const char* p_key, float& p_target) {
		auto it = options.find(p_key);
		if (it != options.end() && !it->second.empty()) {
			float value = (float) SDL_atof(it->second.c_str());
			if (value > 0.0f) {
				p_target = value;
			}
		}
	};

	// "sensitivity" sets both axes; "sensitivity x"/"sensitivity y" override
	// per-axis.
	applySensitivity("third person camera:sensitivity", ThirdPersonCamera::InputHandler::s_mouseSensitivityX);
	ThirdPersonCamera::InputHandler::s_mouseSensitivityY = ThirdPersonCamera::InputHandler::s_mouseSensitivityX;
	applySensitivity("third person camera:sensitivity x", ThirdPersonCamera::InputHandler::s_mouseSensitivityX);
	applySensitivity("third person camera:sensitivity y", ThirdPersonCamera::InputHandler::s_mouseSensitivityY);

	auto invertIt = options.find("third person camera:invert y");
	if (invertIt != options.end()) {
		ThirdPersonCamera::InputHandler::s_invertY = (invertIt->second == "true" || invertIt->second == "1");
	}

	auto alwaysOnIt = options.find("third person camera:always on mouse look");
	if (alwaysOnIt != options.end()) {
		ThirdPersonCamera::InputHandler::s_alwaysOnMouseLook =
			(alwaysOnIt->second == "true" || alwaysOnIt->second == "1");
	}

	auto toggleIt = options.find("third person camera:toggle key");
	if (toggleIt != options.end() && !toggleIt->second.empty()) {
		ParseToggleBinding(toggleIt->second);
	}

	if (!s_camera) {
		s_camera = new ThirdPersonCamera::Controller();
	}
	s_camera->Enable();
}

void ThirdPersonCameraExt::HandleRegister()
{
	if (!s_registered && s_camera) {
		s_tickleAdapter = new Extensions::ThirdPersonCamera::TickleAdapter(s_camera);
		TickleManager()->RegisterClient(s_tickleAdapter, 10);
		s_registered = true;
	}
}

MxBool ThirdPersonCameraExt::HandleWorldEnable(LegoWorld* p_world, MxBool p_enable)
{
	if (!s_camera) {
		return FALSE;
	}

	if (p_enable) {
		s_camera->OnWorldEnabled(p_world);
		s_inIsleWorld = true;
	}
	else {
		s_camera->OnWorldDisabled(p_world);
		s_inIsleWorld = false;
	}

	return TRUE;
}

void ThirdPersonCameraExt::HandleActorEnter(IslePathActor* p_actor)
{
	if (s_camera) {
		if (static_cast<LegoPathActor*>(p_actor) == UserActor() &&
			GameState()->GetCurrentAct() != LegoGameState::e_act3) {
			s_inIsleWorld = true;
		}
		s_camera->OnActorEnter(p_actor);
	}
}

void ThirdPersonCameraExt::HandleActorExit(IslePathActor* p_actor)
{
	if (s_camera) {
		s_camera->OnActorExit(p_actor);
	}
}

void ThirdPersonCameraExt::HandleCamAnimEnd(LegoPathActor* p_actor)
{
	if (s_camera) {
		s_camera->OnCamAnimEnd(p_actor);
	}
}

void ThirdPersonCameraExt::HandleCamAnimTransform()
{
	if (s_camera) {
		s_camera->OnCamAnimTransform();
	}
}

MxBool ThirdPersonCameraExt::HandleListenerVelocity(float* p_velocity)
{
	if (s_camera && s_camera->GetListenerVelocity(p_velocity)) {
		return TRUE;
	}

	return FALSE;
}

void ThirdPersonCameraExt::OnSDLEvent(SDL_Event* p_event)
{
	bool isRelease = p_event->type == SDL_EVENT_MOUSE_BUTTON_UP || p_event->type == SDL_EVENT_FINGER_UP ||
					 p_event->type == SDL_EVENT_FINGER_CANCELED;
	if (!s_camera) {
		return;
	}

	bool blocked = TransitionManager()->GetTransitionType() != MxTransitionManager::e_idle || Lego()->IsPaused();
	bool excluded = !s_inIsleWorld || IsRestrictedArea(GameState()->m_currentArea);
	if ((excluded || blocked) && !isRelease) {
		if (p_event->type == SDL_EVENT_FINGER_DOWN && !excluded) {
			s_camera->TryClaimFinger(p_event->tfinger);
		}
		else if (p_event->type == SDL_EVENT_FINGER_MOTION) {
			s_camera->TrackTouchMotion(p_event->tfinger);
		}
		return;
	}

	s_camera->HandleSDLEventImpl(p_event);

	if (p_event->type == SDL_EVENT_MOUSE_BUTTON_UP && p_event->button.button == SDL_BUTTON_LEFT) {
		s_camera->SetLmbForwardEngaged(false);
	}

	bool sceneHolding = s_camera->IsSceneHoldingPlayer();
	if (s_camera->ConsumeAutoDisable() && !s_camera->IsAnimPlaying() && !sceneHolding) {
		s_camera->Disable(/*p_preserveTouch=*/true);
		if (s_camera->IsLeftButtonHeld()) {
			s_camera->SetLmbForwardEngaged(true);
		}
	}
	else if (s_camera->ConsumeAutoEnable() && !sceneHolding) {
		// Clear the movement system's touch state for camera-owned fingers only,
		// so any virtual thumbstick input from 1st-person mode is zeroed while
		// leaving a left-side movement finger intact.
		for (int i = 0; i < s_camera->GetTouchCount(); i++) {
			InputDevices()->ReleaseTouchFinger(s_camera->GetFingerID(i));
		}

		// Suppress camera gestures until finger positions re-sync to avoid
		// a camera jump from stale positions carried through the transition.
		s_camera->SuppressGestures();

		if (s_camera->IsEnabled() || !s_camera->CanActivate()) {
			return;
		}

		s_camera->SetOrbitDistance(ThirdPersonCamera::Controller::MIN_DISTANCE);
		s_camera->Enable();
		if (s_camera->IsActive() && s_camera->IsLeftButtonHeld()) {
			s_camera->SetLmbForwardEngaged(true);
		}
	}
}

MxBool ThirdPersonCameraExt::IsThirdPersonCameraActive()
{
	if (s_camera && s_camera->IsActive()) {
		return TRUE;
	}

	return FALSE;
}

MxBool ThirdPersonCameraExt::HandleTouchInput(SDL_Event* p_event)
{
	if (!s_camera || !s_camera->IsActive()) {
		return FALSE;
	}

	switch (p_event->type) {
	case SDL_EVENT_FINGER_DOWN:
		if (s_camera->TryClaimFinger(p_event->tfinger)) {
			return TRUE;
		}
		return FALSE;

	case SDL_EVENT_FINGER_MOTION:
		if (s_camera->IsFingerTracked(p_event->tfinger.fingerID)) {
			return TRUE;
		}
		return FALSE;

	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		s_camera->TryReleaseFinger(p_event->tfinger.fingerID);
		return FALSE;

	default:
		return FALSE;
	}
}

MxBool ThirdPersonCameraExt::HandleNavOverride(
	LegoNavController* p_nav,
	const Vector3& p_curPos,
	const Vector3& p_curDir,
	Vector3& p_newPos,
	Vector3& p_newDir,
	float p_deltaTime
)
{
	if (!s_camera) {
		return FALSE;
	}

	if (!s_camera->IsActive()) {
		if (s_camera->IsLmbForwardEngaged()) {
			CancelPendingClick();
			return s_camera->HandleFirstPersonForward(p_nav, p_curPos, p_curDir, p_newPos, p_newDir, p_deltaTime);
		}
		return FALSE;
	}

	if (s_camera->IsLmbHeldForMovement()) {
		CancelPendingClick();
	}

	return s_camera->HandleCameraRelativeMovement(p_nav, p_curPos, p_curDir, p_newPos, p_newDir, p_deltaTime);
}

void ThirdPersonCameraExt::CancelPendingClick()
{
	LegoInputManager* inputManager = InputManager();
	if (inputManager) {
		inputManager->StopAutoDragTimer();
		inputManager->m_leftButtonDown = FALSE;
	}
}

MxBool ThirdPersonCameraExt::HandlePtAtCamTarget(Vector3& p_target)
{
	if (!s_camera || !s_camera->IsActive() || !s_camera->GetPlayerROI() || s_camera->HasSceneTakenView()) {
		return FALSE;
	}

	p_target = s_camera->GetPlayerROI()->GetWorldPosition();
	return TRUE;
}

MxBool ThirdPersonCameraExt::HandleROIClick(LegoROI* p_rootROI, LegoEventNotificationParam& p_param)
{
	if (!s_camera) {
		return FALSE;
	}

	if (!s_camera->GetDisplayROI() || s_camera->GetDisplayROI() != p_rootROI) {
		return FALSE;
	}

	uint8_t changeType;
	int partIndex;
	if (!CharacterCustomizer::ResolveClickChangeType(changeType, partIndex, p_param.GetROI())) {
		return TRUE;
	}

	s_camera->ApplyCustomizeChange(changeType, static_cast<uint8_t>(partIndex >= 0 ? partIndex : 0xFF));

	LegoROI* effectROI = s_camera->GetDisplayROI();
	if (effectROI) {
		CharacterCustomizer::PlayClickSound(effectROI, s_camera->GetCustomizeState(), changeType == CHANGE_MOOD);
		if (!s_camera->IsInVehicle() && !s_camera->IsExtraAnimBlocking()) {
			s_camera->StopClickAnimation();
			MxU32 clickAnimId = CharacterCustomizer::PlayClickAnimation(effectROI, s_camera->GetCustomizeState());
			s_camera->SetClickAnimObjectId(clickAnimId);
		}
	}
	return TRUE;
}

MxBool ThirdPersonCameraExt::IsClonedCharacter(const char* p_name)
{
	if (!s_camera) {
		return FALSE;
	}

	if (s_camera->GetDisplayROI() != nullptr && !SDL_strcasecmp(s_camera->GetDisplayROI()->GetName(), p_name)) {
		return TRUE;
	}

	return FALSE;
}

ThirdPersonCamera::Controller* ThirdPersonCameraExt::GetCamera()
{
	return s_camera;
}

void ThirdPersonCameraExt::HandleSDLEvent(SDL_Event* p_event)
{
	Extension<ThirdPersonCameraExt>::Call(TP::HandleSDLEvent, p_event);
}
