// What the Android app calls for its start screen's sound (android/java/nl/sasrt/sound/Sound.java).
#include "menu_sound.h"
#include <jni.h>

namespace
{
	std::string TextOf(JNIEnv* env, jstring text)
	{
		const char* const characters = env->GetStringUTFChars(text, nullptr);
		const std::string result = characters;
		env->ReleaseStringUTFChars(text, characters);
		return result;
	}
} // namespace

extern "C" JNIEXPORT void JNICALL Java_nl_sasrt_sound_Sound_start(
	JNIEnv* env, jclass, jstring gameFolder, jstring optionsFolder)
{
	StartMenuSound(TextOf(env, gameFolder), TextOf(env, optionsFolder));
}

extern "C" JNIEXPORT void JNICALL Java_nl_sasrt_sound_Sound_stop(JNIEnv*, jclass)
{
	StopMenuSound();
}

extern "C" JNIEXPORT void JNICALL Java_nl_sasrt_sound_Sound_music(JNIEnv* env, jclass, jstring name)
{
	TurnMenuMusic(TextOf(env, name));
}

extern "C" JNIEXPORT void JNICALL Java_nl_sasrt_sound_Sound_play(JNIEnv* env, jclass, jstring event)
{
	MakeMenuSound(TextOf(env, event));
}
