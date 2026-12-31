// Reads what the player's files may be packed in besides a zip: .rar, .7z, .tar with or without .gz or .xz, and the
// rarer kinds of .zip (android/java/nl/sasrt/files/Archive.java). The work is done by the reading parts of libarchive and
// liblzma (host/libraries); it goes through a file from front to back.
#include <jni.h>
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <string>
#include <unistd.h>

namespace
{
	struct Reader
	{
		archive* packed;
		int file;
		archive_entry* entry = nullptr; // the one it is at
	};

	// Java keeps the reader's address as a long.
	Reader* Of(jlong handle)
	{
		return reinterpret_cast<Reader*>(handle);
	}

	void Free(Reader* reader)
	{
		archive_read_free(reader->packed);
		close(reader->file);
		delete reader;
	}

	void AllowKinds(archive* packed)
	{
		archive_read_support_filter_gzip(packed);
		archive_read_support_filter_xz(packed);
		archive_read_support_filter_lzma(packed);
		archive_read_support_format_7zip(packed);
		archive_read_support_format_rar(packed);
		archive_read_support_format_rar5(packed);
		archive_read_support_format_tar(packed);
		archive_read_support_format_zip(packed);
	}
} // namespace

#define ARCHIVE(type, name) extern "C" JNIEXPORT type JNICALL Java_nl_sasrt_files_Archive_##name

// The file is the reader's from here on; 0 when it cannot be read.
ARCHIVE(jlong, open)(JNIEnv*, jclass, jint file)
{
	Reader* const reader = new Reader{archive_read_new(), file};
	lseek64(file, 0, SEEK_SET);
	AllowKinds(reader->packed);
	const size_t kReadAtOnce = 1 << 20;
	if (archive_read_open_fd(reader->packed, file, kReadAtOnce) == ARCHIVE_OK)
	{
		return reinterpret_cast<jlong>(reader);
	}
	Free(reader);
	return 0;
}

// 1 for the next file, 0 after the last, -1 when it is damaged, -2 when it has a password.
ARCHIVE(jint, next)(JNIEnv*, jclass, jlong handle)
{
	const jint kFound = 1, kEnd = 0, kDamaged = -1, kHasPassword = -2;
	Reader* const reader = Of(handle);
	const int result = archive_read_next_header(reader->packed, &reader->entry);
	if (result == ARCHIVE_EOF)
	{
		return kEnd;
	}
	if (result < ARCHIVE_WARN)
	{
		return archive_read_has_encrypted_entries(reader->packed) > 0 ? kHasPassword : kDamaged;
	}
	return archive_entry_is_encrypted(reader->entry) ? kHasPassword : kFound;
}

// In UTF-8 when the name can be turned into it, and otherwise as it is there.
ARCHIVE(jbyteArray, name)(JNIEnv* env, jclass, jlong handle)
{
	archive_entry* const entry = Of(handle)->entry;
	const char* letters = archive_entry_pathname_utf8(entry);
	if (!letters)
	{
		letters = archive_entry_pathname(entry);
	}
	const std::string name = letters ? letters : "";
	const jbyteArray result = env->NewByteArray(jsize(name.size()));
	env->SetByteArrayRegion(result, 0, jsize(name.size()), reinterpret_cast<const jbyte*>(name.data()));
	return result;
}

// Its size, or -1 for a folder and the like.
ARCHIVE(jlong, size)(JNIEnv*, jclass, jlong handle)
{
	archive_entry* const entry = Of(handle)->entry;
	return archive_entry_filetype(entry) == AE_IFREG ? archive_entry_size(entry) : -1;
}

// How much came, 0 at its end, -1 when it is damaged.
ARCHIVE(jint, read)(JNIEnv* env, jclass, jlong handle, jbyteArray to, jint offset, jint size)
{
	static thread_local jbyte buffer[1 << 16];
	const la_ssize_t came = archive_read_data(Of(handle)->packed, buffer, std::min(size_t(size), sizeof buffer));
	if (came > 0)
	{
		env->SetByteArrayRegion(to, offset, jsize(came), buffer);
	}
	return came < 0 ? -1 : jint(came);
}

ARCHIVE(void, close)(JNIEnv*, jclass, jlong handle)
{
	if (handle)
	{
		Free(Of(handle));
	}
}
