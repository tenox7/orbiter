// Licensed under the MIT License

// Stands in for the macOS HID manager, so that joystick tests need no hardware.
// Load it with DYLD_INSERT_LIBRARIES. The device is a stick with twist, hat, slider
// and 12 buttons. ORBITER_FAKEJOYSTICK names a file with its state, one item per line:
//   connected 1
//   x 0..1023, y 0..1023, rz 0..255, slider 0..255, hat 0..8 (8: centred), b1..b12 0..1
// An item that is not in the file has not been reported by the device yet.
// With ORBITER_FAKEJOYSTICK_XK12 set, it is an X-keys XK-12 Joystick: rz (0..255) is a
// knob, and the buttons are in the reports of a second interface.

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

static int manager, device, device2; // only their addresses are used
#define DEVICE ((IOHIDDeviceRef)&device)
#define DEVICE2 ((IOHIDDeviceRef)&device2)

static int xk12;
static IOHIDReportCallback report;
static void *reportContext;
static uint8_t *reportBuffer;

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
		if (cb && xk12) cb(NULL, kIOReturnSuccess, NULL, DEVICE2);
		if (!now) report = NULL;
	}
	if (report) {
		uint8_t r[32] = { 0 };
		for (int i = 0; i < NELEMENT; i++)
			if (element[i].page == 9 && element[i].known && element[i].value)
				r[2 + (element[i].usage - 1) % 4] |= 1 << (element[i].usage - 1) / 4;
		memcpy(reportBuffer, r, sizeof(r));
		report(reportContext, kIOReturnSuccess, DEVICE2, kIOHIDReportTypeInput, 0, reportBuffer, sizeof(r));
	}
}

static void Tick(CFRunLoopTimerRef timer, void *info) { ReadState(); }

static IOHIDManagerRef Create(CFAllocatorRef a, IOOptionBits o) { return (IOHIDManagerRef)&manager; }
static void Match(IOHIDManagerRef m, CFArrayRef a) {}
static void OnAdded(IOHIDManagerRef m, IOHIDDeviceCallback cb, void *ctx) { added = cb; }
static void OnRemoved(IOHIDManagerRef m, IOHIDDeviceCallback cb, void *ctx) { removed = cb; }
static void OnReport(IOHIDDeviceRef d, uint8_t *buffer, CFIndex size, IOHIDReportCallback cb, void *ctx)
{
	reportBuffer = buffer;
	reportContext = ctx;
	report = cb;
}
static IOReturn Open(IOHIDManagerRef m, IOOptionBits o)
{
	xk12 = getenv("ORBITER_FAKEJOYSTICK_XK12") != NULL;
	const char *path = getenv("ORBITER_FAKEJOYSTICK");
	if (path) remove(path); // the state at the end of the previous test
	return kIOReturnSuccess;
}
static void Schedule(IOHIDManagerRef m, CFRunLoopRef loop, CFStringRef mode)
{
	CFRunLoopTimerRef t = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0.01, 0, 0, Tick, NULL);
	CFRunLoopAddTimer(loop, t, mode);
	CFRelease(t);
}

static CFTypeRef Property(IOHIDDeviceRef d, CFStringRef key)
{
	static CFNumberRef page, usage, page2, vendor;
	if (!page) {
		int p = 1, u = 4, p2 = 12, v = 0x05F3;
		page2 = CFNumberCreate(NULL, kCFNumberIntType, &p2);
		vendor = CFNumberCreate(NULL, kCFNumberIntType, &v);
		page = CFNumberCreate(NULL, kCFNumberIntType, &p);
		usage = CFNumberCreate(NULL, kCFNumberIntType, &u);
	}
	if (CFEqual(key, CFSTR(kIOHIDProductKey))) return xk12 ? CFSTR("XK-12 Joystick") : CFSTR("Test Stick 3D ");
	if (CFEqual(key, CFSTR(kIOHIDPrimaryUsagePageKey))) return d == DEVICE2 ? page2 : page;
	if (CFEqual(key, CFSTR(kIOHIDVendorIDKey)) && xk12) return vendor;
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
static CFIndex IntegerValue(IOHIDValueRef v)
{
	if (xk12 && E(v)->page == 9) return 0;
	return E(v)->known ? E(v)->value : 0;
}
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
INTERPOSE(OnReport, IOHIDDeviceRegisterInputReportCallback);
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
