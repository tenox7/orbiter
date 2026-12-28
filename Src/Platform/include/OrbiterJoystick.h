#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace oplat {

enum JoyAxis { JOY_X = 0, JOY_Y, JOY_Z, JOY_RX, JOY_RY, JOY_RZ, JOY_SLIDER0, JOY_SLIDER1, JOY_NAXIS };
enum JoyType { JOYTYPE_STICK, JOYTYPE_GAMEPAD, JOYTYPE_OTHER };

struct JoystickInfo {
	std::string name;
	JoyType type = JOYTYPE_STICK;
};

struct JoystickRaw {
	JoyType type = JOYTYPE_STICK;
	float axis[JOY_NAXIS] = {};		// -1 .. 1
	bool hasAxis[JOY_NAXIS] = {};
	bool known[JOY_NAXIS] = {};		// false until the device has reported the axis
	bool knob[JOY_NAXIS] = {};		// turns freely, without a centre or an end
	float turn[JOY_NAXIS] = {};		// knobs only: angle, 0 .. 1
	int throttle = -1;				// axis the device declares as a throttle, or -1
	int pov[4] = { -1, -1, -1, -1 };	// 1/100 degrees, -1 = centred
	BYTE buttons[128] = {};
	int nButtons = 0;
	int nPOV = 0;
};

#define OPLAT_API __attribute__((visibility("default")))

// Connected devices. The order can change when a device is connected or removed.
OPLAT_API std::vector<JoystickInfo> EnumerateJoysticks();

// Changes each time a device is connected or removed
OPLAT_API int JoystickGeneration();

OPLAT_API bool OpenJoystick(int index);
OPLAT_API void CloseJoystick();

// Index of the open device, or -1 if none is open or it was removed
OPLAT_API int CurrentJoystick();

OPLAT_API bool PollJoystick(JoystickRaw &state);

// The device to use if the user did not choose one: a joystick before a gamepad, -1 if none
OPLAT_API int AutoJoystick(const std::vector<JoystickInfo> &devices);

// The axis that most likely is the throttle, or -1
OPLAT_API int AutoThrottleAxis(const JoystickRaw &state);

// Measures how far a knob is turned
class OPLAT_API KnobTracker {
public:
	void Reset() { valid = false; }

	// Turns since the last call, positive to the right. Small movements while the
	// knob is at rest do not count, nor do those during a break in the calls (for example
	// while another application is active). time in seconds.
	double Step(double turn, double time);

private:
	bool valid = false, moving = false;
	double ref = 0, last = 0, lastTime = 0, lastCall = 0;
};

// Rudder on a knob. Such a twist has no centre, so its angle cannot be the rudder
// setting. Instead, each turn gives a push of a length that depends on the angle: the
// ship starts to yaw, and stops when the knob is turned back by the same angle.
class OPLAT_API KnobRudder {
public:
	void Reset() { pending = 0; }

	// step: turns since the last call. Returns the rudder level, -1 .. 1 (right)
	double Level(double step, double time);

private:
	double pending = 0, lastTime = 0; // seconds at full level
};

}
