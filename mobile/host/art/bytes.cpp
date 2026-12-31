#include "bytes.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <zlib.h>

namespace art
{
	namespace
	{
		const int64_t kLargestFile = 1 << 28;

		template <class T>
		void AddValue(Bytes& to, T value)
		{
			const uint8_t* const bytes = reinterpret_cast<const uint8_t*>(&value);
			to.insert(to.end(), bytes, bytes + sizeof(T));
		}

		std::string FileName(const std::string& path)
		{
			return path.substr(path.rfind('/') + 1);
		}
	} // namespace

	void Fail(const std::string& why)
	{
		throw std::runtime_error(why);
	}

	const uint8_t* At(const Bytes& data, size_t offset, size_t size)
	{
		if (offset > data.size() || size > data.size() - offset)
		{
			Fail("a file of the game is cut off");
		}
		return data.data() + offset;
	}

	uint32_t ReadU32(const Bytes& data, size_t offset)
	{
		return Read<uint32_t>(data, offset);
	}

	double ReadFloat(const Bytes& data, size_t offset)
	{
		return Read<float>(data, offset);
	}

	std::string ReadText(const Bytes& data, size_t offset)
	{
		At(data, offset, 1);
		const auto start = data.begin() + offset;
		return std::string(start, std::find(start, data.end(), 0));
	}

	std::vector<uint32_t> ReadList(const Bytes& data, size_t offset, uint32_t count)
	{
		std::vector<uint32_t> result;
		for (uint32_t i = 0; i < count; ++i)
		{
			result.push_back(ReadU32(data, offset + 4ull * i));
		}
		return result;
	}

	void WriteU32(Bytes& data, size_t offset, uint32_t value)
	{
		At(data, offset, 4);
		memcpy(&data[offset], &value, 4);
	}

	void WriteFloat(Bytes& data, size_t offset, double value)
	{
		const float single = float(value);
		At(data, offset, 4);
		memcpy(&data[offset], &single, 4);
	}

	void AddU32(Bytes& to, uint32_t value)
	{
		AddValue(to, value);
	}

	void AddFloat(Bytes& to, double value)
	{
		AddValue(to, float(value));
	}

	void AddI16(Bytes& to, int value)
	{
		AddValue(to, int16_t(value));
	}

	void Append(Bytes& to, const Bytes& from)
	{
		to.insert(to.end(), from.begin(), from.end());
	}

	void Append(Bytes& to, const uint8_t* from, size_t size)
	{
		to.insert(to.end(), from, from + size);
	}

	Bytes ListOf(const std::vector<uint32_t>& values)
	{
		Bytes result;
		for (uint32_t value : values)
		{
			AddU32(result, value);
		}
		return result;
	}

	Bytes ReadFile(const std::string& path, int64_t offset, int64_t size)
	{
		FILE* const file = fopen(path.c_str(), "rb");
		if (!file)
		{
			Fail("cannot open " + FileName(path));
		}
		if (size < 0)
		{
			fseeko(file, 0, SEEK_END);
			size = ftello(file) - offset;
		}
		if (size < 0 || size > kLargestFile)
		{
			fclose(file);
			Fail("not a good size: " + FileName(path));
		}
		Bytes result(size);
		fseeko(file, offset, SEEK_SET);
		const size_t got = fread(result.data(), 1, size, file);
		fclose(file);
		if (int64_t(got) != size)
		{
			Fail("cut off: " + FileName(path));
		}
		return result;
	}

	void SaveFile(const std::string& path, const Bytes& first, const Bytes& second)
	{
		const std::string unfinished = path + ".part";
		FILE* const file = fopen(unfinished.c_str(), "wb");
		if (!file)
		{
			Fail("cannot write " + FileName(path));
		}
		bool good = fwrite(first.data(), 1, first.size(), file) == first.size();
		good = good && fwrite(second.data(), 1, second.size(), file) == second.size();
		good = !fclose(file) && good;
		if (!good || rename(unfinished.c_str(), path.c_str()))
		{
			remove(unfinished.c_str());
			Fail("cannot write " + FileName(path));
		}
	}

	Bytes Inflate(const uint8_t* data, size_t size)
	{
		const size_t kStep = 1 << 20;
		z_stream stream = {};
		if (inflateInit(&stream) != Z_OK)
		{
			Fail("no memory");
		}
		stream.next_in = const_cast<Bytef*>(data);
		stream.avail_in = uInt(size);
		Bytes result;
		int state = Z_OK;
		while (state == Z_OK && result.size() <= size_t(kLargestFile))
		{
			const size_t done = result.size();
			result.resize(done + kStep);
			stream.next_out = &result[done];
			stream.avail_out = uInt(kStep);
			state = inflate(&stream, Z_NO_FLUSH);
			result.resize(result.size() - stream.avail_out);
			if (!stream.avail_in && stream.avail_out)
			{
				break; // nothing more to read
			}
		}
		inflateEnd(&stream);
		if (state != Z_STREAM_END)
		{
			Fail("a packed file of the game is damaged");
		}
		return result;
	}

	// Bob Jenkins' hash of 1996, with a start of the game's own.
	Id Hash(const std::string& name)
	{
		uint32_t a = 0x9E3779B9, b = 0x9E3779B9, c = 0x04C11DB7;
		const auto round = [&](int right, int left, int rightAgain)
		{
			a = (a - b - c) ^ (c >> right);
			b = (b - c - a) ^ (a << left);
			c = (c - a - b) ^ (b >> rightAgain);
		};
		const auto mix = [&]
		{
			round(13, 8, 13);
			round(12, 16, 5);
			round(3, 10, 15);
		};
		const auto letters = [&](size_t from, size_t most)
		{
			uint32_t value = 0;
			for (size_t i = 0; i < most && from + i < name.size(); ++i)
			{
				value |= uint32_t(uint8_t(name[from + i])) << (8 * i);
			}
			return value;
		};
		size_t at = 0;
		for (; name.size() - at >= 12; at += 12)
		{
			a += letters(at, 4);
			b += letters(at + 4, 4);
			c += letters(at + 8, 4);
			mix();
		}
		a += letters(at, 4);
		b += letters(at + 4, 4);
		c += uint32_t(name.size()) + (letters(at + 8, 3) << 8);
		mix();
		return c;
	}
} // namespace art
