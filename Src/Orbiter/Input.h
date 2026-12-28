// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// User input: keyboard state and events, and joystick
// =======================================================================

#ifndef __INPUT_H
#define __INPUT_H

#include <windows.h>
#include <string>
#include <vector>
#include "OrbiterJoystick.h"

class Orbiter;

struct JoyState {
	LONG lX, lY, lZ;
	LONG lRx, lRy, lRz;
	LONG rglSlider[2];
	DWORD rgdwPOV[4];
	BYTE rgbButtons[128];
	BYTE pressed[128];	// buttons that went down since the last poll
	bool bShift;		// a button with the shift function is held down
	bool bThrottle;		// lThrottle is valid
	LONG lThrottle;		// -1000 (full) .. 0 (idle)
	double throttleStep; // change of the engine level (0..1) with a knob
};

struct KeyEvent {
	DWORD key;
	bool down;
};

class InputManager {
	friend class Orbiter;

public:
	InputManager (Orbiter *pOrbiter);
	~InputManager ();

	HRESULT Create ();
	void Destroy ();

	void SetRenderWindow (HWND hWnd);

	bool CreateKbdDevice ();
	bool CreateJoyDevice ();
	void DestroyDevices ();

	bool HasKeyboard () const { return m_bKbd; }

	void GetKeyState (char kstate[256]) const;
	void TakeKeyEvents (std::vector<KeyEvent> &events);

	std::vector<std::string> Joysticks () const;
	// names of the connected joysticks

	std::string JoystickName () const { return m_bJoy ? m_joyName : ""; }
	// name of the joystick in use, or ""

	void OptionChanged (DWORD cat, DWORD item);

	bool PollJoystick (JoyState *js);

	bool GetJoystickRaw (oplat::JoystickRaw &raw) const;
	// current state without dead zone, for display

	struct JoyProp {
		bool bThrottle;		// the joystick has a throttle
		bool bRudder;
		int ThrottleAxis;	// oplat::JoyAxis
		bool bSync;			// do not use the throttle until it is moved
	};

protected:
	HRESULT SetJoystickProperties ();

	void SelectJoystick ();
	// Open the joystick the user wants. Call when devices or settings changed.

private:
	Orbiter *orbiter;
	JoyProp joyprop;
	HWND m_hWnd;
	bool m_bKbd;
	bool m_bJoy;
	bool m_bJoyEnabled;	// joystick input is requested (a render window exists)
	int m_joyGeneration;
	std::string m_joyName;
	oplat::KnobTracker m_joyKnob; // throttle or rudder that is a knob
	oplat::KnobRudder m_joyKnobRudder;
	std::vector<BYTE> m_joyButtons; // previous state, empty after a joystick was opened
};

#endif // !__INPUT_H
