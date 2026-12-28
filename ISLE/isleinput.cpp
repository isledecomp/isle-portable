#define INITGUID

#include "isleinput.h"

#include "realtime/matrix4d.inl.h"
#include "realtime/vectorlength.inl.h"
#include "realtime/orientableroi.h"

#include "3dmanager/lego3dmanager.h"
#include "isleapp.h"
#include "legocameracontroller.h"
#include "legoeventnotificationparam.h"
#include "legoinputdevices.h"
#include "legoinputmanager.h"
#include "legomain.h"
#include "legovideomanager.h"
#include "misc.h"
#include "mxutilities.h"
#include "platform/platform.h"

#include <array>
#include <miniwin/miniwindevice.h>
#include <optional>
#include <utility>
#include <vec.h>

static MxFloat g_lastJoystickMouseX = 0;
static MxFloat g_lastJoystickMouseY = 0;
static MxFloat g_lastMouseX = 320;
static MxFloat g_lastMouseY = 240;
static MxBool g_mouseWarped = FALSE;

struct TouchDrag {
	SDL_TouchID m_device;
	SDL_FingerID m_finger;
	MxU32 m_camera;
	bool m_interrupted;

	bool Matches(const SDL_TouchFingerEvent& p_event) const
	{
		return m_device == p_event.touchID && m_finger == p_event.fingerID;
	}
};

static std::optional<TouchDrag> g_touchDrag;

bool g_dpadUp = false;
bool g_dpadDown = false;
bool g_dpadLeft = false;
bool g_dpadRight = false;

static MxS32 g_cpadX = 0;
static MxS32 g_cpadY = 0;
static MxS32 g_cstickX = 0;
static MxS32 g_cstickY = 0;

IDirect3DRMMiniwinDevice* GetD3DRMMiniwinDevice()
{
	LegoVideoManager* videoManager = LegoOmni::GetInstance()->GetVideoManager();
	if (!videoManager) {
		return nullptr;
	}
	Lego3DManager* lego3DManager = videoManager->Get3DManager();
	if (!lego3DManager) {
		return nullptr;
	}
	Lego3DView* lego3DView = lego3DManager->GetLego3DView();
	if (!lego3DView) {
		return nullptr;
	}
	Tgl::Device* tglDevice = lego3DView->GetDevice();
	if (!tglDevice) {
		return nullptr;
	}
	IDirect3DRMDevice2* d3drmdev = *(IDirect3DRMDevice2**) tglDevice->ImplementationDataPtr();
	if (!d3drmdev) {
		return nullptr;
	}
	IDirect3DRMMiniwinDevice* d3drmMiniwinDev = nullptr;
	if (!SUCCEEDED(d3drmdev->QueryInterface(IID_IDirect3DRMMiniwinDevice, (void**) &d3drmMiniwinDev))) {
		return nullptr;
	}
	return d3drmMiniwinDev;
}

static SDL_GamepadButton GetGamepadClickButton(SDL_JoystickID p_joystickID)
{
	SDL_Gamepad* gamepad = SDL_GetGamepadFromID(p_joystickID);
	if (gamepad && SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_EAST) == SDL_GAMEPAD_BUTTON_LABEL_A) {
		return SDL_GAMEPAD_BUTTON_EAST;
	}
	return SDL_GAMEPAD_BUTTON_SOUTH;
}

static void ShowSystemCursor()
{
	SDL_ShowCursor();
	g_isle->SetDrawCursor(FALSE);
	if (VideoManager()) {
		VideoManager()->SetCursorBitmap(NULL);
	}
}

static void HideSystemCursorForTouch()
{
	SDL_HideCursor();
	g_isle->SetDrawCursor(FALSE);
	if (VideoManager()) {
		VideoManager()->SetCursorBitmap(NULL);
	}
}

static const struct {
	SDL_Keycode m_keycode;
	MxU8 m_virtualKey;
} g_virtualKeys[] = {
	{SDLK_BACKSPACE, VK_BACK},
	{SDLK_TAB, VK_TAB},
	{SDLK_CLEAR, VK_CLEAR},
	{SDLK_RETURN, VK_RETURN},
	{SDLK_KP_ENTER, VK_RETURN},
	{SDLK_LSHIFT, VK_SHIFT},
	{SDLK_RSHIFT, VK_SHIFT},
	{SDLK_LCTRL, VK_CONTROL},
	{SDLK_RCTRL, VK_CONTROL},
	{SDLK_LALT, VK_MENU},
	{SDLK_RALT, VK_MENU},
	{SDLK_PAUSE, VK_PAUSE},
	{SDLK_CAPSLOCK, VK_CAPITAL},
	{SDLK_ESCAPE, VK_ESCAPE},
	{SDLK_SPACE, VK_SPACE},
	{SDLK_PAGEUP, VK_PRIOR},
	{SDLK_PAGEDOWN, VK_NEXT},
	{SDLK_END, VK_END},
	{SDLK_HOME, VK_HOME},
	{SDLK_LEFT, VK_LEFT},
	{SDLK_UP, VK_UP},
	{SDLK_RIGHT, VK_RIGHT},
	{SDLK_DOWN, VK_DOWN},
	{SDLK_SELECT, VK_SELECT},
	{SDLK_EXECUTE, VK_EXECUTE},
	{SDLK_PRINTSCREEN, VK_SNAPSHOT},
	{SDLK_INSERT, VK_INSERT},
	{SDLK_DELETE, VK_DELETE},
	{SDLK_HELP, VK_HELP},
	{SDLK_LGUI, VK_LWIN},
	{SDLK_RGUI, VK_RWIN},
	{SDLK_APPLICATION, VK_APPS},
	{SDLK_KP_0, VK_NUMPAD0},
	{SDLK_KP_MULTIPLY, VK_MULTIPLY},
	{SDLK_KP_PLUS, VK_ADD},
	{SDLK_KP_MINUS, VK_SUBTRACT},
	{SDLK_KP_PERIOD, VK_DECIMAL},
	{SDLK_KP_DIVIDE, VK_DIVIDE},
	{SDLK_NUMLOCKCLEAR, VK_NUMLOCK},
	{SDLK_SCROLLLOCK, VK_SCROLL},
	{SDLK_SEMICOLON, VK_OEM_1},
	{SDLK_EQUALS, VK_OEM_PLUS},
	{SDLK_PLUS, VK_OEM_PLUS},
	{SDLK_COMMA, VK_OEM_COMMA},
	{SDLK_MINUS, VK_OEM_MINUS},
	{SDLK_PERIOD, VK_OEM_PERIOD},
	{SDLK_SLASH, VK_OEM_2},
	{SDLK_HASH, VK_OEM_2},
	{SDLK_GRAVE, VK_OEM_3},
	{SDLK_LEFTBRACKET, VK_OEM_4},
	{SDLK_BACKSLASH, VK_OEM_5},
	{SDLK_RIGHTBRACKET, VK_OEM_6},
	{SDLK_APOSTROPHE, VK_OEM_7},
	{SDLK_LESS, VK_OEM_102},
};

MxU8 IsleInput::TranslateKeycodeToVirtualKey(SDL_Keycode p_key)
{
	if (p_key >= SDLK_A && p_key <= SDLK_Z) {
		return 'A' + (p_key - SDLK_A);
	}

	if (p_key >= SDLK_0 && p_key <= SDLK_9) {
		return '0' + (p_key - SDLK_0);
	}

	if (p_key >= SDLK_F1 && p_key <= SDLK_F12) {
		return VK_F1 + (p_key - SDLK_F1);
	}

	if (p_key >= SDLK_F13 && p_key <= SDLK_F24) {
		return VK_F13 + (p_key - SDLK_F13);
	}

	if (p_key >= SDLK_KP_1 && p_key <= SDLK_KP_9) {
		return VK_NUMPAD1 + (p_key - SDLK_KP_1);
	}

	if (p_key >= 0xc0 && p_key <= 0xff) {
		return p_key;
	}

	for (const auto& key : g_virtualKeys) {
		if (key.m_keycode == p_key) {
			return key.m_virtualKey;
		}
	}

	return 0;
}

MxU8 IsleInput::MapMouseButtonFlagsToModifier(SDL_MouseButtonFlags p_flags)
{
	// [library:window]
	// Map button states to Windows button states (LegoEventNotificationParam)
	// Not mapping mod keys SHIFT and CTRL since they are not used by the game.

	MxU8 modifier = 0;
	if (p_flags & SDL_BUTTON_LMASK) {
		modifier |= LegoEventNotificationParam::c_lButtonState;
	}
	if (p_flags & SDL_BUTTON_RMASK) {
		modifier |= LegoEventNotificationParam::c_rButtonState;
	}

	return modifier;
}

void IsleInput::ConvertEventToRenderCoordinates(SDL_Event* p_event)
{
	switch (p_event->type) {
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
	case SDL_EVENT_MOUSE_MOTION:
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
	case SDL_EVENT_FINGER_MOTION:
	case SDL_EVENT_FINGER_DOWN:
	case SDL_EVENT_FINGER_UP:
	case SDL_EVENT_FINGER_CANCELED:
		IDirect3DRMMiniwinDevice* device = GetD3DRMMiniwinDevice();
		if (device) {
			if (!device->ConvertEventToRenderCoordinates(p_event)) {
				SDL_Log("Failed to convert event coordinates: %s", SDL_GetError());
			}

			device->Release();
		}

		Platform()->ConvertEventToRenderCoordinates(p_event);
		break;
	}
}

void IsleInput::HandleKeyDown(const SDL_KeyboardEvent& p_event)
{
	if (p_event.repeat) {
		return;
	}

	SDL_Keycode keyCode = p_event.key;
	if (keyCode == SDLK_LSHIFT || keyCode == SDLK_RSHIFT) {
		g_touchDrag.reset();
	}

	if ((p_event.mod & SDL_KMOD_LALT) && keyCode == SDLK_RETURN) {
		SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
	}
	else {
		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, TranslateKeycodeToVirtualKey(keyCode));
		}
	}
}

void IsleInput::HandleGamepadButtonDown(const SDL_GamepadButtonEvent& p_event)
{
	switch (p_event.button) {
	case SDL_GAMEPAD_BUTTON_DPAD_UP:
		g_dpadUp = true;
		break;
	case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
		g_dpadDown = true;
		break;
	case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
		g_dpadLeft = true;
		break;
	case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
		g_dpadRight = true;
		break;
	case SDL_GAMEPAD_BUTTON_EAST:
	case SDL_GAMEPAD_BUTTON_SOUTH:
		if (p_event.button == GetGamepadClickButton(p_event.which)) {
			g_touchDrag.reset();
			g_mousedown = TRUE;
			if (InputManager()) {
				InputManager()->QueueEvent(
					c_notificationButtonDown,
					LegoEventNotificationParam::c_lButtonState,
					g_lastMouseX,
					g_lastMouseY,
					0
				);
			}
		}
		else if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_SPACE);
		}
		break;
	case SDL_GAMEPAD_BUTTON_BACK:
		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_ESCAPE);
		}
		break;
	case SDL_GAMEPAD_BUTTON_START:
		if (Platform()->GetInputProfile().m_startIsPause && InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_PAUSE);
		}
		break;
	}
}

void IsleInput::HandleGamepadButtonUp(const SDL_GamepadButtonEvent& p_event)
{
	switch (p_event.button) {
	case SDL_GAMEPAD_BUTTON_DPAD_UP:
		g_dpadUp = false;
		break;
	case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
		g_dpadDown = false;
		break;
	case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
		g_dpadLeft = false;
		break;
	case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
		g_dpadRight = false;
		break;
	case SDL_GAMEPAD_BUTTON_EAST:
	case SDL_GAMEPAD_BUTTON_SOUTH:
		if (p_event.button == GetGamepadClickButton(p_event.which)) {
			g_mousedown = FALSE;
			if (InputManager()) {
				InputManager()->QueueEvent(
					c_notificationButtonUp,
					LegoEventNotificationParam::c_lButtonState,
					g_lastMouseX,
					g_lastMouseY,
					0
				);
			}
		}
		break;
	}
}

void IsleInput::HandleGamepadAxisMotion(const SDL_GamepadAxisEvent& p_event)
{
	MxS16 axisValue = 0;
	if (p_event.value < -8000 || p_event.value > 8000) {
		// Ignore small axis values
		axisValue = p_event.value;
	}

	// The circle pad (left stick) doubles as a cursor stick since only
	// New 3DS models have a C-stick; both contribute to cursor movement
	if (Platform()->GetInputProfile().m_leftStickMovesCursor) {
		switch (p_event.axis) {
		case SDL_GAMEPAD_AXIS_LEFTX:
			g_cpadX = axisValue;
			break;
		case SDL_GAMEPAD_AXIS_LEFTY:
			g_cpadY = axisValue;
			break;
		case SDL_GAMEPAD_AXIS_RIGHTX:
			g_cstickX = axisValue;
			break;
		case SDL_GAMEPAD_AXIS_RIGHTY:
			g_cstickY = axisValue;
			break;
		}
		MxS32 combinedX = SDL_clamp(g_cpadX + g_cstickX, -SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MAX);
		MxS32 combinedY = SDL_clamp(g_cpadY + g_cstickY, -SDL_JOYSTICK_AXIS_MAX, SDL_JOYSTICK_AXIS_MAX);
		g_lastJoystickMouseX = ((MxFloat) combinedX) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
		g_lastJoystickMouseY = ((MxFloat) combinedY) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
	}
	else {
		if (p_event.axis == SDL_GAMEPAD_AXIS_RIGHTX) {
			g_lastJoystickMouseX = ((MxFloat) axisValue) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
		}
		else if (p_event.axis == SDL_GAMEPAD_AXIS_RIGHTY) {
			g_lastJoystickMouseY = ((MxFloat) axisValue) / SDL_JOYSTICK_AXIS_MAX * g_isle->GetCursorSensitivity();
		}
	}

	if (p_event.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
		if (axisValue != 0 && !g_mousedown) {
			g_touchDrag.reset();
			g_mousedown = TRUE;

			if (InputManager()) {
				InputManager()->QueueEvent(
					c_notificationButtonDown,
					LegoEventNotificationParam::c_lButtonState,
					g_lastMouseX,
					g_lastMouseY,
					0
				);
			}
		}
		else if (axisValue == 0 && g_mousedown) {
			g_mousedown = FALSE;

			if (InputManager()) {
				InputManager()->QueueEvent(
					c_notificationButtonUp,
					LegoEventNotificationParam::c_lButtonState,
					g_lastMouseX,
					g_lastMouseY,
					0
				);
			}
		}
	}
}

void IsleInput::HandleMouseMotion(const SDL_MouseMotionEvent& p_event)
{
	if (g_mouseWarped) {
		g_mouseWarped = FALSE;
		return;
	}

	g_mousemoved = TRUE;

	if (InputManager()) {
		InputManager()->QueueEvent(
			c_notificationMouseMove,
			MapMouseButtonFlagsToModifier(p_event.state),
			p_event.x,
			p_event.y,
			0
		);
	}

	g_lastMouseX = p_event.x;
	g_lastMouseY = p_event.y;

	if (Platform()->GetInputProfile().m_drawCursorOnly) {
		if (VideoManager()) {
			VideoManager()->MoveCursor(Min((MxS32) g_lastMouseX, 639), Min((MxS32) g_lastMouseY, 479));
		}
	}
	else {
		ShowSystemCursor();
	}
}

void IsleInput::HandleMouseButtonDown(const SDL_MouseButtonEvent& p_event)
{
	g_touchDrag.reset();
	g_mousedown = TRUE;

	if (InputManager()) {
		InputManager()->QueueEvent(
			c_notificationButtonDown,
			MapMouseButtonFlagsToModifier(SDL_GetMouseState(NULL, NULL)),
			p_event.x,
			p_event.y,
			0
		);
	}
}

void IsleInput::HandleMouseButtonUp(const SDL_MouseButtonEvent& p_event)
{
	g_mousedown = FALSE;

	if (InputManager()) {
		InputManager()->QueueEvent(
			c_notificationButtonUp,
			MapMouseButtonFlagsToModifier(SDL_GetMouseState(NULL, NULL)),
			p_event.x,
			p_event.y,
			0
		);
	}
}

static LegoCameraController* TouchCamera()
{
	LegoCameraController* camera =
		InputManager() && g_isle->GetTouchScheme() == LegoInputDevices::e_mouse ? InputManager()->GetCamera() : NULL;
	if (g_touchDrag && (!camera || camera->GetId() != g_touchDrag->m_camera)) {
		g_touchDrag.reset();
	}

	return camera;
}

void IsleInput::HandleFingerMotion(SDL_Event* p_event)
{
	g_mousemoved = TRUE;

	float x = p_event->tfinger.x * g_targetWidth;
	float y = p_event->tfinger.y * g_targetHeight;
	bool emulateMouse = Platform()->MapTouchPoint(p_event, x, y);

	if (InputManager()) {
		MxU8 modifier = LegoEventNotificationParam::c_lButtonState;
		if (InputDevices()->HandleTouchEvent(p_event, g_isle->GetTouchScheme())) {
			modifier |= LegoEventNotificationParam::c_motionHandled;
		}

		if (emulateMouse) {
			LegoCameraController* camera = TouchCamera();
			bool wasDown = camera && camera->GetIsButtonDown();
			InputManager()->QueueEvent(c_notificationMouseMove, modifier, x, y, 0);

			camera = TouchCamera();
			if (g_touchDrag && camera->GetIsButtonDown()) {
				if (!wasDown) {
					g_touchDrag =
						TouchDrag{p_event->tfinger.touchID, p_event->tfinger.fingerID, camera->GetId(), false};
				}
				else if (
					g_touchDrag->m_interrupted && g_touchDrag->Matches(p_event->tfinger) &&
					InputManager()->IsMouseInputEnabled() && !Lego()->IsPaused()
				) {
					camera->LeftDrag(x, y);
				}
			}
		}
	}

	g_lastMouseX = x;
	g_lastMouseY = y;

	HideSystemCursorForTouch();
}

void IsleInput::HandleFingerDown(SDL_Event* p_event)
{
	g_mousedown = TRUE;

	float x = p_event->tfinger.x * g_targetWidth;
	float y = p_event->tfinger.y * g_targetHeight;
	bool emulateMouse = Platform()->MapTouchPoint(p_event, x, y);

	if (InputManager()) {
		InputDevices()->HandleTouchEvent(p_event, g_isle->GetTouchScheme());
		if (emulateMouse) {
			LegoCameraController* camera = TouchCamera();
			if (g_touchDrag && g_touchDrag->Matches(p_event->tfinger)) {
				g_touchDrag.reset();
			}
			if (camera && !camera->GetIsButtonDown() && InputManager()->IsMouseInputEnabled() && !Lego()->IsPaused()) {
				g_touchDrag = TouchDrag{p_event->tfinger.touchID, p_event->tfinger.fingerID, camera->GetId(), false};
			}

			InputManager()->QueueEvent(c_notificationButtonDown, LegoEventNotificationParam::c_lButtonState, x, y, 0);
		}
	}

	g_lastMouseX = x;
	g_lastMouseY = y;

	HideSystemCursorForTouch();
}

void IsleInput::HandleFingerUp(SDL_Event* p_event)
{
	g_mousedown = FALSE;

	float x = p_event->tfinger.x * g_targetWidth;
	float y = p_event->tfinger.y * g_targetHeight;
	bool emulateMouse = Platform()->MapTouchPoint(p_event, x, y);

	DetectDoubleTap(p_event->tfinger);

	if (InputManager()) {
		InputDevices()->HandleTouchEvent(p_event, g_isle->GetTouchScheme());
		if (emulateMouse) {
			InputManager()->QueueEvent(c_notificationButtonUp, 0, x, y, 0);
		}
	}

	LegoCameraController* camera = TouchCamera();
	if (g_touchDrag && g_touchDrag->Matches(p_event->tfinger)) {
		g_touchDrag.reset();
		if (emulateMouse && camera->GetIsButtonDown()) {
			camera->LeftUp(x, y);
		}
	}
	else if (emulateMouse && g_touchDrag && camera->GetIsButtonDown()) {
		g_touchDrag->m_interrupted = true;
	}
}

void IsleInput::MoveVirtualMouseViaJoystick()
{
	// Cursor sensitivity is expressed in pixels per 60 Hz frame
	static Uint64 g_lastMoveTime = 0;
	Uint64 now = SDL_GetTicksNS();
	float frames = 1.0f;
	if (g_lastMoveTime != 0) {
		frames = SDL_min((float) (now - g_lastMoveTime), SDL_NS_PER_SECOND / 10.0f) * (60.0f / SDL_NS_PER_SECOND);
	}
	g_lastMoveTime = now;

	float dpadX = 0.0f;
	float dpadY = 0.0f;

	if (Platform()->GetInputProfile().m_dpadMovesCursor) {
		if (g_dpadLeft) {
			dpadX -= g_isle->GetCursorSensitivity();
		}
		if (g_dpadRight) {
			dpadX += g_isle->GetCursorSensitivity();
		}
		if (g_dpadUp) {
			dpadY -= g_isle->GetCursorSensitivity();
		}
		if (g_dpadDown) {
			dpadY += g_isle->GetCursorSensitivity();
		}
	}

	// Use joystick axis if non-zero, else fall back to dpad
	float moveX = ((g_lastJoystickMouseX != 0) ? g_lastJoystickMouseX : dpadX) * frames;
	float moveY = ((g_lastJoystickMouseY != 0) ? g_lastJoystickMouseY : dpadY) * frames;

	if (moveX != 0 || moveY != 0) {
		g_mousemoved = TRUE;

		g_lastMouseX = SDL_clamp(g_lastMouseX + moveX, 0, g_targetWidth);
		g_lastMouseY = SDL_clamp(g_lastMouseY + moveY, 0, g_targetHeight);

		if (InputManager()) {
			InputManager()->QueueEvent(
				c_notificationMouseMove,
				g_mousedown ? LegoEventNotificationParam::c_lButtonState : 0,
				g_lastMouseX,
				g_lastMouseY,
				0
			);
		}

		SDL_HideCursor();
		g_isle->SetDrawCursor(TRUE);
		if (VideoManager()) {
			VideoManager()->SetCursorBitmap(g_isle->GetCursorCurrentBitmap());
			VideoManager()->MoveCursor(Min((MxS32) g_lastMouseX, 639), Min((MxS32) g_lastMouseY, 479));
		}
		IDirect3DRMMiniwinDevice* device = GetD3DRMMiniwinDevice();
		if (device) {
			Sint32 x, y;
			device->ConvertRenderToWindowCoordinates(g_lastMouseX, g_lastMouseY, x, y);
			g_mouseWarped = TRUE;
			SDL_WarpMouseInWindow(window, x, y);
		}
	}
}

void IsleInput::DetectDoubleTap(const SDL_TouchFingerEvent& p_event)
{
	typedef std::pair<Uint64, std::array<float, 2>> LastTap;

	const MxU32 doubleTapMs = 500;
	const float doubleTapDist = 0.001;
	static LastTap lastTap = {0, {0, 0}};

	LastTap currentTap = {p_event.timestamp, {p_event.x, p_event.y}};
	if (SDL_NS_TO_MS(currentTap.first - lastTap.first) < doubleTapMs &&
		DISTSQRD2(currentTap.second, lastTap.second) < doubleTapDist) {

		if (InputManager()) {
			InputManager()->QueueEvent(c_notificationKeyPress, 0, 0, 0, VK_SPACE);
		}

		lastTap = {0, {0, 0}};
	}
	else {
		lastTap = currentTap;
	}
}
