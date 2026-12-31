// The native side of the test of the graphics chip (android/java/nl/sasrt/chip/ChipService.java).
#include "app_start.h"
#include "chip/chip_test.h"
#include "run.h"
#include <android/native_window_jni.h>

extern "C" JNIEXPORT void JNICALL Java_nl_sasrt_chip_ChipService_test(
	JNIEnv* env, jclass, jstring folderText, jstring options, jobject surface, jint width, jint height)
{
	Seconds(); // the log counts from here
	const std::string folder = TextOf(env, folderText);
	g_gameFolder = folder;
	g_saveFolder = folder + "/save"; // (DXVK keeps its files beside it)
	LogToFile(folder + "/chip.log");
	const std::string wanted = TextOf(env, options);
	Log("options: %s", wanted.c_str());
	ReadOptions(wanted);
	if (surface)
	{
		g_window = ANativeWindow_fromSurface(env, surface);
		g_windowWidth = width;
		g_windowHeight = height;
	}
	TestChip(folder + "/result.txt");
}
