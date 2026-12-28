#include "joystick_core.h"
#include <algorithm>
#include <cmath>

namespace oplat {

namespace {

enum { PAGE_DESKTOP = 0x01, PAGE_SIMULATION = 0x02, PAGE_BUTTON = 0x09 };

enum {
	GD_JOYSTICK = 0x04, GD_GAMEPAD = 0x05,
	GD_X = 0x30, GD_RZ = 0x35, GD_SLIDER = 0x36, GD_DIAL = 0x37, GD_WHEEL = 0x38, GD_HAT = 0x39,
	GD_DPAD_UP = 0x90, GD_DPAD_LEFT = 0x93
};

enum { SIM_RUDDER = 0xBA, SIM_THROTTLE = 0xBB, SIM_ACCELERATOR = 0xC4 };

const int MAX_BUTTON = 128;

// Direction of a hat switch in 1/100 degrees, or -1 if centred
int HatDirection(long pos, long n)
{
	if (pos < 0 || pos >= n) return -1;
	if (n == 4) return (int)pos * 9000;
	// 8 directions, sometimes with the centred values inside the declared range
	if (n == 8 || n == 9 || n == 16) return pos < 8 ? (int)pos * 4500 : -1;
	// an angle in degrees or a fraction of it
	if (n >= 360) return (int)(pos * 36000LL / (n & ~1L)) % 36000;
	return -1;
}

}

JoyType JoystickType(unsigned page, unsigned usage)
{
	if (page == PAGE_SIMULATION) return JOYTYPE_STICK;
	if (page == PAGE_DESKTOP && usage == GD_JOYSTICK) return JOYTYPE_STICK;
	if (page == PAGE_DESKTOP && usage == GD_GAMEPAD) return JOYTYPE_GAMEPAD;
	return JOYTYPE_OTHER;
}

std::vector<JoyElement> MapJoystick(const std::vector<HidElement> &elements, JoystickRaw &state)
{
	std::vector<JoyElement> map(elements.size());
	int nhat = 0, nslider = 0;
	bool dpad = false, buttonUsed[MAX_BUTTON] = {};

	for (size_t i = 0; i < elements.size(); i++) {
		const HidElement &e = elements[i];
		JoyElement &el = map[i];
		el.min = e.min;
		el.max = e.max;
		if (el.max <= el.min && e.bits > 0 && e.bits < 32) {
			// Some devices declare 0..255 in a way that reads as 0..-1
			el.min = 0;
			el.max = el.mask = (long)((1ULL << e.bits) - 1);
		}

		int axis = -1;
		bool throttle = false;
		if (e.page == PAGE_BUTTON) {
			// Use the number the manufacturer gave the button
			if (e.usage >= 1 && e.usage <= MAX_BUTTON && !buttonUsed[e.usage - 1]) {
				el.kind = JoyElement::BUTTON;
				el.index = (int)e.usage - 1;
				buttonUsed[el.index] = true;
			}
		} else if (e.page == PAGE_DESKTOP) {
			if (e.usage >= GD_X && e.usage <= GD_RZ) {
				axis = JOY_X + (int)(e.usage - GD_X);
			} else if (e.usage == GD_SLIDER || e.usage == GD_DIAL || e.usage == GD_WHEEL) {
				if (nslider < 2) axis = JOY_SLIDER0 + nslider++;
			} else if (e.usage == GD_HAT) {
				if (nhat < 4) {
					el.kind = JoyElement::HAT;
					el.index = nhat++;
				}
			} else if (e.usage >= GD_DPAD_UP && e.usage <= GD_DPAD_LEFT) {
				el.kind = JoyElement::DPAD;
				el.index = (int)(e.usage - GD_DPAD_UP);
				dpad = true;
			}
		} else if (e.page == PAGE_SIMULATION) {
			if (e.usage == SIM_THROTTLE || e.usage == SIM_ACCELERATOR) {
				if (nslider < 2) axis = JOY_SLIDER0 + nslider++;
				throttle = e.usage == SIM_THROTTLE;
			} else if (e.usage == SIM_RUDDER) {
				axis = JOY_RZ;
			}
		}
		if (axis >= 0 && !state.hasAxis[axis]) {
			el.kind = JoyElement::AXIS;
			el.index = axis;
			state.hasAxis[axis] = true;
			if (throttle && state.throttle < 0) state.throttle = axis;
		}
	}

	// Buttons without a usable number go after the others
	int next = 0;
	for (int i = 0; i < MAX_BUTTON; i++)
		if (buttonUsed[i]) next = i + 1;
	for (size_t i = 0; i < elements.size(); i++) {
		if (elements[i].page == PAGE_BUTTON && map[i].kind == JoyElement::NONE && next < MAX_BUTTON) {
			map[i].kind = JoyElement::BUTTON;
			map[i].index = next++;
		}
	}
	state.nButtons = next;

	// A pad of 4 direction switches acts as a hat, if there is no real one
	if (dpad && !nhat) nhat = 1;
	else if (dpad)
		for (JoyElement &el : map)
			if (el.kind == JoyElement::DPAD) el.kind = JoyElement::NONE;
	state.nPOV = nhat;
	return map;
}

void DecodeJoystick(std::vector<JoyElement> &map, const std::vector<HidValue> &values, JoystickRaw &state)
{
	int dx = 0, dy = 0;
	bool dpad = false;
	for (int &p : state.pov) p = -1;

	for (size_t i = 0; i < map.size() && i < values.size(); i++) {
		JoyElement &el = map[i];
		if (el.kind == JoyElement::NONE || !values[i].known) continue;
		long v = values[i].value;
		if (el.mask) v &= el.mask;

		switch (el.kind) {
		case JoyElement::AXIS: {
			// Some devices go past the range they declare
			if (v < el.min) el.min = v;
			if (v > el.max) el.max = v;
			double range = (double)el.max - (double)el.min;
			state.axis[el.index] = range > 0 ? (float)(2.0 * ((double)v - (double)el.min) / range - 1.0) : 0.0f;
			state.known[el.index] = true;
			if (state.knob[el.index]) state.turn[el.index] = (float)(((double)v - (double)el.min) / (range + 1.0));
			break;
		}
		case JoyElement::HAT:
			state.pov[el.index] = HatDirection(v - el.min, el.max - el.min + 1);
			break;
		case JoyElement::DPAD:
			dpad = true;
			if (v) {
				static const int sx[4] = { 0, 0, 1, -1 }, sy[4] = { 1, -1, 0, 0 }; // up, down, right, left
				dx += sx[el.index];
				dy += sy[el.index];
			}
			break;
		case JoyElement::BUTTON:
			state.buttons[el.index] = v ? 0x80 : 0;
			break;
		default:
			break;
		}
	}

	if (dpad && (dx || dy)) {
		static const int dir[3][3] = { { 22500, 18000, 13500 }, { 27000, -1, 9000 }, { 31500, 0, 4500 } };
		state.pov[0] = dir[dy + 1][dx + 1];
	}
}

bool IsXK12Joystick(unsigned vendor, const std::string &name)
{
	return vendor == XKEYS_VENDOR && name.compare(0, 14, "XK-12 Joystick") == 0;
}

void SetupXK12Joystick(std::vector<JoyElement> &map, JoystickRaw &state)
{
	// It has no hat, but sends hat directions together with its keys
	for (JoyElement &el : map)
		if (el.kind == JoyElement::HAT) el.kind = JoyElement::NONE;
	// The device declares these axes, but has no controls for them
	state.hasAxis[JOY_Z] = state.hasAxis[JOY_SLIDER0] = false;
	state.knob[JOY_RZ] = state.hasAxis[JOY_RZ];
	state.nButtons = XK12_NKEY;
	state.nPOV = 0;
}

bool DecodeXK12Keys(const unsigned char *report, size_t size, bool key[XK12_NKEY])
{
	// unit ID, type (0..3: state of the controls), one byte with 3 rows for each of 4 columns
	if (size < 6 || report[1] > 3) return false;
	for (int i = 0; i < XK12_NKEY; i++)
		key[i] = (report[2 + i % 4] >> (i / 4)) & 1;
	return true;
}

double KnobTracker::Step(double turn, double time)
{
	const double THRESHOLD = 0.02, REST = 0.25, BREAK = 1.0;
	auto diff = [](double a, double b) { double d = a - b; return d - floor(d + 0.5); }; // the short way round
	if (time - lastCall > BREAK) valid = false;
	lastCall = time;
	if (!valid) {
		valid = true;
		moving = false;
		ref = last = turn;
		lastTime = time;
		return 0.0;
	}
	if (turn != last) {
		last = turn;
		lastTime = time;
	} else if (time - lastTime > REST) {
		moving = false;
		ref = turn;
	}
	double d = diff(turn, ref);
	if (!moving && fabs(d) < THRESHOLD) return 0.0;
	moving = true;
	ref = turn;
	return d;
}

double KnobRudder::Level(double step, double time)
{
	const double PUSH = 4.0;   // for one turn
	const double LIMIT = 2.0;
	const double SMOOTH = 0.1; // the device reports the knob less often than Orbiter draws
	double dt = std::min(std::max(time - lastTime, 0.0), SMOOTH);
	lastTime = time;
	pending = std::min(std::max(pending + step * PUSH, -LIMIT), LIMIT);
	double level = std::min(std::max(pending / SMOOTH, -1.0), 1.0);
	pending -= level * dt;
	if (fabs(level) < 0.01) level = pending = 0.0;
	return level;
}

int AutoJoystick(const std::vector<JoystickInfo> &devices)
{
	for (JoyType t : { JOYTYPE_STICK, JOYTYPE_GAMEPAD })
		for (size_t i = 0; i < devices.size(); i++)
			if (devices[i].type == t) return (int)i;
	return -1;
}

int AutoThrottleAxis(const JoystickRaw &state)
{
	// The sticks and triggers of a gamepad go back to the centre: not usable as a throttle
	if (state.type != JOYTYPE_STICK) return -1;
	if (state.throttle >= 0) return state.throttle;
	for (int axis : { JOY_Z, JOY_SLIDER0, JOY_SLIDER1 })
		if (state.hasAxis[axis]) return axis;
	return -1;
}

}
