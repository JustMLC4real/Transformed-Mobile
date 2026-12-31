// Finds every stretch of a file that is, byte for byte, also in the PC version's program: ready-made shaders, tables and texts
// that Re-Transformed's source repeats. The same as find_holes in take_out.py does.
//
// find_stretches <file> <program>     for each: its place in the file, its place in the program and its length
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
	constexpr size_t kWindow = 32;      // the least that is looked for
	constexpr size_t kLeast = 40;       // shorter ones stay: those are chance
	constexpr int kLeastChanges = 8;    // a window with fewer changes from byte to byte (such as all zeroes) says nothing

	std::string Read(const char* path)
	{
		std::ifstream file(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	}

	uint64_t SumOf(const char* window)
	{
		uint64_t parts[kWindow / 8];
		memcpy(parts, window, kWindow);
		uint64_t sum = 0;
		for (const uint64_t part : parts)
		{
			sum = (sum ^ part) * 0x9E3779B97F4A7C15ull;
			sum ^= sum >> 32;
		}
		return sum;
	}

	bool SaysSomething(const char* window)
	{
		int changes = 0;
		for (size_t i = 1; i < kWindow; ++i)
		{
			changes += window[i] != window[i - 1];
		}
		return changes >= kLeastChanges;
	}

	struct Window
	{
		uint64_t sum;
		uint32_t at;

		bool operator<(const Window& other) const { return sum < other.sum || (sum == other.sum && at < other.at); }
	};
} // namespace

int main(int count, char** words)
{
	if (count != 3)
	{
		return 2;
	}
	const std::string file = Read(words[1]), program = Read(words[2]);
	std::vector<Window> windows;
	for (size_t at = 0; at + kWindow <= program.size(); ++at)
	{
		if (SaysSomething(&program[at]))
		{
			windows.push_back({SumOf(&program[at]), uint32_t(at)});
		}
	}
	std::sort(windows.begin(), windows.end());
	size_t end = 0;
	for (size_t at = 0; at + kWindow <= file.size();)
	{
		if (!SaysSomething(&file[at]))
		{
			++at;
			continue;
		}
		const uint64_t sum = SumOf(&file[at]);
		// (of several places the longest)
		size_t best = 0, bestAt = 0, bestIn = 0;
		int looks = 0;
		for (auto found = std::lower_bound(windows.begin(), windows.end(), Window{sum, 0});
			 found != windows.end() && found->sum == sum && looks < 64; ++found, ++looks)
		{
			size_t from = at, in = found->at;
			while (from > end && in && file[from - 1] == program[in - 1])
			{
				--from;
				--in;
			}
			size_t length = 0;
			while (from + length < file.size() && in + length < program.size() && file[from + length] == program[in + length])
			{
				++length;
			}
			if (length > best)
			{
				best = length;
				bestAt = from;
				bestIn = in;
			}
		}
		if (best >= kLeast)
		{
			printf("%zu %zu %zu\n", bestAt, bestIn, best);
			end = bestAt + best;
			at = end;
		}
		else
		{
			++at;
		}
	}
	return 0;
}
