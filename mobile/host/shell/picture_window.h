// The window of a test run without the app: nobody sees it, but with SASRT_SHOTS its pictures are saved.
#pragma once
#include <atomic>

extern std::atomic<int> g_framesShown;

void MakeWindow(); // as large as g_windowWidth and g_windowHeight say
