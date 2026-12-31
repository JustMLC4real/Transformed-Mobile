// A test run on iOS has no window yet: the game runs without a picture.
#include "picture_window.h"
#include "run.h"

void MakeWindow()
{
	Log("no window: nothing is shown");
}

void* HostVulkan()
{
	return nullptr;
}
