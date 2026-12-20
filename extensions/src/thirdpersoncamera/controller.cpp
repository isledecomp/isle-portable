#include "extensions/thirdpersoncamera/controller.h"

#include "3dmanager/lego3dmanager.h"
#include "anim/legoanim.h"
#include "extensions/common/animutils.h"
#include "extensions/common/arearestriction.h"
#include "extensions/common/charactercustomizer.h"
#include "extensions/common/charactertables.h"
#include "extensions/common/constants.h"
#include "isle.h"
#include "islepathactor.h"
#include "legoactor.h"
#include "legoactors.h"
#include "legoanimationmanager.h"
#include "legocameracontroller.h"
#include "legogamestate.h"
#include "legoinputmanager.h"
#include "legonavcontroller.h"
#include "legopathactor.h"
#include "legopathboundary.h"
#include "legovideomanager.h"
#include "legoworld.h"
#include "misc.h"
#include "misc/legotree.h"
#include "mxgeometry/mxgeometry3d.h"
#include "mxgeometry/mxmatrix.h"
#include "mxmisc.h"
#include "mxtimer.h"
#include "mxtransitionmanager.h"
#include "pizza.h"
#include "realtime/vector.h"
#include "roi/legoroi.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>

using namespace Extensions;
using namespace Extensions::Common;
using namespace Extensions::ThirdPersonCamera;

static constexpr float SPEED_EPSILON = 0.01f;
static constexpr MxLong CAM_ANIM_HOLD_MS = 100;
static constexpr MxLong SCENE_QUIET_MS = 250;

static void ReaddROI(LegoROI& p_roi)
{
	VideoManager()->Get3DManager()->Remove(p_roi);
	VideoManager()->Get3DManager()->Add(p_roi);
}

static void PlaceOnBoundaryGround(LegoPathActor* p_actor)
{
	LegoPathBoundary* boundary = p_actor->GetBoundary();
	LegoROI* roi = p_actor->GetROI();
	if (!p_actor->GetController() || !boundary || !roi) {
		return;
	}

	Mx4DPointFloat& plane = *boundary->GetUp();
	if (SDL_fabsf(plane[1]) < OrbitCamera::MIN_GROUND_NORMAL_Y) {
		return;
	}

	MxMatrix transform(roi->GetLocal2World());
	transform[3][1] = -(plane[0] * transform[3][0] + plane[2] * transform[3][2] + plane[3]) / plane[1];
	roi->WrappedSetLocal2WorldWithWorldDataUpdate(transform);
	VideoManager()->Get3DManager()->Moved(*roi);
}

Controller::Controller()
	: m_animator(CharacterAnimatorConfig{/*.saveExtraAnimTransform=*/true, /*.propSuffix=*/0}), m_enabled(false),
	  m_active(false), m_pendingWorldTransition(false), m_yawReseedPending(false), m_animPlaying(false),
	  m_animLockDisplay(false), m_lmbForwardEngaged(false), m_playerROI(nullptr), m_mouseLookEnabled(true),
	  m_window(nullptr), m_camAnimTransformed(false), m_camAnimTime(0), m_hiddenByScene(false),
	  m_keepingSceneView(false), m_sceneQuietSince(-1)
{
}

void Controller::ToggleMouseLook()
{
	m_mouseLookEnabled = !m_mouseLookEnabled;
	UpdateMouseCapture();
}

void Controller::UpdateMouseCapture()
{
	if (!InputHandler::s_alwaysOnMouseLook) {
		return;
	}

	if (!m_window) {
		m_window = SDL_GetKeyboardFocus();
	}
	if (!m_window) {
		return;
	}

	bool want = WantsMouseLook();
	if (want == SDL_GetWindowRelativeMouseMode(m_window)) {
		return;
	}

	SDL_SetWindowRelativeMouseMode(m_window, want);
	if (!want) {
		// Drop the freed cursor in the middle of the window so it's easy to
		// find.
		int w = 0, h = 0;
		SDL_GetWindowSize(m_window, &w, &h);
		SDL_WarpMouseInWindow(m_window, w / 2.0f, h / 2.0f);
	}
}

void Controller::Enable()
{
	m_enabled = true;
	ReinitForCharacter();
}

void Controller::Disable(bool p_preserveTouch)
{
	m_enabled = false;
	Deactivate();
	if (!p_preserveTouch) {
		m_input.ResetTouchState();
	}
}

void Controller::CancelExternalAnim()
{
	if (m_animPlaying) {
		if (m_animStopCallback) {
			m_animStopCallback();
		}
		m_animPlaying = false;
		m_animStopCallback = nullptr;
	}
}

void Controller::Deactivate()
{
	// Stop external animation before destroying the display ROI
	CancelExternalAnim();

	if (m_active && m_playerROI) {
		m_playerROI->SetVisibility(FALSE);
		VideoManager()->Get3DManager()->Remove(*m_playerROI);
		m_orbit.RestoreFirstPersonCamera();
	}

	if (m_active && NavController()) {
		m_orbit.ReleaseNavigation(NavController());
	}

	m_active = false;
	m_pendingWorldTransition = false;
	m_yawReseedPending = false;
	m_keepingSceneView = false;
	m_lmbForwardEngaged = false;
	m_animator.StopROISounds();
	m_animator.StopClickAnimation();
	m_display.DestroyDisplayClone();
	m_playerROI = nullptr;
	m_animator.ClearRideAnimation();
	m_animator.ClearAll();
	m_orbit.ResetOrbitState();

	// Release the captured cursor immediately when the camera stops driving the
	// view.
	UpdateMouseCapture();
}

void Controller::OnActorEnter(IslePathActor* p_actor)
{
	LegoPathActor* userActor = UserActor();
	if (static_cast<LegoPathActor*>(p_actor) != userActor) {
		return;
	}

	// Prevent the previous actor from wandering on the path system with stale
	// spline state while the player is in a vehicle. Exit() will later call
	// SetBoundary() without updating m_destEdge, so any non-user-nav animation
	// with the old spline would use a mismatched boundary/edge pair.
	if (p_actor->m_previousActor) {
		p_actor->m_previousActor->SetWorldSpeed(0);
	}

	m_animator.SetCurrentVehicleType(DetectVehicleType(userActor));

	if (!m_enabled || IsRestrictedArea(GameState()->m_currentArea)) {
		return;
	}

	if (m_pendingWorldTransition && m_active && m_animator.GetCurrentVehicleType() == VEHICLE_NONE) {
		return;
	}

	// Stop external animation before modifying ride/display state —
	// the animation caller may hold a reference to the ride vehicle ROI.
	CancelExternalAnim();
	m_keepingSceneView = false;

	LegoROI* newROI = userActor->GetROI();
	if (!newROI) {
		return;
	}

	if (m_animator.GetCurrentVehicleType() != VEHICLE_NONE) {
		m_animator.ResetAnimState();
		if (IsLargeVehicle(m_animator.GetCurrentVehicleType()) ||
			m_animator.GetCurrentVehicleType() == VEHICLE_HELICOPTER) {
			if (m_playerROI) {
				m_playerROI->SetVisibility(FALSE);
				VideoManager()->Get3DManager()->Remove(*m_playerROI);
			}
			m_active = false;
			return;
		}

		if (!m_playerROI) {
			return;
		}

		m_active = true;
		m_orbit.ResetSmoothedSpeed();
		m_orbit.ApplyOrbitCamera();
		m_animator.BuildRideAnimation(m_animator.GetCurrentVehicleType(), m_playerROI);
		return;
	}

	newROI->SetVisibility(FALSE);
	if (!m_display.EnsureDisplayROI()) {
		return;
	}
	m_playerROI = m_display.GetDisplayROI();
	m_active = true;

	m_playerROI->SetVisibility(TRUE);

	ReaddROI(*m_playerROI);

	m_animator.InitAnimCaches(m_playerROI);
	m_animator.ResetAnimState();

	m_animator.ApplyIdleFrame0(m_playerROI);

	m_orbit.SetupCamera(userActor);
	m_yawReseedPending = true;
}

void Controller::OnActorExit(IslePathActor* p_actor)
{
	if (!m_enabled) {
		return;
	}

	// Stop external animation before clearing ride animation state —
	// the animation caller may hold a reference to the ride vehicle ROI.
	CancelExternalAnim();

	if (m_animator.GetCurrentVehicleType() != VEHICLE_NONE) {
		m_animator.ClearRideAnimation();
		m_animator.ClearAll();
		ReinitForCharacter(/*p_preserveCamera=*/true);
	}
	else if (m_active && static_cast<LegoPathActor*>(p_actor) == UserActor()) {
		if (m_playerROI) {
			m_playerROI->SetVisibility(FALSE);
			VideoManager()->Get3DManager()->Remove(*m_playerROI);
		}
		m_animator.ClearRideAnimation();
		m_animator.ClearAll();
		m_playerROI = nullptr;
		m_active = false;
	}
}

void Controller::OnCamAnimEnd(LegoPathActor* p_actor)
{
	m_pendingWorldTransition = false;
	m_camAnimTransformed = false;

	if (!m_active) {
		return;
	}

	PlaceOnBoundaryGround(p_actor);

	LegoROI* viewROI = VideoManager()->GetViewROI();
	if (viewROI && m_orbit.IsViewWhereApplied(viewROI->GetWorldPosition())) {
		m_orbit.SetupCamera(p_actor);
		return;
	}

	if (p_actor->GetROI()) {
		m_orbit.InitAbsoluteYaw(p_actor->GetROI());
	}

	m_orbit.RestoreFirstPersonCamera();
	m_keepingSceneView = true;
	m_sceneQuietSince = -1;

	if (m_playerROI) {
		m_hiddenByScene = true;
		SetDisplayVisibility(FALSE);
	}
}

void Controller::Tick(float p_deltaTime)
{
	// Keep the OS cursor capture in sync with the camera's active state every
	// frame, so it engages when roaming the island and releases in
	// menus/restricted areas.
	UpdateMouseCapture();

	if (IsRestrictedArea(GameState()->m_currentArea)) {
		return;
	}

	if (!m_display.IsDisplayActorFrozen()) {
		LegoPathActor* userActor = UserActor();
		if (userActor) {
			uint8_t actorId = static_cast<LegoActor*>(userActor)->GetActorId();
			if (IsValidActorId(actorId)) {
				uint8_t derived = actorId - 1;
				if (derived != m_display.GetDisplayActorIndex()) {
					m_display.SetDisplayActorIndex(derived);
				}
			}
		}
	}

	if (!m_active && m_enabled && m_pendingWorldTransition && UserActor() && UserActor()->GetROI()) {
		ReinitForCharacter();

		if (!m_active) {
			m_pendingWorldTransition = false;
		}
	}

	if (!m_active) {
		return;
	}

	if (!m_playerROI) {
		return;
	}

	if (m_pendingWorldTransition || m_yawReseedPending) {
		m_pendingWorldTransition = false;
		m_yawReseedPending = false;
		LegoPathActor* actor = UserActor();
		if (actor && actor->GetROI()) {
			m_orbit.InitAbsoluteYaw(actor->GetROI());
		}
	}

	if (m_keepingSceneView) {
		if (!IsSceneSequenceOver()) {
			m_sceneQuietSince = -1;
		}
		else if (m_sceneQuietSince < 0) {
			m_sceneQuietSince = Timer()->GetTime();
		}
		else if (Timer()->GetTime() - m_sceneQuietSince > SCENE_QUIET_MS) {
			ReleaseSceneView();
		}
	}

	if (IsDrivingCamera()) {
		m_orbit.ApplyOrbitCamera();
	}

	if (HasSceneTakenView()) {
		m_hiddenByScene = true;
		SetDisplayVisibility(FALSE);
		return;
	}

	if (m_hiddenByScene) {
		m_hiddenByScene = false;
		SetDisplayVisibility(TRUE);
	}

	// Small vehicle with ride animation (skip when external animation is active —
	// the animation controller handles positioning the player and vehicle ROI)
	if (m_animator.GetCurrentVehicleType() != VEHICLE_NONE && !m_animPlaying) {
		m_animator.StopClickAnimation();
		if (m_animator.GetRideAnim() && m_animator.GetRideRoiMap()) {
			LegoPathActor* actor = UserActor();
			if (!actor || !actor->GetROI()) {
				return;
			}

			AnimUtils::EnsureROIMapVisibility(m_animator.GetRideRoiMap(), m_animator.GetRideRoiMapSize());

			float speed = actor->GetWorldSpeed();
			if (SDL_fabsf(speed) > SPEED_EPSILON) {
				m_animator.SetAnimTime(m_animator.GetAnimTime() + p_deltaTime * CharacterAnimator::ANIM_TIME_SCALE);
			}

			MxMatrix transform(actor->GetROI()->GetLocal2World());
			AnimUtils::FlipMatrixDirection(transform);

			m_playerROI->WrappedSetLocal2WorldWithWorldDataUpdate(transform);
			m_playerROI->SetVisibility(TRUE);

			float duration = (float) m_animator.GetRideAnim()->GetDuration();
			if (duration > 0.0f) {
				float timeInCycle =
					m_animator.GetAnimTime() - duration * SDL_floorf(m_animator.GetAnimTime() / duration);

				AnimUtils::ApplyTree(
					m_animator.GetRideAnim(),
					transform,
					(LegoTime) timeInCycle,
					m_animator.GetRideRoiMap()
				);
			}
		}
		return;
	}

	LegoPathActor* userActor = UserActor();
	if (!userActor) {
		return;
	}

	// When performing in an external animation, prevent movement and skip display updates
	// (the animation drives positioning). Spectators are free to move.
	if (m_animPlaying && m_animLockDisplay) {
		userActor->SetWorldSpeed(0.0f);
		NavController()->SetLinearVel(0.0f);
		return;
	}

	// Sync display clone position from native ROI
	if (m_display.GetDisplayROI() && m_display.GetDisplayROI() == m_playerROI) {
		m_display.SyncTransformFromNative(userActor->GetROI());
	}

	float speed = userActor->GetWorldSpeed();
	bool isMoving = SDL_fabsf(speed) > SPEED_EPSILON;
	if (m_animator.IsExtraAnimBlocking()) {
		isMoving = false;
		userActor->SetWorldSpeed(0.0f);
		NavController()->SetLinearVel(0.0f);
	}

	m_animator.Tick(p_deltaTime, m_playerROI, isMoving);
}

void Controller::SetWalkAnimId(uint8_t p_walkAnimId)
{
	m_animator.SetWalkAnimId(p_walkAnimId, m_active ? m_playerROI : nullptr);
}

void Controller::SetIdleAnimId(uint8_t p_idleAnimId)
{
	m_animator.SetIdleAnimId(p_idleAnimId, m_active ? m_playerROI : nullptr);
}

bool Controller::IsExtraAnimBlocking() const
{
	return m_animator.IsExtraAnimBlocking();
}

int8_t Controller::GetFrozenExtraAnimId() const
{
	return m_animator.GetFrozenExtraAnimId();
}

void Controller::TriggerExtraAnim(uint8_t p_id)
{
	if (!m_active) {
		return;
	}

	LegoPathActor* userActor = UserActor();
	if (!userActor) {
		return;
	}

	bool isMoving = SDL_fabsf(userActor->GetWorldSpeed()) > SPEED_EPSILON;
	if (m_animator.IsExtraAnimBlocking()) {
		isMoving = false;
	}
	m_animator.TriggerExtraAnim(p_id, m_playerROI, isMoving);
}

void Controller::StopClickAnimation()
{
	m_animator.StopClickAnimation();
}

void Controller::OnWorldEnabled(LegoWorld* p_world)
{
	if (!p_world) {
		return;
	}

	if (!m_enabled) {
		return;
	}

	if (IsRestrictedArea(GameState()->m_currentArea)) {
		Deactivate();
		m_input.ResetTouchState();
		return;
	}

	m_animator.ClearAll();

	m_orbit.ResetOrbitState();

	m_pendingWorldTransition = true;

	ReinitForCharacter();
}

void Controller::OnWorldDisabled(LegoWorld* p_world)
{
	if (!p_world) {
		return;
	}

	// Stop external animation before destroying the display ROI
	CancelExternalAnim();

	if (m_active && p_world->GetCameraController()) {
		OrbitCamera::SetFirstPersonTransform(p_world);
	}

	m_active = false;
	m_pendingWorldTransition = false;
	m_keepingSceneView = false;
	m_playerROI = nullptr;
	m_animator.StopROISounds();
	m_animator.StopClickAnimation();
	m_display.DestroyDisplayClone();
	m_animator.ClearRideAnimation();
	m_animator.ClearAll();
}

MxBool Controller::HandleCameraRelativeMovement(
	LegoNavController* p_nav,
	const Vector3& p_curPos,
	const Vector3& p_curDir,
	Vector3& p_newPos,
	Vector3& p_newDir,
	float p_deltaTime
)
{
	if (m_keepingSceneView) {
		if (IsMovementBlocked() || !m_orbit.HasMovementInput(m_input.IsLmbHeldForMovement())) {
			p_newPos = p_curPos;
			p_newDir = p_curDir;
			p_nav->m_linearVel = 0.0f;
			p_nav->m_rotationalVel = 0.0f;
			return TRUE;
		}

		ReleaseSceneView();
	}

	return m_orbit.HandleCameraRelativeMovement(
		p_nav,
		p_curPos,
		p_curDir,
		p_newPos,
		p_newDir,
		p_deltaTime,
		IsMovementBlocked(),
		m_input.IsLmbHeldForMovement()
	);
}

void Controller::HandleSDLEventImpl(SDL_Event* p_event)
{
	if (InputHandler::s_alwaysOnMouseLook) {
		if (p_event->type == SDL_EVENT_KEY_DOWN && !p_event->key.repeat &&
			InputHandler::s_toggleKey != SDLK_UNKNOWN && p_event->key.key == InputHandler::s_toggleKey) {
			ToggleMouseLook();
			return;
		}
		if (p_event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && InputHandler::s_toggleMouseButton != 0 &&
			p_event->button.button == InputHandler::s_toggleMouseButton) {
			ToggleMouseLook();
			return;
		}
	}

	float yaw = m_orbit.GetAbsoluteYaw();
	float pitch = m_orbit.GetOrbitPitch();
	float distance = m_orbit.GetOrbitDistance();

	m_input.HandleSDLEvent(p_event, m_orbit, m_active, WantsMouseLook());

	bool orbitChanged =
		yaw != m_orbit.GetAbsoluteYaw() || pitch != m_orbit.GetOrbitPitch() || distance != m_orbit.GetOrbitDistance();
	if (m_keepingSceneView && orbitChanged && !IsUserActorHeldByScene()) {
		ReleaseSceneView();
	}
}

MxBool Controller::HandleFirstPersonForward(
	LegoNavController* p_nav,
	const Vector3& p_curPos,
	const Vector3& p_curDir,
	Vector3& p_newPos,
	Vector3& p_newDir,
	float p_deltaTime
)
{
	if (IsMovementBlocked()) {
		p_nav->m_linearVel = 0.0f;
		p_nav->m_rotationalVel = 0.0f;
		p_newPos = p_curPos;
		p_newDir = p_curDir;
		return TRUE;
	}

	float accel = p_nav->m_maxLinearAccel;
	p_nav->m_linearVel += accel * p_deltaTime;
	if (p_nav->m_linearVel > p_nav->m_maxLinearVel) {
		p_nav->m_linearVel = p_nav->m_maxLinearVel;
	}

	float speed = p_nav->m_linearVel * p_deltaTime;
	p_newPos[0] = p_curPos[0] + p_curDir[0] * speed;
	p_newPos[1] = p_curPos[1] + p_curDir[1] * speed;
	p_newPos[2] = p_curPos[2] + p_curDir[2] * speed;
	p_newDir = p_curDir;

	p_nav->m_rotationalVel = 0.0f;
	if (p_nav->m_targetLinearVel == 0.0f) {
		p_nav->m_linearAccel = p_nav->m_maxLinearDeccel;
	}
	if (p_nav->m_targetRotationalVel == 0.0f) {
		p_nav->m_rotationalAccel = p_nav->m_maxRotationalDeccel;
	}
	return TRUE;
}

void Controller::ReinitForCharacter(bool p_preserveCamera)
{
	m_keepingSceneView = false;

	if (!GameState() || IsRestrictedArea(GameState()->m_currentArea)) {
		m_active = false;
		return;
	}

	LegoPathActor* userActor = UserActor();
	if (!userActor) {
		m_active = false;
		return;
	}

	LegoROI* roi = userActor->GetROI();
	if (!roi) {
		m_active = false;
		return;
	}

	int8_t vehicleType = DetectVehicleType(userActor);
	m_animator.SetCurrentVehicleType(vehicleType);

	if (vehicleType == VEHICLE_HELICOPTER || (vehicleType != VEHICLE_NONE && IsLargeVehicle(vehicleType))) {
		m_active = false;
		m_pendingWorldTransition = false;
		return;
	}

	PlaceOnBoundaryGround(userActor);

	if (vehicleType != VEHICLE_NONE) {
		if (!m_display.EnsureDisplayROI()) {
			m_active = false;
			return;
		}
		m_playerROI = m_display.GetDisplayROI();

		if (!m_playerROI) {
			m_active = false;
			return;
		}

		m_pendingWorldTransition = false;

		ReaddROI(*m_playerROI);
		m_active = true;
		m_orbit.SetupCamera(userActor);
		m_animator.BuildRideAnimation(vehicleType, m_playerROI);
		return;
	}

	roi->SetVisibility(FALSE);
	if (!m_display.EnsureDisplayROI()) {
		m_active = false;
		return;
	}
	m_playerROI = m_display.GetDisplayROI();

	m_playerROI->SetVisibility(TRUE);

	ReaddROI(*m_playerROI);

	m_animator.InitAnimCaches(m_playerROI);
	m_animator.ResetAnimState();
	m_active = true;

	m_animator.ApplyIdleFrame0(m_playerROI);

	if (!m_pendingWorldTransition) {
		if (p_preserveCamera && m_orbit.HasAppliedView()) {
			m_orbit.ResetSmoothedSpeed();
			m_orbit.ApplyOrbitCamera();
		}
		else {
			m_orbit.SetupCamera(userActor);
		}
	}
}

void Controller::OnCamAnimTransform()
{
	m_camAnimTransformed = true;
	m_camAnimTime = Timer()->GetTime();
}

bool Controller::IsCamAnimPlaying() const
{
	return m_camAnimTransformed && Timer()->GetTime() - m_camAnimTime <= CAM_ANIM_HOLD_MS;
}

bool Controller::IsUserActorHeldByScene() const
{
	if (IsCamAnimPlaying()) {
		return true;
	}

	LegoPathActor* userActor = UserActor();
	return userActor && (userActor->GetActorState() == LegoPathActor::c_disabled || !userActor->GetController());
}

bool Controller::IsSceneHoldingPlayer() const
{
	return !m_animPlaying && IsUserActorHeldByScene();
}

bool Controller::HasSceneTakenView() const
{
	if (m_keepingSceneView) {
		return true;
	}

	if (!IsSceneHoldingPlayer()) {
		return false;
	}

	LegoROI* viewROI = VideoManager()->GetViewROI();
	if (!viewROI) {
		return true;
	}

	return !m_orbit.IsViewWhereApplied(viewROI->GetWorldPosition());
}

bool Controller::IsDrivingCamera() const
{
	return m_active && m_playerROI && !(m_animPlaying && m_animLockDisplay) && !IsUserActorHeldByScene() &&
		   !m_keepingSceneView;
}

bool Controller::IsMovementBlocked() const
{
	return m_animator.IsExtraAnimBlocking() || (m_animPlaying && m_animLockDisplay) ||
		   TransitionManager()->GetTransitionType() != MxTransitionManager::e_idle;
}

bool Controller::WantsMouseLook() const
{
	return m_enabled && m_active && m_mouseLookEnabled && !IsSceneHoldingPlayer() && !m_keepingSceneView;
}

void Controller::ReleaseSceneView()
{
	m_keepingSceneView = false;

	LegoPathActor* userActor = UserActor();
	if (m_active && userActor) {
		m_orbit.SetupCamera(userActor);
	}

	if (m_hiddenByScene && m_playerROI) {
		m_hiddenByScene = false;
		SetDisplayVisibility(TRUE);
	}
}

void Controller::SetDisplayVisibility(MxBool p_visible)
{
	m_playerROI->SetVisibility(p_visible);

	LegoROI* vehicleROI = m_animator.GetRideVehicleROI();
	if (vehicleROI) {
		vehicleROI->SetVisibility(p_visible);
	}
}

bool Controller::GetListenerVelocity(float* p_velocity) const
{
	if (!IsDrivingCamera()) {
		return false;
	}

	LegoPathActor* userActor = UserActor();
	if (!userActor || !userActor->GetROI()) {
		return false;
	}

	const float* direction = userActor->GetROI()->GetWorldDirection();
	float speed = userActor->GetWorldSpeed();
	p_velocity[0] = direction[0] * speed;
	p_velocity[1] = direction[1] * speed;
	p_velocity[2] = direction[2] * speed;
	return true;
}

static bool IsPointerHeld()
{
	if (SDL_GetMouseState(NULL, NULL) != 0) {
		return true;
	}

	int deviceCount = 0;
	SDL_TouchID* devices = SDL_GetTouchDevices(&deviceCount);
	int fingerCount = 0;
	for (int i = 0; i < deviceCount && fingerCount == 0; i++) {
		SDL_free(SDL_GetTouchFingers(devices[i], &fingerCount));
	}
	SDL_free(devices);
	return fingerCount > 0;
}

bool Controller::IsSceneSequenceOver() const
{
	if (m_animPlaying || IsUserActorHeldByScene() || !g_isWorldActive) {
		return false;
	}

	LegoPathActor* userActor = UserActor();
	if (!userActor || !userActor->GetUserNavFlag() || userActor->GetActorState() != LegoPathActor::c_initial) {
		return false;
	}

	if (TransitionManager()->GetTransitionType() != MxTransitionManager::e_idle) {
		return false;
	}

	LegoInputManager* inputManager = InputManager();
	if (inputManager && inputManager->m_leftButtonDown && !inputManager->m_dragging && IsPointerHeld()) {
		return false;
	}

	LegoAnimationManager* animationManager = AnimationManager();
	if (animationManager && animationManager->m_animRunning) {
		return false;
	}

	Act1State* act1State = (Act1State*) GameState()->GetState("Act1State");
	if (!act1State || act1State->m_state == Act1State::e_none) {
		return true;
	}

	PizzaMissionState* pizzaState = (PizzaMissionState*) GameState()->GetState("PizzaMissionState");
	return act1State->m_state == Act1State::e_pizza && pizzaState &&
		   pizzaState->m_state == PizzaMissionState::e_delivering;
}

bool Controller::CanActivate() const
{
	if (!GameState() || IsRestrictedArea(GameState()->m_currentArea)) {
		return false;
	}

	LegoPathActor* userActor = UserActor();
	if (!userActor || !userActor->GetROI()) {
		return false;
	}

	return !IsLargeVehicle(DetectVehicleType(userActor));
}
