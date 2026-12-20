#include "extensions/thirdpersoncamera/orbitcamera.h"

#include "extensions/common/characteranimator.h"
#include "legocameracontroller.h"
#include "legoinputmanager.h"
#include "legonavcontroller.h"
#include "legopathactor.h"
#include "legopathboundary.h"
#include "legovideomanager.h"
#include "legoworld.h"
#include "misc.h"
#include "mxgeometry/mxmatrix.h"
#include "realtime/vector.h"
#include "roi/legoroi.h"

using namespace Extensions::ThirdPersonCamera;

OrbitCamera::OrbitCamera()
	: m_orbitPitch(DEFAULT_ORBIT_PITCH), m_orbitDistance(DEFAULT_ORBIT_DISTANCE), m_absoluteYaw(DEFAULT_ORBIT_YAW),
	  m_smoothedSpeed(0.0f), m_lastMoveDirX(0.0f), m_lastMoveDirZ(0.0f), m_moveOpposesFacing(false),
	  m_hasAppliedView(false)
{
}

void OrbitCamera::ComputeOrbitVectors(float p_yaw, Mx3DPointFloat& p_at, Mx3DPointFloat& p_dir, Mx3DPointFloat& p_up)
	const
{
	float cosP = SDL_cosf(m_orbitPitch);
	float sinP = SDL_sinf(m_orbitPitch);
	float sinY = SDL_sinf(p_yaw);
	float cosY = SDL_cosf(p_yaw);

	p_at = Mx3DPointFloat(
		m_orbitDistance * sinY * cosP,
		ORBIT_TARGET_HEIGHT + m_orbitDistance * sinP,
		-m_orbitDistance * cosY * cosP
	);

	p_dir = Mx3DPointFloat(-sinY * cosP, -sinP, cosY * cosP);

	p_up = Mx3DPointFloat(0.0f, 1.0f, 0.0f);
}

float OrbitCamera::GetLocalYaw(LegoROI* p_roi) const
{
	if (p_roi) {
		const float* dir = p_roi->GetWorldDirection();
		float playerWorldYaw = SDL_atan2f(-dir[0], dir[2]);
		return m_absoluteYaw - playerWorldYaw;
	}
	return m_absoluteYaw;
}

void OrbitCamera::InitAbsoluteYaw(LegoROI* p_roi)
{
	const float* dir = p_roi->GetWorldDirection();
	m_absoluteYaw = SDL_atan2f(-dir[0], dir[2]) + DEFAULT_ORBIT_YAW;
}

void OrbitCamera::SetupCamera(LegoPathActor* p_actor)
{
	LegoWorld* world = CurrentWorld();
	if (!world || !world->GetCameraController()) {
		return;
	}

	LegoROI* roi = p_actor->GetROI();
	if (roi) {
		InitAbsoluteYaw(roi);
	}
	m_smoothedSpeed = 0.0f;

	Mx3DPointFloat at, camDir, up;
	ComputeOrbitVectors(DEFAULT_ORBIT_YAW, at, camDir, up);

	world->GetCameraController()->SetWorldTransform(at, camDir, up);
	p_actor->TransformPointOfView();
	RecordAppliedView();
}

void OrbitCamera::ApplyOrbitCamera()
{
	LegoPathActor* actor = UserActor();
	LegoWorld* world = CurrentWorld();
	if (!actor || !world || !world->GetCameraController()) {
		return;
	}

	float localYaw = GetLocalYaw(actor->GetROI());

	Mx3DPointFloat at, camDir, up;
	ComputeOrbitVectors(localYaw, at, camDir, up);

	world->GetCameraController()->SetWorldTransform(at, camDir, up);
	actor->TransformPointOfView();
	RecordAppliedView();
}

void OrbitCamera::ResetOrbitState()
{
	m_orbitPitch = DEFAULT_ORBIT_PITCH;
	m_orbitDistance = DEFAULT_ORBIT_DISTANCE;
	m_absoluteYaw = DEFAULT_ORBIT_YAW;
	m_smoothedSpeed = 0.0f;
	m_hasAppliedView = false;
}

void OrbitCamera::ClampPitch()
{
	if (m_orbitPitch < MIN_PITCH) {
		m_orbitPitch = MIN_PITCH;
	}
	if (m_orbitPitch > MAX_PITCH) {
		m_orbitPitch = MAX_PITCH;
	}
}

void OrbitCamera::ClampDistance()
{
	if (m_orbitDistance < SWITCH_TO_FIRST_PERSON_DISTANCE) {
		m_orbitDistance = SWITCH_TO_FIRST_PERSON_DISTANCE;
	}
	if (m_orbitDistance > MAX_DISTANCE) {
		m_orbitDistance = MAX_DISTANCE;
	}
}

void OrbitCamera::RestoreFirstPersonCamera()
{
	LegoPathActor* userActor = UserActor();
	LegoWorld* world = CurrentWorld();

	if (userActor && world && world->GetCameraController()) {
		SetFirstPersonTransform(world);
		userActor->TransformPointOfView();
	}
}

void OrbitCamera::SetFirstPersonTransform(LegoWorld* p_world)
{
	static const Mx3DPointFloat eyeOffset(0.0f, 1.25f, 0.0f);
	static const Mx3DPointFloat forward(0.0f, 0.0f, 1.0f);
	static const Mx3DPointFloat up(0.0f, 1.0f, 0.0f);
	p_world->GetCameraController()->SetWorldTransform(eyeOffset, forward, up);
}

MxBool OrbitCamera::HandleCameraRelativeMovement(
	LegoNavController* p_nav,
	const Vector3& p_curPos,
	const Vector3& p_curDir,
	Vector3& p_newPos,
	Vector3& p_newDir,
	float p_deltaTime,
	bool p_isBlocked,
	bool p_lmbHeld
)
{
	float moveDirX, moveDirZ;
	float moveDirLen = ReadMovementInput(p_lmbHeld, moveDirX, moveDirZ);
	bool hasInput = moveDirLen > MOVEMENT_DIR_EPSILON;

	if (p_isBlocked) {
		hasInput = false;
		m_smoothedSpeed = 0.0f;
	}

	if (hasInput) {
		moveDirX /= moveDirLen;
		moveDirZ /= moveDirLen;
		m_lastMoveDirX = moveDirX;
		m_lastMoveDirZ = moveDirZ;
	}
	else if (m_lastMoveDirX * p_curDir[0] + m_lastMoveDirZ * p_curDir[2] < 0.0f) {
		m_smoothedSpeed = 0.0f;
	}

	float maxSpeed = p_nav->m_maxLinearVel;
	if (hasInput) {
		float accel = p_nav->m_maxLinearAccel;
		m_smoothedSpeed += accel * p_deltaTime;
		if (m_smoothedSpeed > maxSpeed) {
			m_smoothedSpeed = maxSpeed;
		}
	}
	else {
		float decel = p_nav->m_maxLinearDeccel;
		m_smoothedSpeed -= decel * p_deltaTime;
		if (m_smoothedSpeed < 0.0f) {
			m_smoothedSpeed = 0.0f;
		}
	}

	if (m_smoothedSpeed < p_nav->m_zeroThreshold && !hasInput) {
		m_smoothedSpeed = 0.0f;
		p_newPos = p_curPos;
		p_newDir = p_curDir;
	}
	else {
		float speed = m_smoothedSpeed * p_deltaTime;
		if (hasInput) {
			p_newPos[0] = p_curPos[0] + moveDirX * speed;
			p_newPos[1] = p_curPos[1] + p_curDir[1] * speed;
			p_newPos[2] = p_curPos[2] + moveDirZ * speed;

			LegoPathActor* userActor = UserActor();
			LegoPathBoundary* boundary = userActor ? userActor->GetBoundary() : nullptr;
			if (boundary) {
				Mx4DPointFloat& plane = *boundary->GetUp();
				if (SDL_fabsf(plane[1]) >= MIN_GROUND_NORMAL_Y) {
					p_newPos[1] = p_curPos[1] - (plane[0] * moveDirX + plane[2] * moveDirZ) * speed / plane[1];
				}
			}

			float targetYaw = SDL_atan2f(-moveDirX, moveDirZ);
			float currentYaw = SDL_atan2f(-p_curDir[0], p_curDir[2]);
			float angleDiff = targetYaw - currentYaw;

			while (angleDiff > SDL_PI_F) {
				angleDiff -= 2.0f * SDL_PI_F;
			}
			while (angleDiff < -SDL_PI_F) {
				angleDiff += 2.0f * SDL_PI_F;
			}

			float maxTurn = CHARACTER_TURN_RATE * p_deltaTime;
			if (SDL_fabsf(angleDiff) > maxTurn) {
				angleDiff = angleDiff > 0 ? maxTurn : -maxTurn;
			}

			float newYaw = currentYaw + angleDiff;
			p_newDir[0] = -SDL_sinf(newYaw);
			p_newDir[1] = p_curDir[1];
			p_newDir[2] = SDL_cosf(newYaw);
		}
		else {
			p_newPos[0] = p_curPos[0] + p_curDir[0] * speed;
			p_newPos[1] = p_curPos[1] + p_curDir[1] * speed;
			p_newPos[2] = p_curPos[2] + p_curDir[2] * speed;
			p_newDir = p_curDir;
		}
	}

	m_moveOpposesFacing = hasInput && moveDirX * p_newDir[0] + moveDirZ * p_newDir[2] < 0.0f;
	p_nav->m_linearVel = m_smoothedSpeed;
	p_nav->m_rotationalVel = 0.0f;

	LegoWorld* world = CurrentWorld();
	if (world && world->GetCameraController()) {
		float newPlayerYaw = SDL_atan2f(-p_newDir[0], p_newDir[2]);
		float localYaw = m_absoluteYaw - newPlayerYaw;

		Mx3DPointFloat at, camDir, camUp;
		ComputeOrbitVectors(localYaw, at, camDir, camUp);

		world->GetCameraController()->SetWorldTransform(at, camDir, camUp);
	}

	return TRUE;
}

void OrbitCamera::RecordAppliedView()
{
	LegoROI* viewROI = VideoManager()->GetViewROI();
	if (viewROI) {
		m_appliedView = Mx3DPointFloat(
			viewROI->GetWorldPosition()[0],
			viewROI->GetWorldPosition()[1],
			viewROI->GetWorldPosition()[2]
		);
		m_hasAppliedView = true;
	}
}

bool OrbitCamera::IsViewWhereApplied(const float* p_viewPosition) const
{
	if (!m_hasAppliedView) {
		return false;
	}

	float distanceSquared = 0.0f;
	for (int i = 0; i < 3; i++) {
		float delta = p_viewPosition[i] - m_appliedView[i];
		distanceSquared += delta * delta;
	}

	return distanceSquared <= VIEW_MOVED_TOLERANCE * VIEW_MOVED_TOLERANCE;
}

bool OrbitCamera::HasMovementInput(bool p_lmbHeld) const
{
	float moveDirX, moveDirZ;
	return ReadMovementInput(p_lmbHeld, moveDirX, moveDirZ) > MOVEMENT_DIR_EPSILON;
}

float OrbitCamera::ReadMovementInput(bool p_lmbHeld, float& p_moveDirX, float& p_moveDirZ) const
{
	LegoInputManager* inputManager = InputManager();
	MxU32 keyFlags = 0;
	if (!inputManager || inputManager->GetNavigationKeyStates(keyFlags) == FAILURE) {
		keyFlags = 0;
	}

	float camForwardX = -SDL_sinf(m_absoluteYaw);
	float camForwardZ = SDL_cosf(m_absoluteYaw);
	float camRightX = SDL_cosf(m_absoluteYaw);
	float camRightZ = SDL_sinf(m_absoluteYaw);

	p_moveDirX = 0.0f;
	p_moveDirZ = 0.0f;

	if (keyFlags & LegoInputManager::c_up) {
		p_moveDirX += camForwardX;
		p_moveDirZ += camForwardZ;
	}
	if (keyFlags & LegoInputManager::c_down) {
		p_moveDirX -= camForwardX;
		p_moveDirZ -= camForwardZ;
	}
	if (keyFlags & LegoInputManager::c_left) {
		p_moveDirX -= camRightX;
		p_moveDirZ -= camRightZ;
	}
	if (keyFlags & LegoInputManager::c_right) {
		p_moveDirX += camRightX;
		p_moveDirZ += camRightZ;
	}
	if (p_lmbHeld) {
		p_moveDirX += camForwardX;
		p_moveDirZ += camForwardZ;
	}

	if (keyFlags == 0 && !p_lmbHeld && inputManager) {
		MxU32 joystickX, joystickY, povPosition;
		DWORD buttonState;
		if (inputManager->GetJoystickState(&joystickX, &joystickY, &buttonState, &povPosition) == SUCCESS) {
			float jx = (joystickX - JOYSTICK_CENTER) / JOYSTICK_CENTER;
			float jy = -(joystickY - JOYSTICK_CENTER) / JOYSTICK_CENTER;

			if (SDL_fabsf(jx) < JOYSTICK_DEAD_ZONE) {
				jx = 0.0f;
			}
			if (SDL_fabsf(jy) < JOYSTICK_DEAD_ZONE) {
				jy = 0.0f;
			}

			p_moveDirX += camForwardX * jy + camRightX * jx;
			p_moveDirZ += camForwardZ * jy + camRightZ * jx;
		}
	}

	return SDL_sqrtf(p_moveDirX * p_moveDirX + p_moveDirZ * p_moveDirZ);
}

void OrbitCamera::ReleaseNavigation(LegoNavController* p_nav)
{
	if (p_nav->m_targetLinearVel == 0.0f) {
		p_nav->m_linearAccel = p_nav->m_maxLinearDeccel;
	}
	if (p_nav->m_targetRotationalVel == 0.0f) {
		p_nav->m_rotationalAccel = p_nav->m_maxRotationalDeccel;
	}
	if (m_moveOpposesFacing) {
		p_nav->m_linearVel = 0.0f;
	}
	m_moveOpposesFacing = false;
}
