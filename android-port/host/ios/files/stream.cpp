#include "files/stream.h"
#include "menu/words.h"
#include <algorithm>
#include <fcntl.h>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace files
{
	namespace
	{
		class ZoneStream : public Stream
		{
		public:
			explicit ZoneStream(const Zone& zone) : m_zone(zone) {}

			size_t Read(void* to, size_t size) override
			{
				const size_t wanted = size_t(std::min(int64_t(size), m_zone.size - m_at));
				const ssize_t came = wanted ? pread(m_zone.file->number, to, wanted, m_zone.start + m_at) : 0;
				if (came < 0 || (wanted && !came))
				{
					FailDamaged();
				}
				m_at += came;
				return size_t(came);
			}

		private:
			const Zone m_zone;
			int64_t m_at = 0;
		};
	} // namespace

	void Fail(const std::string& why)
	{
		throw std::runtime_error(menu::Say(why));
	}

	void FailDamaged()
	{
		Fail("the file is damaged");
	}

	void Stream::ReadAll(void* to, size_t size)
	{
		for (size_t done = 0; done < size;)
		{
			const size_t came = Read(static_cast<char*>(to) + done, size - done);
			if (!came)
			{
				FailDamaged();
			}
			done += came;
		}
	}

	void Stream::Skip(int64_t size)
	{
		std::vector<char> block(size_t(std::clamp<int64_t>(size, 0, 1 << 18)));
		while (size > 0)
		{
			const size_t count = size_t(std::min(int64_t(block.size()), size));
			ReadAll(block.data(), count);
			size -= int64_t(count);
		}
	}

	OpenFile::OpenFile(const std::string& path) : number(open(path.c_str(), O_RDONLY | O_CLOEXEC))
	{
		if (number < 0)
		{
			throw std::runtime_error(path.substr(path.rfind('/') + 1));
		}
	}

	OpenFile::~OpenFile()
	{
		close(number);
	}

	int64_t OpenFile::Size() const
	{
		struct stat about = {};
		fstat(number, &about);
		return about.st_size;
	}

	Zone Zone::Of(const std::string& path)
	{
		const auto file = std::make_shared<const OpenFile>(path);
		return {file, 0, file->Size()};
	}

	Zone Zone::Part(int64_t from, int64_t length) const
	{
		if (from < 0 || length < 0 || from > size - length)
		{
			FailDamaged();
		}
		return {file, start + from, length};
	}

	std::string Zone::Read(int64_t from, size_t length) const
	{
		std::string data(length, '\0');
		Part(from, int64_t(length)).Open()->ReadAll(data.data(), length);
		return data;
	}

	std::unique_ptr<Stream> Zone::Open() const
	{
		return std::make_unique<ZoneStream>(*this);
	}
} // namespace files
