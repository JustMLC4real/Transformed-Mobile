// What the two files of the tool ios_device share, with the functions of Apple's MobileDevice that they use.
#pragma once
#include <CoreFoundation/CoreFoundation.h>

typedef struct AMDevice* Device;
typedef struct AMDServiceConnection* Service;

extern int AMDeviceSecureStartService(Device, CFStringRef, CFDictionaryRef, Service*);
extern int AMDServiceConnectionSend(Service, const void*, size_t);
extern int AMDServiceConnectionReceive(Service, void*, size_t);
extern int AMDServiceConnectionSendMessage(Service, CFPropertyListRef, CFPropertyListFormat);
extern int AMDServiceConnectionReceiveMessage(Service, CFPropertyListRef*, CFPropertyListFormat*);
extern int AMDeviceLookupApplications(Device, CFDictionaryRef, CFDictionaryRef*);
extern int AMDeviceMountImage(Device, CFStringRef, CFDictionaryRef, void*, void*);

// ---- ios_device.c

void Check(int error, const char* what); // ends the program, and tells why, when there is an error
CFStringRef Text(const char* text);

// ---- ios_device_debug.c

// Apple's image for developers, out of Xcode (iPhoneOS.platform/DeviceSupport), with its .signature beside it. The next two
// need it; it stays until the device starts anew.
void Mount(Device device, const char* image);

void SaveScreen(Device device, const char* path); // as a .png or .tiff, whichever the device gives

// The device's own log, for so many seconds. It needs no image.
void ShowLog(Device device, int seconds);

// Starts the app, or starts it again; it goes on by itself. variables: NAME=value for its environment.
void StartApp(Device device, const char* identifier, int count, char** variables);
