// Reading what the player chose, from any place in a file or from front to back. What goes wrong comes as a std::runtime_error, in
// words for the player.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace files
{
	[[noreturn]] void Fail(const std::string& why); // (by the English text: menu/words.h)
	[[noreturn]] void FailDamaged();

	class Stream
	{
	public:
		virtual ~Stream() = default;
		virtual size_t Read(void* to, size_t size) = 0; // how much came; 0 at the end

		void ReadAll(void* to, size_t size); // fails when there is less
		void Skip(int64_t size);
	};

	// A file, as long as somebody reads it.
	class OpenFile
	{
	public:
		explicit OpenFile(const std::string& path);
		~OpenFile();
		OpenFile(const OpenFile&) = delete;

		const int number;
		int64_t Size() const;
	};

	// A piece of a file: all of it, or something in it that isn't packed.
	struct Zone
	{
		std::shared_ptr<const OpenFile> file;
		int64_t start, size;

		static Zone Of(const std::string& path);
		Zone Part(int64_t from, int64_t length) const;
		std::string Read(int64_t from, size_t length) const;
		std::unique_ptr<Stream> Open() const;
	};
} // namespace files
