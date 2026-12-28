// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// User input: keyboard state and events, and joystick
// =======================================================================

#include "Input.h"
#include "Log.h"
#include "Orbiter.h"
#include "OrbiterPlatform.h"
#include <chrono>
#include <cmath>

InputManager::InputManager (Orbiter *pOrbiter)
{
	orbiter = pOrbiter;
	m_hWnd = NULL;
	m_bKbd = false;
	m_bJoy = false;
	m_bJoyEnabled = false;
	m_joyGeneration = 0;
	joyprop = { false, false, 0, true };
}

InputManager::~InputManager ()
{
	Destroy();
}

HRESULT InputManager::Create ()
{
	oplat::EnumerateJoysticks();
	return S_OK;
}

void InputManager::Destroy ()
{
	DestroyDevices();
}

void InputManager::SetRenderWindow (HWND hWnd)
{
	DestroyDevices();
	m_hWnd = hWnd;
}

bool InputManager::CreateKbdDevice ()
{
	if (!m_hWnd) return false;
	oplat::ClearKeyState();
	std::vector<oplat::KeyEvent> discard;
	oplat::TakeKeyEvents(discard);
	m_bKbd = true;
	return true;
}

bool InputManager::CreateJoyDevice ()
{
	if (!m_hWnd) return false;
	m_bJoyEnabled = true;
	SelectJoystick();
	joyprop.bSync = orbiter->Cfg()->CfgJoystickPrm.bThrottleIgnore;
	return m_bJoy;
}

void InputManager::SelectJoystick ()
{
	m_joyGeneration = oplat::JoystickGeneration();
	const char *device = orbiter->Cfg()->CfgJoystickPrm.Device;
	std::vector<oplat::JoystickInfo> list = oplat::EnumerateJoysticks();
	int current = m_bJoy ? oplat::CurrentJoystick() : -1;
	int idx = -1;
	if (!_stricmp (device, "auto")) {
		idx = current >= 0 ? current : oplat::AutoJoystick(list);
	} else if (current >= 0 && list[current].name == device) {
		idx = current;
	} else if (_stricmp (device, "none")) {
		for (size_t i = 0; i < list.size() && idx < 0; i++)
			if (list[i].name == device) idx = (int)i;
	}
	if (idx >= 0 && idx == current) return;

	if (m_bJoy) {
		oplat::CloseJoystick();
		m_bJoy = false;
		LOGOUT("Joystick disconnected: %s", m_joyName.c_str());
	}
	if (idx >= 0 && oplat::OpenJoystick(idx)) {
		m_bJoy = true;
		m_joyName = list[idx].name;
		m_joyButtons.clear();
		LOGOUT("Joystick: %s", m_joyName.c_str());
	}
	SetJoystickProperties();
}

void InputManager::DestroyDevices ()
{
	if (m_bJoy) oplat::CloseJoystick();
	m_bJoy = false;
	m_bJoyEnabled = false;
	m_bKbd = false;
}

void InputManager::GetKeyState (char kstate[256]) const
{
	if (!m_bKbd) {
		memset(kstate, 0, 256);
		return;
	}
	memcpy(kstate, oplat::KeyState(), 256);
}

void InputManager::TakeKeyEvents (std::vector<KeyEvent> &events)
{
	events.clear();
	std::vector<oplat::KeyEvent> raw;
	oplat::TakeKeyEvents(raw);
	if (!m_bKbd) return;
	for (auto &e : raw)
		events.push_back({ e.key, e.down });
}

std::vector<std::string> InputManager::Joysticks () const
{
	std::vector<std::string> names;
	for (auto &j : oplat::EnumerateJoysticks())
		names.push_back(j.name);
	return names;
}

void InputManager::OptionChanged (DWORD cat, DWORD item)
{
	if (cat == OPTCAT_JOYSTICK) {
		switch (item) {
		case OPTITEM_JOYSTICK_DEVICE:
			if (m_bJoyEnabled) SelectJoystick();
			break;
		case OPTITEM_JOYSTICK_PARAM:
			SetJoystickProperties();
			break;
		}
	}
}

static LONG ScaleAxis (float v, int deadzone)
{
	double dz = deadzone / 10000.0;
	double a = fabs((double)v);
	if (a <= dz) return 0;
	double s = (a - dz) / (1.0 - dz);
	if (s > 1.0) s = 1.0;
	return (LONG)lround((v < 0 ? -s : s) * 1000.0);
}

static LONG ScaleThrottle (float v, int saturation)
{
	double t = 0.5 * ((double)v + 1.0);
	double sat = saturation / 10000.0;
	if (sat > 0.0 && sat < 1.0) {
		double c = (t - 0.5) / sat + 0.5;
		t = c < 0.0 ? 0.0 : c > 1.0 ? 1.0 : c;
	}
	return (LONG)lround(-1000.0 + t * 1000.0);
}

bool InputManager::GetJoystickRaw (oplat::JoystickRaw &raw) const
{
	return m_bJoy && oplat::PollJoystick(raw);
}

bool InputManager::PollJoystick (JoyState *js)
{
	if (!m_bJoyEnabled) return false;
	if (oplat::JoystickGeneration() != m_joyGeneration) SelectJoystick();
	oplat::JoystickRaw raw;
	if (!GetJoystickRaw(raw)) return false;

	const CFG_JOYSTICKPRM &prm = orbiter->Cfg()->CfgJoystickPrm;
	memset(js, 0, sizeof(*js));

	auto axisValue = [&](int ax) -> LONG {
		if (!raw.known[ax] || (joyprop.bThrottle && joyprop.ThrottleAxis == ax)) return 0;
		return ScaleAxis(raw.axis[ax], prm.Deadzone);
	};
	js->lX = axisValue(oplat::JOY_X);
	js->lY = prm.bPitchInvert ? -axisValue(oplat::JOY_Y) : axisValue(oplat::JOY_Y);
	js->lZ = axisValue(oplat::JOY_Z);
	js->lRx = axisValue(oplat::JOY_RX);
	js->lRy = axisValue(oplat::JOY_RY);
	double time = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	if (!joyprop.bRudder || !raw.known[oplat::JOY_RZ])
		js->lRz = 0;
	else if (raw.knob[oplat::JOY_RZ])
		js->lRz = (LONG)(1000.0 * m_joyKnobRudder.Level(m_joyKnob.Step(raw.turn[oplat::JOY_RZ], time), time));
	else
		js->lRz = axisValue(oplat::JOY_RZ);
	js->rglSlider[0] = axisValue(oplat::JOY_SLIDER0);
	js->rglSlider[1] = axisValue(oplat::JOY_SLIDER1);

	if (joyprop.bThrottle && raw.knob[joyprop.ThrottleAxis]) {
		if (raw.known[joyprop.ThrottleAxis]) {
			js->throttleStep = m_joyKnob.Step(raw.turn[joyprop.ThrottleAxis], time);
			if (prm.bThrottleInvert) js->throttleStep = -js->throttleStep;
		}
	} else if (joyprop.bThrottle && raw.known[joyprop.ThrottleAxis]) {
		float v = raw.axis[joyprop.ThrottleAxis];
		js->bThrottle = true;
		js->lThrottle = ScaleThrottle(prm.bThrottleInvert ? -v : v, prm.ThrottleSaturation);
	}

	for (int i = 0; i < 4; i++)
		js->rgdwPOV[i] = raw.pov[i] < 0 ? 0xFFFFFFFF : (DWORD)raw.pov[i];

	memcpy(js->rgbButtons, raw.buttons, sizeof(js->rgbButtons));
	if (!m_joyButtons.empty())
		for (int i = 0; i < 128; i++)
			js->pressed[i] = raw.buttons[i] && !m_joyButtons[i];
	m_joyButtons.assign(raw.buttons, raw.buttons + 128);
	for (int i = 0; i < JOYBUTTON_COUNT; i++)
		if (raw.buttons[i] && prm.Button[i] == JOYBTN_SHIFT) js->bShift = true;
	return true;
}

HRESULT InputManager::SetJoystickProperties ()
{
	joyprop = { false, false, 0, true };
	oplat::JoystickRaw raw;
	if (!GetJoystickRaw(raw)) return S_OK;

	static const int axis[JOYTHROTTLE_COUNT] = {
		-1, oplat::JOY_Z, oplat::JOY_SLIDER0, oplat::JOY_SLIDER1, -1, oplat::JOY_RX, oplat::JOY_RY, oplat::JOY_RZ
	};
	static const char *name[oplat::JOY_NAXIS] = {
		"X-AXIS", "Y-AXIS", "Z-AXIS", "RX-AXIS", "RY-AXIS", "RZ-AXIS", "SLIDER 0", "SLIDER 1"
	};
	DWORD sel = orbiter->Cfg()->CfgJoystickPrm.ThrottleAxis;
	int ax = sel == JOYTHROTTLE_AUTO ? oplat::AutoThrottleAxis(raw) : axis[sel];
	if (ax >= 0 && raw.hasAxis[ax]) {
		joyprop.bThrottle = true;
		joyprop.ThrottleAxis = ax;
		LOGOUT("Joystick throttle: %s", name[ax]);
	} else if (sel == JOYTHROTTLE_NONE) {
		LOGOUT("Joystick throttle disabled by user");
	} else {
		LOGOUT("No joystick throttle control detected");
	}
	joyprop.bRudder = raw.hasAxis[oplat::JOY_RZ] && ax != oplat::JOY_RZ;
	m_joyKnob.Reset();
	m_joyKnobRudder.Reset();
	return S_OK;
}
