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

}
