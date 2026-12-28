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

// X-keys XK-12 Joystick (P.I. Engineering): the twist is a knob, and the keys are not
// in the joystick reports but in those of a second, vendor specific, interface
const unsigned XKEYS_VENDOR = 0x05F3;
const int XK12_NKEY = 12;
OPLAT_API bool IsXK12Joystick(unsigned vendor, const std::string &name);
OPLAT_API void SetupXK12Joystick(std::vector<JoyElement> &map, JoystickRaw &state);

// Keys from a report of the second interface, in reading order.
// Returns false if it is another type of report.
OPLAT_API bool DecodeXK12Keys(const unsigned char *report, size_t size, bool key[XK12_NKEY]);

}
