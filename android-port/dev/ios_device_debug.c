// The part of ios_device that needs Apple's image for developers: pictures of the screen, and starting the app.
#include "ios_device.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { kAlreadyMounted = (int)0xe8000076, kLongestPacket = 4096 };

static CFDataRef ReadFile(const char* path)
{
	FILE* const file = fopen(path, "rb");
	if (!file)
	{
		perror(path);
		exit(1);
	}
	UInt8 bytes[1024];
	const size_t size = fread(bytes, 1, sizeof bytes, file);
	fclose(file);
	return CFDataCreate(NULL, bytes, (CFIndex)size);
}

void Mount(Device device, const char* image)
{
	char signature[2048];
	snprintf(signature, sizeof signature, "%s.signature", image);
	const void* names[] = {CFSTR("ImageSignature"), CFSTR("ImageType")};
	const void* values[] = {ReadFile(signature), CFSTR("Developer")};
	CFDictionaryRef const options = CFDictionaryCreate(
		NULL, names, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	const int error = AMDeviceMountImage(device, Text(image), options, NULL, NULL);
	if (error != kAlreadyMounted)
	{
		Check(error, "the image for developers");
	}
	puts("mounted");
}

// ---- a picture of the screen: lists of values go to and fro, of which the first says what it is

static CFArrayRef Receive(Service service)
{
	CFPropertyListRef message = NULL;
	CFPropertyListFormat format;
	Check(AMDServiceConnectionReceiveMessage(service, &message, &format), "the device's answer");
	if (!message || CFGetTypeID(message) != CFArrayGetTypeID())
	{
		fputs("the device's answer isn't understood\n", stderr);
		exit(1);
	}
	return message;
}

static void Send(Service service, const void** values, int count)
{
	CFArrayRef const message = CFArrayCreate(NULL, values, count, &kCFTypeArrayCallBacks);
	Check(AMDServiceConnectionSendMessage(service, message, kCFPropertyListBinaryFormat_v1_0), "asking the device");
}

void SaveScreen(Device device, const char* path)
{
	Service service;
	Check(AMDeviceSecureStartService(device, CFSTR("com.apple.mobile.screenshotr"), NULL, &service),
		"pictures of the screen (is the image for developers mounted?)");
	CFArrayRef const version = Receive(service);
	const void* agreed[] = {CFSTR("DLMessageVersionExchange"), CFSTR("DLVersionsOk"), CFArrayGetValueAtIndex(version, 1)};
	Send(service, agreed, 3);
	Receive(service); // it is ready

	const void* name[] = {CFSTR("MessageType")};
	const void* value[] = {CFSTR("ScreenShotRequest")};
	const void* request[] = {CFSTR("DLMessageProcessMessage"),
		CFDictionaryCreate(NULL, name, value, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks)};
	Send(service, request, 2);
	CFArrayRef const answer = Receive(service);
	CFDataRef const picture = CFArrayGetCount(answer) > 1
								  ? CFDictionaryGetValue(CFArrayGetValueAtIndex(answer, 1), CFSTR("ScreenShotData"))
								  : NULL;
	FILE* const file = picture ? fopen(path, "wb") : NULL;
	if (!file)
	{
		fputs("no picture\n", stderr);
		exit(1);
	}
	fwrite(CFDataGetBytePtr(picture), 1, (size_t)CFDataGetLength(picture), file);
	fclose(file);
}

// ---- starting the app, by the device's debugger: it takes texts such as $c#63, with a sum of the letters at the end

static void Ask(Service service, const char* text, char* answer)
{
	char packet[kLongestPacket];
	unsigned char sum = 0;
	for (const char* letter = text; *letter; ++letter)
	{
		sum += (unsigned char)*letter;
	}
	const int length = snprintf(packet, sizeof packet, "$%s#%02x", text, sum);
	AMDServiceConnectionSend(service, packet, (size_t)length);
	int size = 0;
	char letter = 0;
	int isInAnswer = 0;
	while (AMDServiceConnectionReceive(service, &letter, 1) == 1 && letter != '#')
	{
		if (letter == '$')
		{
			isInAnswer = 1;
		}
		else if (isInAnswer && size < kLongestPacket - 1)
		{
			answer[size++] = letter;
		}
	}
	answer[size] = 0;
	char ends[2];
	AMDServiceConnectionReceive(service, ends, sizeof ends);
	AMDServiceConnectionSend(service, "+", 1);
}

static void AskSurely(Service service, const char* text, const char* what)
{
	char answer[kLongestPacket];
	Ask(service, text, answer);
	if (strncmp(answer, "OK", 2))
	{
		fprintf(stderr, "%s: %s\n", what, answer);
		exit(1);
	}
}

static void FindApp(Device device, const char* identifier, char* path, CFIndex size)
{
	CFDictionaryRef apps = NULL;
	Check(AMDeviceLookupApplications(device, NULL, &apps), "the apps");
	CFDictionaryRef const app = CFDictionaryGetValue(apps, Text(identifier));
	CFStringRef const its = app ? CFDictionaryGetValue(app, CFSTR("Path")) : NULL;
	if (!its || !CFStringGetCString(its, path, size, kCFStringEncodingUTF8))
	{
		fprintf(stderr, "%s isn't on the device\n", identifier);
		exit(1);
	}
}

void StartApp(Device device, const char* identifier, int count, char** variables)
{
	char path[1024];
	FindApp(device, identifier, path, sizeof path);
	Service service;
	Check(AMDeviceSecureStartService(device, CFSTR("com.apple.debugserver.DVTSecureSocketProxy"), NULL, &service),
		"the debugger (is the image for developers mounted?)");
	char text[kLongestPacket];
	for (int i = 0; i < count; ++i)
	{
		snprintf(text, sizeof text, "QEnvironment:%s", variables[i]);
		AskSurely(service, text, variables[i]);
	}
	int length = snprintf(text, sizeof text, "A%zu,0,", 2 * strlen(path));
	for (const char* letter = path; *letter; ++letter)
	{
		length += snprintf(text + length, sizeof text - (size_t)length, "%02x", (unsigned char)*letter);
	}
	AskSurely(service, text, "the app's program");
	AskSurely(service, "qLaunchSuccess", "starting (is the device unlocked?)");
	AskSurely(service, "D", "letting it go on");
	puts("started");
}

void ShowLog(Device device, int seconds)
{
	Service service;
	Check(AMDeviceSecureStartService(device, CFSTR("com.apple.syslog_relay"), NULL, &service), "the device's log");
	const time_t end = time(NULL) + seconds;
	char text[1 << 14];
	while (time(NULL) < end)
	{
		const int count = AMDServiceConnectionReceive(service, text, sizeof text);
		if (count <= 0)
		{
			break;
		}
		fwrite(text, 1, (size_t)count, stdout);
	}
	fflush(stdout);
}
