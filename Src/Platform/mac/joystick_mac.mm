#import <Foundation/Foundation.h>
#import <IOKit/hid/IOHIDManager.h>
#include "joystick_core.h"
#include <mutex>

namespace {

struct Device {
	IOHIDDeviceRef ref;
	oplat::JoystickInfo info;
	std::vector<IOHIDElementRef> elements;
	std::vector<oplat::JoyElement> map;
	oplat::JoystickRaw state;
};

// Device changes are delivered only when we ask for them, on the main thread
const CFStringRef RUNLOOP_MODE = CFSTR("OrbiterJoystick");

IOHIDManagerRef g_manager = nullptr;
std::vector<Device> g_devices;
int g_open = -1;
int g_generation = 0;
std::mutex g_lock;

std::string DeviceName(IOHIDDeviceRef d)
{
	CFTypeRef p = IOHIDDeviceGetProperty(d, CFSTR(kIOHIDProductKey));
	if (p && CFGetTypeID(p) == CFStringGetTypeID()) {
		NSString *s = [(__bridge NSString *)p stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
		if (s.length) return s.UTF8String;
	}
	return "Game controller";
}

unsigned DeviceNumber(IOHIDDeviceRef d, CFStringRef key)
{
	CFTypeRef p = IOHIDDeviceGetProperty(d, key);
	int n = 0;
	if (p && CFGetTypeID(p) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)p, kCFNumberIntType, &n);
	return (unsigned)n;
}

void CollectElements(Device &dev)
{
	CFArrayRef els = IOHIDDeviceCopyMatchingElements(dev.ref, nullptr, kIOHIDOptionsTypeNone);
	if (!els) return;
	std::vector<oplat::HidElement> hid;
	for (CFIndex i = 0; i < CFArrayGetCount(els); i++) {
		IOHIDElementRef e = (IOHIDElementRef)CFArrayGetValueAtIndex(els, i);
		IOHIDElementType t = IOHIDElementGetType(e);
		if (t != kIOHIDElementTypeInput_Misc && t != kIOHIDElementTypeInput_Button && t != kIOHIDElementTypeInput_Axis) continue;
		dev.elements.push_back(e);
		hid.push_back({ IOHIDElementGetUsagePage(e), IOHIDElementGetUsage(e),
			(long)IOHIDElementGetLogicalMin(e), (long)IOHIDElementGetLogicalMax(e), (int)IOHIDElementGetReportSize(e) });
	}
	dev.map = oplat::MapJoystick(hid, dev.state);
	CFRelease(els); // the device keeps its elements
}

void DeviceAdded(void *, IOReturn, void *, IOHIDDeviceRef d)
{
	std::lock_guard<std::mutex> lk(g_lock);
	for (auto &dev : g_devices)
		if (dev.ref == d) return;
	Device dev;
	dev.ref = d;
	dev.info.name = DeviceName(d);
	dev.info.type = dev.state.type = oplat::JoystickType(
		DeviceNumber(d, CFSTR(kIOHIDPrimaryUsagePageKey)), DeviceNumber(d, CFSTR(kIOHIDPrimaryUsageKey)));
	CollectElements(dev);
	bool usable = dev.state.nButtons > 0 || dev.state.nPOV > 0;
	for (bool b : dev.state.hasAxis) usable = usable || b;
	if (!usable) return;
	g_devices.push_back(dev);
	g_generation++;
}

void DeviceRemoved(void *, IOReturn, void *, IOHIDDeviceRef d)
{
	std::lock_guard<std::mutex> lk(g_lock);
	for (size_t i = 0; i < g_devices.size(); i++) {
		if (g_devices[i].ref == d) {
			if (g_open == (int)i) g_open = -1;
			else if (g_open > (int)i) g_open--;
			g_devices.erase(g_devices.begin() + i);
			g_generation++;
			return;
		}
	}
}

void EnsureManager()
{
	if (g_manager) return;
	g_manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
	NSArray *match = @[
		@{ @kIOHIDDeviceUsagePageKey: @(kHIDPage_GenericDesktop), @kIOHIDDeviceUsageKey: @(kHIDUsage_GD_Joystick) },
		@{ @kIOHIDDeviceUsagePageKey: @(kHIDPage_GenericDesktop), @kIOHIDDeviceUsageKey: @(kHIDUsage_GD_GamePad) },
		@{ @kIOHIDDeviceUsagePageKey: @(kHIDPage_GenericDesktop), @kIOHIDDeviceUsageKey: @(kHIDUsage_GD_MultiAxisController) },
		@{ @kIOHIDDeviceUsagePageKey: @(kHIDPage_Simulation) },
	];
	IOHIDManagerSetDeviceMatchingMultiple(g_manager, (__bridge CFArrayRef)match);
	IOHIDManagerRegisterDeviceMatchingCallback(g_manager, DeviceAdded, nullptr);
	IOHIDManagerRegisterDeviceRemovalCallback(g_manager, DeviceRemoved, nullptr);
	IOHIDManagerScheduleWithRunLoop(g_manager, CFRunLoopGetMain(), RUNLOOP_MODE);
	IOReturn rc = IOHIDManagerOpen(g_manager, kIOHIDOptionsTypeNone);
	if (rc != kIOReturnSuccess) NSLog(@"Joystick: cannot open the HID manager (0x%08x)", rc);
	CFRunLoopRunInMode(RUNLOOP_MODE, 0.05, false);
}

void Update()
{
	EnsureManager();
	if (![NSThread isMainThread]) return;
	while (CFRunLoopRunInMode(RUNLOOP_MODE, 0, true) == kCFRunLoopRunHandledSource) {}
}

}

namespace oplat {

std::vector<JoystickInfo> EnumerateJoysticks()
{
	Update();
	std::lock_guard<std::mutex> lk(g_lock);
	std::vector<JoystickInfo> list;
	for (auto &d : g_devices) list.push_back(d.info);
	return list;
}

int JoystickGeneration()
{
	Update();
	std::lock_guard<std::mutex> lk(g_lock);
	return g_generation;
}

bool OpenJoystick(int index)
{
	Update();
	std::lock_guard<std::mutex> lk(g_lock);
	g_open = (index >= 0 && index < (int)g_devices.size()) ? index : -1;
	return g_open >= 0;
}

void CloseJoystick()
{
	std::lock_guard<std::mutex> lk(g_lock);
	g_open = -1;
}

int CurrentJoystick()
{
	std::lock_guard<std::mutex> lk(g_lock);
	return g_open;
}

bool PollJoystick(JoystickRaw &out)
{
	std::lock_guard<std::mutex> lk(g_lock);
	if (g_open < 0) return false;
	Device &dev = g_devices[g_open];
	std::vector<HidValue> values(dev.elements.size());
	for (size_t i = 0; i < values.size(); i++) {
		values[i] = { false, 0 };
		if (dev.map[i].kind == JoyElement::NONE) continue;
		IOHIDValueRef v = nullptr;
		if (IOHIDDeviceGetValue(dev.ref, dev.elements[i], &v) != kIOReturnSuccess || !v) continue;
		// The time is 0 until the device reports the element: a joystick at rest can
		// stay silent, and its axes must not read as fully to one side
		values[i] = { IOHIDValueGetTimeStamp(v) != 0, (long)IOHIDValueGetIntegerValue(v) };
	}
	DecodeJoystick(dev.map, values, dev.state);
	out = dev.state;
	return true;
}

}
