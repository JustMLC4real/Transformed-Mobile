#pragma once
#include "SlFile/Common/SlFileEventHandler.h"

class SlAsyncFileJob;

class NetworkLogFileEvent : public SlFileEventHandler
{
public:
	virtual void OnEvent(SlAsyncFileJob*) override; // 0x007F8F10
};

void RaceNetDebugPrintf(const char* format, ...);  // 0x006CA8D0
// For what is told with every packet, some 150 times a second.
#ifdef SASRT_MOBILE  // (there all of it goes to the app's log, which would grow by a megabyte a minute)
#define RaceNetDebugPrintfOfPacket(...) ((void)0)
#else
#define RaceNetDebugPrintfOfPacket RaceNetDebugPrintf
#endif
void NetworkLog_Write(const char* text);  // 0x007F8E20
