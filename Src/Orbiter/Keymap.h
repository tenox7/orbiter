// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// key mapping interface
// =======================================================================

#ifndef __KEYMAP_H
#define __KEYMAP_H

#include "windows.h"
#include "Orbitersdk.h"

// key modifier list
#define KMOD_LSHIFT 0x0100
#define KMOD_RSHIFT 0x0200
#define KMOD_SHIFT  (KMOD_LSHIFT|KMOD_RSHIFT)
#define KMOD_LCTRL  0x0400
#define KMOD_RCTRL  0x0800
#define KMOD_CTRL   (KMOD_LCTRL|KMOD_RCTRL)
#define KMOD_LALT   0x1000
#define KMOD_RALT   0x2000
#define KMOD_ALT    (KMOD_LALT|KMOD_RALT)
#define KMOD_CAPS   0x4000

#include <string>
#include <vector>

// Functions of a joystick button (0: none)
#define JOYBTN_LKEY(lfunc) ((lfunc)+1)		// a logical function (OAPI_LKEY_xxx)
#define JOYBTN_SHIFT       0x1000			// while held, roll is yaw and the hat scrolls the panel
#define JOYBTN_BRAKES      0x1001			// both wheel brakes
#define JOYBTN_KEY(key)    (0x10000|(key))	// a key (with modifiers) for the spacecraft

enum KeyPreset {
	KEYPRESET_ORBITER = 0,
	KEYPRESET_MAC = 1,
	KEYPRESET_CUSTOM = 2,
	KEYPRESET_COUNT
};

class Keymap {
public:
	Keymap ();

	void SetDefault ();
	// set orbiter-default key mapping

	void SetPreset (int preset);

	void Load (int preset, const char *fname);

	static const char *PresetName (int preset);
	static int Count () { return LKEY_COUNT; }
	static std::string FuncLabel (int lfunc);
	std::string KeyLabel (int lfunc) const;

	static std::string ButtonLabel (int button);
	// description of a joystick button function

	static std::string ButtonToStr (int button);
	static bool ButtonFromStr (const char *str, int &button);
	// joystick button function to and from its name in the configuration file

	static const std::vector<int> &ButtonFunctions ();
	// all joystick button functions the user can select

	static DWORD ButtonEvent (int lfunc) { return 0x10000 + lfunc; }
	// key event for a logical function that is requested with a joystick button

	void ReleaseButtons () { held.assign (LKEY_COUNT, false); }
	void HoldButton (int lfunc) { held[lfunc] = true; }
	// logical functions that are active because a joystick button is held down

	bool IsFlightKey (DWORD key, char *kstate) const;

	bool SplitRCS () const;

	bool Read (const char *fname);
	// parse keymap table from file

	void Write (const char *fname);
	// write keymap table to file

	bool IsLogicalKey (char *kstate, int lfunc) const;
	// return true if logical function lfunc is selected by key state kstate

	bool IsLogicalKey (DWORD &key, char *kstate, int lfunc, bool clearkey = true) const;
	// return true if logical function lfunc is selected by key and kstate
	// (kstate only used for modifier keys)
	// if clearkey == true then key is set to 0 on return, if a match is found

private:
	bool IsMatchingModifier (char *kstate, WORD key) const;
	bool IsFlightFunc (int lfunc) const;

	static bool ScanStr (char *cbuf, WORD &key);
	static char *PrintStr (char *cbuf, WORD key);
	static std::string ChordLabel (WORD key);

	WORD func[LKEY_COUNT];
	// list of logical function keys
	// LOBYTE: key id; HIBYTE: modifier (see modifier list)

	std::vector<bool> held;
};

#endif // !__KEYMAP_H