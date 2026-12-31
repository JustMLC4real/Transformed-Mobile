// Reading and writing the game's files: always checked, so a damaged one ends in an error and never in a crash.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace art
{
	using Bytes = std::vector<uint8_t>;
	using Id = uint32_t; // a name as the game's files have it: the hash of its text

	[[noreturn]] void Fail(const std::string& why);

	// The place of so many bytes in the data, when they are all there.
	const uint8_t* At(const Bytes& data, size_t offset, size_t size);

	template <class T>
	T Read(const Bytes& data, size_t offset)
	{
		T value;
		memcpy(&value, At(data, offset, sizeof(T)), sizeof(T));
		return value;
	}

	uint32_t ReadU32(const Bytes& data, size_t offset);
	double ReadFloat(const Bytes& data, size_t offset);
	std::string ReadText(const Bytes& data, size_t offset); // up to its zero
	std::vector<uint32_t> ReadList(const Bytes& data, size_t offset, uint32_t count);

	void WriteU32(Bytes& data, size_t offset, uint32_t value);
	void WriteFloat(Bytes& data, size_t offset, double value);

	void AddU32(Bytes& to, uint32_t value);
	void AddFloat(Bytes& to, double value);
	void AddI16(Bytes& to, int value);
	void Append(Bytes& to, const Bytes& from);
	void Append(Bytes& to, const uint8_t* from, size_t size);
	Bytes ListOf(const std::vector<uint32_t>& values);

	// A whole file, or a part of it.
	Bytes ReadFile(const std::string& path, int64_t offset = 0, int64_t size = -1);
	// Both pieces, one after the other. The file is there only when all of it is.
	void SaveFile(const std::string& path, const Bytes& first, const Bytes& second = {});

	Bytes Inflate(const uint8_t* data, size_t size); // zlib
	Id Hash(const std::string& name);
} // namespace art
