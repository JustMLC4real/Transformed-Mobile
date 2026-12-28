// The native side of the app's game screen (app/java/nl/sasrt/game/GameActivity.java): the window, the app coming and
// going, fingers, keys and pads. The Java_ functions at the end are called on the app's main thread; the game runs on
// its own.
#include "device_test.h"
#include "frame_cost.h"
#include "player_driver.h"
#include "run.h"
#include "tilt.h"
#include <android/native_window_jni.h>
#include <atomic>
#include <condition_variable>
#include <fcntl.h>
#include <mutex>
#include <pthread.h>
#include <sstream>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	const double kLongAgo = -10; // in seconds since the start

	std::mutex g_lock; // guards the next two and the window
	std::condition_variable g_changed;
	bool g_isInFront = true;
	bool g_isPaused = false; // the device's test, by the player

	double g_cameBackAt = kLongAgo;
	std::atomic<double> g_backKeyAt{kLongAgo};
	std::atomic<int> g_frames;

	bool CanShow()
	{
		return g_isInFront && g_window;
	}

	// ---- what the game asks (guest/src and its own source)

	// Whether the app came back just now; told once. The game then does what it does when Steam's overlay opens: a race
	// is paused.
	int h_CameBack()
	{
		const double at = g_cameBackAt;
		g_cameBackAt = kLongAgo;
		return Seconds() - at < 2;
	}

	// Android's back key or gesture; also told once.
	int h_BackKey()
	{
		return Seconds() - g_backKeyAt.exchange(kLongAgo) < 1;
	}

	const Export app[] = {
		{"_h_CameBack", (void*)&h_CameBack},
		{"_h_BackKey", (void*)&h_BackKey},
	};
	EXPORTS(app);

	// ---- starting

	// A thread that tells in the log how many frames there are.
	void* ReportFrames(void*)
	{
		const int kSeconds = 5;
		for (int before = 0;;)
		{
			sleep(kSeconds);
			const int frames = g_frames;
			Log("frames: %d (%.1f a second)", frames, (frames - before) / double(kSeconds));
			HostD3DReport(frames - before);
			before = frames;
		}
	}

	std::string TextOf(JNIEnv* env, jstring string)
	{
		const char* const letters = env->GetStringUTFChars(string, nullptr);
		const std::string text = letters;
		env->ReleaseStringUTFChars(string, letters);
		return text;
	}

	void LogToFile(const std::string& path)
	{
		const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0660);
		if (file >= 0)
		{
			g_logFile = file;
			dup2(file, STDOUT_FILENO);
			dup2(file, STDERR_FILENO);
		}
	}

	// The options are words: -something goes to the game, NAME=value is put in the environment.
	std::vector<std::string> ReadOptions(const std::string& options)
	{
		std::vector<std::string> arguments = {"-touch"};
		std::istringstream words(options);
		for (std::string word; words >> word;)
		{
			const size_t equals = word.find('=');
			if (word[0] == '-')
			{
				arguments.push_back(word);
			}
			else if (equals != std::string::npos)
			{
				setenv(word.substr(0, equals).c_str(), word.substr(equals + 1).c_str(), 1);
			}
		}
		return arguments;
	}
} // namespace

// ---- what the graphics and the sound ask

void HostFrameShown()
{
	++g_frames;
	HintFrame();
	TestFrame();
	PlayerDriverFrame();
}

// The game's thread stops here while the app is away or has no window, so nothing is drawn or counted meanwhile.
void HostFrameWait()
{
	std::unique_lock<std::mutex> hold(g_lock);
	g_changed.wait(hold, [] { return !g_isPaused; });
	if (CanShow())
	{
		return;
	}
	Log("away");
	g_changed.wait(hold, CanShow);
	g_cameBackAt = Seconds();
	Log("back");
}

bool HostInFront()
{
	std::lock_guard<std::mutex> hold(g_lock);
	return CanShow();
}

// ---- what the app tells

#define JAVA(type, name) extern "C" JNIEXPORT type JNICALL Java_nl_sasrt_game_GameActivity_##name

JAVA(void, start)(JNIEnv* env, jclass, jstring game, jstring save, jstring logs, jstring image,
	jstring options)
{
	Seconds(); // the log counts from here
	g_gameFolder = TextOf(env, game);
	setenv("SASRT_SAVE", TextOf(env, save).c_str(), 1);
	LogToFile(TextOf(env, logs) + "/run.log");
	const std::string wanted = TextOf(env, options);
	Log("options: %s", wanted.c_str());
	const std::vector<std::string> arguments = ReadOptions(wanted);
	pthread_t thread;
	pthread_create(&thread, nullptr, ReportFrames, nullptr);
	StartGame(TextOf(env, image).c_str(), arguments);
}

JAVA(void, surface)(JNIEnv* env, jclass, jobject surface, jint width, jint height, jfloat /* refresh */)
{
	// (the old window is left as it is: DXVK may still hold a surface on it)
	ANativeWindow* const window = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_window = window;
		if (window)
		{
			g_windowWidth = width;
			g_windowHeight = height;
		}
	}
	g_changed.notify_all();
	Log("window %p, %dx%d", window, width, height);
}

JAVA(void, active)(JNIEnv*, jclass, jboolean isInFront)
{
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_isInFront = isInFront;
	}
	g_changed.notify_all();
}

JAVA(void, turned)(JNIEnv*, jclass, jint quarterTurns)
{
	SetPictureTurns(quarterTurns);
}

JAVA(jboolean, tilting)(JNIEnv*, jclass)
{
	return SteersByTilting();
}

JAVA(jint, frames)(JNIEnv*, jclass)
{
	return g_frames;
}

JAVA(jint, testLevel)(JNIEnv*, jclass)
{
	return TestLevel();
}

JAVA(jfloat, testProgress)(JNIEnv*, jclass)
{
	return jfloat(TestProgress());
}

JAVA(void, pauseTest)(JNIEnv*, jclass, jboolean isPaused)
{
	PauseTest(isPaused);
	{
		std::lock_guard<std::mutex> hold(g_lock);
		g_isPaused = isPaused;
	}
	g_changed.notify_all();
}

JAVA(void, touch)(JNIEnv* env, jclass, jintArray idXYFlags, jint count)
{
	const int kMostFingers = 10;
	int values[kMostFingers * 4];
	if (count > kMostFingers)
	{
		count = kMostFingers;
	}
	env->GetIntArrayRegion(idXYFlags, 0, count * 4, values);
	HostTouch(values, count);
}

JAVA(void, key)(JNIEnv*, jclass, jint scanCode, jboolean isDown)
{
	HostKey(scanCode, isDown);
}

JAVA(void, back)(JNIEnv*, jclass)
{
	g_backKeyAt = Seconds();
}

JAVA(void, pad)(JNIEnv*, jclass, jint number, jint buttons, jfloat leftTrigger, jfloat rightTrigger, jfloat leftX,
	jfloat leftY, jfloat rightX, jfloat rightY)
{
	const float values[6] = {leftTrigger, rightTrigger, leftX, leftY, rightX, rightY};
	HostPad(number, buttons, values);
}

JAVA(void, padButtons)(JNIEnv* env, jclass, jint number, jintArray buttons)
{
	jint values[32] = {};
	env->GetIntArrayRegion(buttons, 0, std::min(env->GetArrayLength(buttons), 32), values);
	HostPadButtons(number, values);
}

JAVA(void, padKind)(JNIEnv*, jclass, jint number, jint maker, jint product, jint motors)
{
	Log("pad %d is a %04x:%04x with %d motors", number, maker, product, motors);
}

JAVA(jint, nextShake)(JNIEnv*, jclass)
{
	return HostNextShake();
}
