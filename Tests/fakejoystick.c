// Licensed under the MIT License

// Stands in for the macOS HID manager, so that joystick tests need no hardware.
// Load it with DYLD_INSERT_LIBRARIES. The device is a stick with twist, hat, slider
// and 12 buttons. ORBITER_FAKEJOYSTICK names a file with its state, one item per line:
//   connected 1
//   x 0..1023, y 0..1023, rz 0..255, slider 0..255, hat 0..8 (8: centred), b1..b12 0..1
// An item that is not in the file has not been reported by the device yet.

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const char *name;
	uint32_t page, usage;
	CFIndex min, max;
	uint32_t bits;
	int known;
	CFIndex value;
} Element;

static Element element[] = {
	{ "x", 1, 0x30, 0, 1023, 10 }, { "y", 1, 0x31, 0, 1023, 10 }, { "hat", 1, 0x39, 0, 7, 4 },
	{ "rz", 1, 0x35, 0, 255, 8 },
	{ "b1", 9, 1, 0, 1, 1 }, { "b2", 9, 2, 0, 1, 1 }, { "b3", 9, 3, 0, 1, 1 }, { "b4", 9, 4, 0, 1, 1 },
	{ "b5", 9, 5, 0, 1, 1 }, { "b6", 9, 6, 0, 1, 1 }, { "b7", 9, 7, 0, 1, 1 }, { "b8", 9, 8, 0, 1, 1 },
	{ "slider", 1, 0x36, 0, 255, 8 },
	{ "b9", 9, 9, 0, 1, 1 }, { "b10", 9, 10, 0, 1, 1 }, { "b11", 9, 11, 0, 1, 1 }, { "b12", 9, 12, 0, 1, 1 }
};
enum { NELEMENT = sizeof(element) / sizeof(element[0]) };

static int manager, device; // only their addresses are used
#define DEVICE ((IOHIDDeviceRef)&device)

static IOHIDDeviceCallback added, removed;
static int connected;

static void ReadState(void)
{
	const char *path = getenv("ORBITER_FAKEJOYSTICK");
	FILE *f = path ? fopen(path, "r") : NULL;
	if (!f) return;
	int now = 0;
	char name[32];
	long value;
	for (int i = 0; i < NELEMENT; i++) element[i].known = 0;
	while (fscanf(f, "%31s %ld", name, &value) == 2) {
		if (!strcmp(name, "connected")) now = value != 0;
		for (int i = 0; i < NELEMENT; i++)
			if (!strcmp(name, element[i].name)) {
				element[i].known = 1;
				element[i].value = value;
			}
	}
	fclose(f);
	if (now != connected) {
		connected = now;
		IOHIDDeviceCallback cb = now ? added : removed;
		if (cb) cb(NULL, kIOReturnSuccess, NULL, DEVICE);
	}
}

static void Tick(CFRunLoopTimerRef timer, void *info) { ReadState(); }

static IOHIDManagerRef Create(CFAllocatorRef a, IOOptionBits o) { return (IOHIDManagerRef)&manager; }
static void Match(IOHIDManagerRef m, CFArrayRef a) {}
static void OnAdded(IOHIDManagerRef m, IOHIDDeviceCallback cb, void *ctx) { added = cb; }
static void OnRemoved(IOHIDManagerRef m, IOHIDDeviceCallback cb, void *ctx) { removed = cb; }
static IOReturn Open(IOHIDManagerRef m, IOOptionBits o) { return kIOReturnSuccess; }
static void Schedule(IOHIDManagerRef m, CFRunLoopRef loop, CFStringRef mode)
{
	CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0.01, 0, 0, Tick, NULL);
	CFRunLoopAddTimer(loop, t, mode);
	CFRelease(t);
}

static CFTypeRef Property(IOHIDDeviceRef d, CFStringRef key)
{
	static CFNumberRef page, usage;
	if (!page) {
		int p = 1, u = 4;
		page = CFNumberCreate(NULL, kCFNumberIntType, &p);
		usage = CFNumberCreate(NULL, kCFNumberIntType, &u);
	}
	if (CFEqual(key, CFSTR(kIOHIDProductKey))) return CFSTR("Test Stick 3D ");
	if (CFEqual(key, CFSTR(kIOHIDPrimaryUsagePageKey))) return page;
	if (CFEqual(key, CFSTR(kIOHIDPrimaryUsageKey))) return usage;
	return NULL;
}

static CFArrayRef Elements(IOHIDDeviceRef d, CFDictionaryRef match, IOOptionBits o)
{
	const void *list[NELEMENT];
	for (int i = 0; i < NELEMENT; i++) list[i] = &element[i];
	return CFArrayCreate(NULL, list, NELEMENT, NULL);
}

#define E(ref) ((const Element *)(ref))
static IOReturn GetValue(IOHIDDeviceRef d, IOHIDElementRef e, IOHIDValueRef *v) { *v = (IOHIDValueRef)e; return kIOReturnSuccess; }
static CFIndex IntegerValue(IOHIDValueRef v) { return E(v)->known ? E(v)->value : 0; }
static uint64_t TimeStamp(IOHIDValueRef v) { return E(v)->known; }
static IOHIDElementType Type(IOHIDElementRef e) { return E(e)->page == 9 ? kIOHIDElementTypeInput_Button : kIOHIDElementTypeInput_Misc; }
static uint32_t Page(IOHIDElementRef e) { return E(e)->page; }
static uint32_t Usage(IOHIDElementRef e) { return E(e)->usage; }
static CFIndex Min(IOHIDElementRef e) { return E(e)->min; }
static CFIndex Max(IOHIDElementRef e) { return E(e)->max; }
static uint32_t ReportSize(IOHIDElementRef e) { return E(e)->bits; }

#define INTERPOSE(mine, original) \
	__attribute__((used, section("__DATA,__interpose"))) static const struct { const void *a, *b; } \
	interpose_##mine = { (const void *)mine, (const void *)original }

INTERPOSE(Create, IOHIDManagerCreate);
INTERPOSE(Match, IOHIDManagerSetDeviceMatchingMultiple);
INTERPOSE(OnAdded, IOHIDManagerRegisterDeviceMatchingCallback);
INTERPOSE(OnRemoved, IOHIDManagerRegisterDeviceRemovalCallback);
INTERPOSE(Open, IOHIDManagerOpen);
INTERPOSE(Schedule, IOHIDManagerScheduleWithRunLoop);
INTERPOSE(Property, IOHIDDeviceGetProperty);
INTERPOSE(Elements, IOHIDDeviceCopyMatchingElements);
INTERPOSE(GetValue, IOHIDDeviceGetValue);
INTERPOSE(IntegerValue, IOHIDValueGetIntegerValue);
INTERPOSE(TimeStamp, IOHIDValueGetTimeStamp);
INTERPOSE(Type, IOHIDElementGetType);
INTERPOSE(Page, IOHIDElementGetUsagePage);
INTERPOSE(Usage, IOHIDElementGetUsage);
INTERPOSE(Min, IOHIDElementGetLogicalMin);
INTERPOSE(Max, IOHIDElementGetLogicalMax);
INTERPOSE(ReportSize, IOHIDElementGetReportSize);
