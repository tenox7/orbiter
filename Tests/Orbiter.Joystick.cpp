// Licensed under the MIT License

// Tests for USB joysticks (Src/Platform/joystick_core.cpp) and the functions of
// their buttons (Src/Orbiter/Keymap.cpp, Src/Orbiter/Config.cpp)

#include <cstring>
#include <sstream>
#include "Config.h"
#include "Keymap.h"
#include "joystick_core.h"

#undef min
#undef max

#include "catch2/catch_all.hpp"

using namespace oplat;

namespace {

const unsigned X = 0x30, Y = 0x31, Z = 0x32, RX = 0x33, RZ = 0x35, SLIDER = 0x36, HAT = 0x39;

struct Stick {
	std::vector<HidElement> hid;
	std::vector<HidValue> values;
	std::vector<JoyElement> map;
	JoystickRaw state;

	Stick &add(unsigned page, unsigned usage, long min, long max, int bits = 8) {
		hid.push_back({ page, usage, min, max, bits });
		values.push_back({ false, 0 });
		return *this;
	}
	Stick &axis(unsigned usage, long max, long min = 0) { return add(1, usage, min, max, 16); }
	Stick &buttons(int n) {
		for (int i = 1; i <= n; i++) add(9, i, 0, 1, 1);
		return *this;
	}
	Stick &ready() { map = MapJoystick(hid, state); return *this; }
	JoystickRaw &set(unsigned page, unsigned usage, long v) {
		for (size_t i = 0; i < hid.size(); i++)
			if (hid[i].page == page && hid[i].usage == usage) values[i] = { true, v };
		DecodeJoystick(map, values, state);
		return state;
	}
};

}

TEST_CASE("Stick with twist, hat and a slider as throttle", "[joystick]")
{
	Stick s;
	s.axis(X, 1023).axis(Y, 1023).axis(HAT, 7).axis(RZ, 255).buttons(8).axis(SLIDER, 255).ready();
	CHECK(s.state.nButtons == 8);
	CHECK(s.state.nPOV == 1);
	CHECK_FALSE(s.state.hasAxis[JOY_Z]);
	CHECK(AutoThrottleAxis(s.state) == JOY_SLIDER0);
	CHECK(s.set(1, X, 0).axis[JOY_X] == -1.0f);
	CHECK(s.set(1, X, 1023).axis[JOY_X] == 1.0f);
	CHECK(std::abs(s.set(1, RZ, 128).axis[JOY_RZ]) < 0.01f);
	CHECK(s.set(9, 3, 1).buttons[2]);
}

TEST_CASE("Stick with the throttle on the Z axis, with and without a slider", "[joystick]")
{
	Stick a, b;
	a.axis(X, 255).axis(Y, 255).axis(Z, 255).buttons(11).ready();
	CHECK(AutoThrottleAxis(a.state) == JOY_Z);
	b.axis(X, 1023).axis(Y, 1023).axis(SLIDER, 255).axis(RZ, 255).axis(Z, 255).buttons(12).ready();
	CHECK(AutoThrottleAxis(b.state) == JOY_Z);
}

TEST_CASE("Stick that declares throttle and rudder as simulation controls", "[joystick]")
{
	Stick s;
	s.axis(X, 255).axis(Y, 255).axis(Z, 255).add(2, 0xBB, 0, 255).add(2, 0xBA, 0, 255).ready();
	CHECK(AutoThrottleAxis(s.state) == JOY_SLIDER0);
	CHECK(s.set(2, 0xBA, 255).axis[JOY_RZ] == 1.0f);
}

TEST_CASE("Stick without a throttle, and a gamepad", "[joystick]")
{
	Stick s;
	s.axis(X, 255).axis(Y, 255).buttons(2).ready();
	CHECK(AutoThrottleAxis(s.state) == -1);

	Stick pad;
	pad.axis(X, 255).axis(Y, 255).axis(Z, 255).axis(RZ, 255).ready();
	pad.state.type = JoystickType(1, 5);
	CHECK(AutoThrottleAxis(pad.state) == -1);
}

TEST_CASE("Axes are centred until the device reports them", "[joystick]")
{
	Stick s;
	s.axis(X, 1023).axis(Y, 1023).axis(SLIDER, 255).ready();
	s.set(1, Y, 300);
	CHECK(s.state.axis[JOY_X] == 0.0f);
	CHECK_FALSE(s.state.known[JOY_X]);
	CHECK_FALSE(s.state.known[JOY_SLIDER0]);
	CHECK(s.state.known[JOY_Y]);
}

TEST_CASE("Unusual axis ranges", "[joystick]")
{
	Stick s;
	s.axis(X, 127, -127).add(1, Y, 0, -1, 8).add(1, RZ, 0, -1, 16).axis(RX, 100).ready();
	CHECK(s.set(1, X, -127).axis[JOY_X] == -1.0f);
	CHECK(s.set(1, X, 0).axis[JOY_X] == 0.0f);
	CHECK(s.set(1, Y, -1).axis[JOY_Y] == 1.0f); // 255 read as a signed number
	CHECK(s.set(1, Y, 0).axis[JOY_Y] == -1.0f);
	CHECK(s.set(1, RZ, 65535).axis[JOY_RZ] == 1.0f);
	CHECK(s.set(1, RX, 200).axis[JOY_RX] == 1.0f); // past the declared range
}

TEST_CASE("Hat switches", "[joystick]")
{
	auto dir = [](long min, long max, long v) {
		Stick s;
		s.axis(HAT, max, min).ready();
		return s.set(1, HAT, v).pov[0];
	};
	CHECK(dir(0, 7, 0) == 0);
	CHECK(dir(0, 7, 3) == 13500);
	CHECK(dir(0, 7, 8) == -1);
	CHECK(dir(0, 7, 15) == -1);
	CHECK(dir(1, 8, 0) == -1);
	CHECK(dir(1, 8, 3) == 9000);
	CHECK(dir(0, 3, 1) == 9000);
	CHECK(dir(0, 15, 2) == 9000);
	CHECK(dir(0, 15, 15) == -1);
	CHECK(dir(0, 359, 90) == 9000);
	CHECK(dir(0, 36000, 27000) == 27000);
	CHECK(dir(0, 36000, 65535) == -1);

	Stick s;
	s.add(1, 0x90, 0, 1).add(1, 0x91, 0, 1).add(1, 0x92, 0, 1).add(1, 0x93, 0, 1).ready();
	CHECK(s.state.nPOV == 1);
	CHECK(s.set(1, 0x90, 1).pov[0] == 0);
	CHECK(s.set(1, 0x92, 1).pov[0] == 4500);
	CHECK(s.set(1, 0x90, 0).pov[0] == 9000);
	CHECK(s.set(1, 0x92, 0).pov[0] == -1);
}

TEST_CASE("Buttons keep the numbers of the manufacturer", "[joystick]")
{
	Stick s;
	s.add(9, 3, 0, 1).add(9, 1, 0, 1).add(9, 1, 0, 1).add(9, 500, 0, 1).ready();
	CHECK(s.map[0].index == 2);
	CHECK(s.map[1].index == 0);
	CHECK(s.map[2].index == 3);
	CHECK(s.map[3].index == 4);
	CHECK(s.state.nButtons == 5);
}

TEST_CASE("A joystick is preferred over a gamepad", "[joystick]")
{
	CHECK(AutoJoystick({}) == -1);
	CHECK(AutoJoystick({ { "3D mouse", JOYTYPE_OTHER } }) == -1);
	CHECK(AutoJoystick({ { "Pad", JOYTYPE_GAMEPAD }, { "Stick", JOYTYPE_STICK } }) == 1);
	CHECK(AutoJoystick({ { "3D mouse", JOYTYPE_OTHER }, { "Pad", JOYTYPE_GAMEPAD } }) == 1);
	CHECK(JoystickType(1, 4) == JOYTYPE_STICK);
	CHECK(JoystickType(2, 0x20) == JOYTYPE_STICK);
	CHECK(JoystickType(1, 8) == JOYTYPE_OTHER);
}

TEST_CASE("Button functions work like keys", "[joystick]")
{
	Keymap km;
	char kstate[256] = {};
	km.HoldButton(OAPI_LKEY_WheelbrakeLeft);
	CHECK(km.IsLogicalKey(kstate, OAPI_LKEY_WheelbrakeLeft));
	CHECK_FALSE(km.IsLogicalKey(kstate, OAPI_LKEY_WheelbrakeRight));
	km.ReleaseButtons();
	CHECK_FALSE(km.IsLogicalKey(kstate, OAPI_LKEY_WheelbrakeLeft));

	DWORD key = Keymap::ButtonEvent(OAPI_LKEY_Pause);
	CHECK_FALSE(km.IsLogicalKey(key, kstate, OAPI_LKEY_Quicksave));
	CHECK(km.IsLogicalKey(key, kstate, OAPI_LKEY_Pause));
	CHECK(key == 0);
}

TEST_CASE("Button functions keep their value in the configuration file", "[joystick]")
{
	for (int func : Keymap::ButtonFunctions()) {
		int back = -1;
		INFO(Keymap::ButtonToStr(func));
		CHECK_FALSE(Keymap::ButtonLabel(func).empty());
		CHECK(Keymap::ButtonFromStr(Keymap::ButtonToStr(func).c_str(), back));
		CHECK(back == func);
	}
	int func = 7;
	CHECK_FALSE(Keymap::ButtonFromStr("No such thing", func));
	CHECK(func == 7);
	CHECK(Keymap::ButtonFromStr("key b ctrl", func));
	CHECK(func == JOYBTN_KEY(OAPI_KEY_B | KMOD_CTRL));
}

TEST_CASE("Joystick settings are saved and loaded", "[joystick]")
{
	Config a;
	a.SetDefaults();
	CHECK(std::string(a.CfgJoystickPrm.Device) == "auto");
	std::ostringstream plain;
	a.Write(plain);
	CHECK(plain.str().find("Joystick") == std::string::npos);

	strcpy(a.CfgJoystickPrm.Device, "Test Stick 3D");
	a.CfgJoystickPrm.ThrottleAxis = JOYTHROTTLE_RZ;
	a.CfgJoystickPrm.bThrottleInvert = a.CfgJoystickPrm.bPitchInvert = true;
	a.CfgJoystickPrm.Button[0] = 0;
	a.CfgJoystickPrm.Button[1] = JOYBTN_KEY(OAPI_KEY_B | KMOD_CTRL);
	a.CfgJoystickPrm.Button[31] = JOYBTN_LKEY(OAPI_LKEY_Pause);
	std::ostringstream os;
	a.Write(os);

	Config b;
	b.SetDefaults();
	std::istringstream is(os.str());
	b.Read(is);
	CHECK(memcmp(&a.CfgJoystickPrm, &b.CfgJoystickPrm, sizeof(CFG_JOYSTICKPRM)) == 0);
}
