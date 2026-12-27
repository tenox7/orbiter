#pragma once

// Translates the elements of a USB (HID) joystick into the axes, hats and buttons
// Orbiter uses. No operating system calls, so that it can be tested without a device.

#include "OrbiterJoystick.h"

namespace oplat {

struct HidElement {
	unsigned page, usage;
	long min, max;		// logical range the device declares
	int bits;			// size in the report
};

struct HidValue {
	bool known;			// false if the device has not reported the element yet
	long value;
};

struct JoyElement {
	enum Kind { NONE, AXIS, HAT, DPAD, BUTTON } kind = NONE;
	int index = 0;
	long min = 0, max = 0;
	long mask = 0;		// for ranges that are unsigned but declared as signed, else 0
};

// One entry for each element of the device, kind NONE if not used.
// Fills in the capabilities in state.
OPLAT_API std::vector<JoyElement> MapJoystick(const std::vector<HidElement> &elements, JoystickRaw &state);

// Updates state from the current values, in the order of the elements
OPLAT_API void DecodeJoystick(std::vector<JoyElement> &map, const std::vector<HidValue> &values, JoystickRaw &state);

OPLAT_API JoyType JoystickType(unsigned page, unsigned usage);

}
