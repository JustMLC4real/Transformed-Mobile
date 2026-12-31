// What android/java/nl/sasrt/files/Art.java calls.
#include "art/art.h"
#include "art/packs.h"
#include "program_keys.h"
#include <exception>
#include <jni.h>
#include <unistd.h>

namespace
{
	std::string TextOf(JNIEnv* env, jstring text)
	{
		const char* const characters = env->GetStringUTFChars(text, nullptr);
		const std::string result = characters;
		env->ReleaseStringUTFChars(text, characters);
		return result;
	}

	art::Bytes BytesOf(JNIEnv* env, jbyteArray array)
	{
		art::Bytes result(env->GetArrayLength(array));
		env->GetByteArrayRegion(array, 0, jsize(result.size()), reinterpret_cast<jbyte*>(result.data()));
		return result;
	}

	jlongArray ArrayOf(JNIEnv* env, const std::vector<int64_t>& values)
	{
		const jlongArray result = env->NewLongArray(jsize(values.size()));
		env->SetLongArrayRegion(result, 0, jsize(values.size()), reinterpret_cast<const jlong*>(values.data()));
		return result;
	}

	// Null, or what went wrong.
	template <class Work>
	jstring Try(JNIEnv* env, Work work)
	{
		try
		{
			work();
			return nullptr;
		}
		catch (const std::exception& error)
		{
			return env->NewStringUTF(error.what());
		}
	}
} // namespace

extern "C"
{
	JNIEXPORT jstring JNICALL Java_nl_sasrt_files_Art_menu(JNIEnv* env, jclass, jstring data, jstring out)
	{
		return Try(env, [&] { art::MakeStartScreen(TextOf(env, data), TextOf(env, out)); });
	}

	JNIEXPORT jstring JNICALL Java_nl_sasrt_files_Art_touch(JNIEnv* env, jclass, jstring data, jstring ios, jstring out)
	{
		return Try(env, [&] { art::MakeTouchScreens(TextOf(env, data), TextOf(env, ios), TextOf(env, out)); });
	}

	JNIEXPORT jstring JNICALL Java_nl_sasrt_files_Art_testButtons(JNIEnv* env, jclass, jstring ios, jstring out)
	{
		return Try(env, [&] { art::MakeTestButtons(TextOf(env, ios), TextOf(env, out)); });
	}

	JNIEXPORT jstring JNICALL Java_nl_sasrt_files_Art_iosButtons(JNIEnv* env, jclass, jstring ios, jstring out)
	{
		return Try(env, [&] { art::MakeIosButtonPictures(TextOf(env, ios), TextOf(env, out)); });
	}

	JNIEXPORT jstring JNICALL Java_nl_sasrt_files_Art_windowsButtons(JNIEnv* env, jclass, jstring data, jstring out)
	{
		return Try(env, [&] { art::MakeWindowsButtonPictures(TextOf(env, data), TextOf(env, out)); });
	}

	JNIEXPORT jlongArray JNICALL Java_nl_sasrt_files_Art_keyPlaces(JNIEnv* env, jclass)
	{
		return ArrayOf(env, {kPackKey.start, kPackKey.size, kPackKey.sum, kDatabaseKey.start, kDatabaseKey.size, kDatabaseKey.sum});
	}

	JNIEXPORT jlongArray JNICALL Java_nl_sasrt_files_Art_sizes(JNIEnv* env, jclass, jbyteArray toc, jbyteArray key)
	{
		try
		{
			return ArrayOf(env, art::PartSizes(art::ReadableList(BytesOf(env, toc), BytesOf(env, key))));
		}
		catch (const std::exception&)
		{
			return nullptr;
		}
	}

	JNIEXPORT jlongArray JNICALL Java_nl_sasrt_files_Art_find(
		JNIEnv* env, jclass, jbyteArray toc, jbyteArray key, jstring name)
	{
		try
		{
			art::PackedFile file;
			const art::Bytes list = art::ReadableList(BytesOf(env, toc), BytesOf(env, key));
			const bool isThere = art::FindInPack(list, TextOf(env, name), file);
			return isThere ? ArrayOf(env, {file.part, file.offset, file.size}) : nullptr;
		}
		catch (const std::exception&)
		{
			return nullptr;
		}
	}

	JNIEXPORT void JNICALL Java_nl_sasrt_files_Art_unpack64(
		JNIEnv*, jclass, jint from, jlong offset, jlong size, jint to)
	{
		try
		{
			art::UnpackDeflate64(from, offset, size, to);
		}
		catch (const std::exception&) // the reader of the other end notices it
		{
		}
		close(from);
		close(to);
	}
}
