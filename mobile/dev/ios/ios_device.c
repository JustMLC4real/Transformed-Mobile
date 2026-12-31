// Puts the app on an iPhone or iPad by cable, and files in and out of its documents. Xcode's own devicectl does that only
// from iOS 17 on. It uses Apple's MobileDevice, the library that Finder and Xcode use for it.
//
//   ios_device install <TransformedMobile.app>
//   ios_device uninstall <app's identifier>         (with everything in it: the game's files, the progress and the settings)
//   ios_device push <app's identifier> <file or folder> <name there>     (a file that is there in that size is skipped)
//   ios_device pull <app's identifier> <name there> <file>
//   ios_device list <app's identifier> <folder there>
//   ios_device mount <DeveloperDiskImage.dmg>       (the next two need it: see ios_device.h)
//   ios_device shot <file.png>
//   ios_device start <app's identifier> [NAME=value ...]
//   ios_device log <seconds>                        (what iOS and its apps write down meanwhile)
//
// Built with: clang dev/ios/ios_device*.c -o build_ios/ios_device -F /Library/Apple/System/Library/PrivateFrameworks
// -framework MobileDevice -framework CoreFoundation
#include "ios_device.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct AfcConnection* Afc;
typedef struct { Device device; unsigned message; } Notice;
typedef int Progress(CFDictionaryRef state, void* data);

extern int AMDeviceNotificationSubscribe(void (*)(Notice*, void*), unsigned, unsigned, void*, void**);
extern int AMDeviceConnect(Device);
extern int AMDeviceValidatePairing(Device);
extern int AMDeviceStartSession(Device);
extern int AMDeviceStopSession(Device);
extern int AMDeviceDisconnect(Device);
extern int AMDeviceGetInterfaceType(Device);
extern int AMDeviceSecureTransferPath(int, Device, CFURLRef, CFDictionaryRef, Progress*, void*);
extern int AMDeviceSecureInstallApplication(int, Device, CFURLRef, CFDictionaryRef, Progress*, void*);
extern int AMDeviceSecureUninstallApplication(int, Device, CFStringRef, CFDictionaryRef, Progress*, void*);
extern int AMDeviceCreateHouseArrestService(Device, CFStringRef, CFDictionaryRef, Afc*);
extern CFStringRef AMDCopyErrorText(int);
extern int AFCDirectoryCreate(Afc, const char*);
extern int AFCDirectoryOpen(Afc, const char*, void**);
extern int AFCDirectoryRead(Afc, void*, char**);
extern int AFCDirectoryClose(Afc, void*);
extern int AFCFileInfoOpen(Afc, const char*, void**);
extern int AFCKeyValueRead(void*, char**, char**);
extern int AFCKeyValueClose(void*);
extern int AFCFileRefOpen(Afc, const char*, unsigned long long, unsigned long long*);
extern int AFCFileRefRead(Afc, unsigned long long, void*, size_t*);
extern int AFCFileRefWrite(Afc, unsigned long long, const void*, size_t);
extern int AFCFileRefClose(Afc, unsigned long long);

enum { kByCable = 1, kConnected = 1, kRead = 1, kWrite = 3, kBlock = 1 << 20, kLongestPath = 2048 };

static int g_count;
static char** g_words;
static long long g_sent;

void Check(int error, const char* what)
{
	if (!error)
	{
		return;
	}
	char text[512] = "";
	CFStringRef const reason = AMDCopyErrorText(error);
	if (reason)
	{
		CFStringGetCString(reason, text, sizeof text, kCFStringEncodingUTF8);
	}
	fprintf(stderr, "%s: 0x%x %s\n", what, (unsigned)error, text);
	exit(1);
}

CFStringRef Text(const char* text)
{
	return CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
}

// ---- the app

static int TellProgress(CFDictionaryRef state, void* data)
{
	static char last[256];
	char now[256] = "";
	CFStringRef const status = CFDictionaryGetValue(state, CFSTR("Status"));
	if (status && CFStringGetCString(status, now, sizeof now, kCFStringEncodingUTF8) && strcmp(now, last))
	{
		puts(strcpy(last, now));
	}
	return 0;
}

static void Install(Device device, const char* app)
{
	char whole[PATH_MAX];
	if (!realpath(app, whole))
	{
		perror(app);
		exit(1);
	}
	CFURLRef const url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8*)whole, strlen(whole), true);
	const void* names[] = {CFSTR("PackageType")};
	const void* values[] = {CFSTR("Developer")};
	CFDictionaryRef const options = CFDictionaryCreate(
		NULL, names, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	Check(AMDeviceSecureTransferPath(0, device, url, options, TellProgress, NULL), "sending the app");
	Check(AMDeviceSecureInstallApplication(0, device, url, options, TellProgress, NULL), "installing the app");
	puts("installed");
}

static void Uninstall(Device device, const char* identifier)
{
	Check(AMDeviceSecureUninstallApplication(0, device, Text(identifier), NULL, TellProgress, NULL), "removing the app");
	puts("removed");
}

// ---- files

static long long SizeThere(Afc afc, const char* path)
{
	void* info;
	long long size = -1;
	if (AFCFileInfoOpen(afc, path, &info))
	{
		return size;
	}
	char *name, *value;
	while (!AFCKeyValueRead(info, &name, &value) && name && value)
	{
		if (!strcmp(name, "st_size"))
		{
			size = atoll(value);
		}
	}
	AFCKeyValueClose(info);
	return size;
}

static void PushFile(Afc afc, const char* from, const char* to, long long size)
{
	if (SizeThere(afc, to) == size)
	{
		return;
	}
	FILE* const file = fopen(from, "rb");
	unsigned long long there;
	if (!file)
	{
		perror(from);
		exit(1);
	}
	Check(AFCFileRefOpen(afc, to, kWrite, &there), to);
	char* const block = malloc(kBlock);
	for (size_t count; (count = fread(block, 1, kBlock, file)) > 0;)
	{
		Check(AFCFileRefWrite(afc, there, block, count), to);
		g_sent += (long long)count;
	}
	free(block);
	fclose(file);
	Check(AFCFileRefClose(afc, there), to);
	printf("%lld MB  %s\n", g_sent >> 20, to);
	fflush(stdout);
}

static void Push(Afc afc, const char* from, const char* to)
{
	struct stat info;
	if (stat(from, &info))
	{
		perror(from);
		exit(1);
	}
	if (!S_ISDIR(info.st_mode))
	{
		PushFile(afc, from, to, info.st_size);
		return;
	}
	Check(AFCDirectoryCreate(afc, to), to);
	DIR* const folder = opendir(from);
	for (struct dirent* entry; folder && (entry = readdir(folder));)
	{
		if (entry->d_name[0] != '.')
		{
			char fromEntry[kLongestPath], toEntry[kLongestPath];
			snprintf(fromEntry, sizeof fromEntry, "%s/%s", from, entry->d_name);
			snprintf(toEntry, sizeof toEntry, "%s/%s", to, entry->d_name);
			Push(afc, fromEntry, toEntry);
		}
	}
	closedir(folder);
}

static void Pull(Afc afc, const char* from, const char* to)
{
	unsigned long long there;
	Check(AFCFileRefOpen(afc, from, kRead, &there), from);
	FILE* const file = fopen(to, "wb");
	if (!file)
	{
		perror(to);
		exit(1);
	}
	char* const block = malloc(kBlock);
	for (;;)
	{
		size_t count = kBlock;
		Check(AFCFileRefRead(afc, there, block, &count), from);
		if (!count)
		{
			break;
		}
		fwrite(block, 1, count, file);
	}
	free(block);
	fclose(file);
	AFCFileRefClose(afc, there);
}

static void List(Afc afc, const char* path)
{
	void* folder;
	Check(AFCDirectoryOpen(afc, path, &folder), path);
	for (char* name; !AFCDirectoryRead(afc, folder, &name) && name;)
	{
		if (name[0] != '.')
		{
			char whole[kLongestPath];
			snprintf(whole, sizeof whole, "%s/%s", path, name);
			printf("%12lld  %s\n", SizeThere(afc, whole), name);
		}
	}
	AFCDirectoryClose(afc, folder);
}

// The app's documents, for the three above. What is said about a file begins with /Documents there.
static void Files(Device device)
{
	const void* names[] = {CFSTR("Command")};
	const void* values[] = {CFSTR("VendDocuments")};
	CFDictionaryRef const options = CFDictionaryCreate(
		NULL, names, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	Afc afc;
	Check(AMDeviceCreateHouseArrestService(device, Text(g_words[2]), options, &afc), "the app's documents");
	char there[kLongestPath];
	const int isPush = !strcmp(g_words[1], "push");
	snprintf(there, sizeof there, "/Documents/%s", g_words[isPush ? 4 : 3]);
	if (isPush)
	{
		char folder[kLongestPath];
		strcpy(folder, there);
		*strrchr(folder, '/') = 0;
		Check(AFCDirectoryCreate(afc, folder), folder);
		Push(afc, g_words[3], there);
	}
	else if (!strcmp(g_words[1], "pull"))
	{
		Pull(afc, there, g_words[4]);
	}
	else
	{
		List(afc, there);
	}
}

static void Found(Notice* notice, void* data)
{
	Device const device = notice->device;
	if (notice->message != kConnected || AMDeviceGetInterfaceType(device) != kByCable)
	{
		return;
	}
	Check(AMDeviceConnect(device), "connecting");
	Check(AMDeviceValidatePairing(device), "is this computer trusted?");
	Check(AMDeviceStartSession(device), "starting (is it unlocked?)");
	if (!strcmp(g_words[1], "install"))
	{
		Install(device, g_words[2]);
	}
	else if (!strcmp(g_words[1], "uninstall"))
	{
		Uninstall(device, g_words[2]);
	}
	else if (!strcmp(g_words[1], "mount"))
	{
		Mount(device, g_words[2]);
	}
	else if (!strcmp(g_words[1], "shot"))
	{
		SaveScreen(device, g_words[2]);
	}
	else if (!strcmp(g_words[1], "start"))
	{
		StartApp(device, g_words[2], g_count - 3, g_words + 3);
	}
	else if (!strcmp(g_words[1], "log"))
	{
		ShowLog(device, atoi(g_words[2]));
	}
	else
	{
		Files(device);
	}
	AMDeviceStopSession(device);
	AMDeviceDisconnect(device);
	exit(0);
}

int main(int count, char** words)
{
	const char* const kinds[] = {"install", "uninstall", "push", "pull", "list", "mount", "shot", "start", "log"};
	const int least[] = {3, 3, 5, 5, 4, 3, 3, 3, 3};
	int isKnown = 0;
	for (size_t i = 0; count > 1 && i < sizeof kinds / sizeof kinds[0]; ++i)
	{
		isKnown |= !strcmp(words[1], kinds[i]) && count >= least[i];
	}
	if (!isKnown)
	{
		fputs("ios_device install|uninstall|push|pull|list|mount|shot|start|log ... (see the head of its source)\n", stderr);
		return 2;
	}
	g_count = count;
	g_words = words;
	void* subscription;
	Check(AMDeviceNotificationSubscribe(Found, 0, 0, NULL, &subscription), "looking for devices");
	const double kLongestWait = 10; // seconds
	CFRunLoopRunInMode(kCFRunLoopDefaultMode, kLongestWait, false);
	fputs("no device found on the cable\n", stderr);
	return 1;
}
