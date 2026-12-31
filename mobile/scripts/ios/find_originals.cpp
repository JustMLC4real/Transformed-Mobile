// Looks for pieces of the game in what is to be shared: 64 bytes of the one that are anywhere in the other. The same as
// find_originals in check_apk.py does.
//
// find_originals <list of the files to share> <list of the game's files>     a file's path on each line. Gives for each two that
// have pieces in common: how many, the place of the first in the shared file, and both paths, with tabs between them
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace
{
	constexpr size_t kPiece = 64;
	constexpr int kLeastChanges = 24;          // a piece with fewer changes from byte to byte says nothing,
	constexpr size_t kLongestRepeat = 16;      // nor does one that is a few bytes over and over, or numbers that go up evenly,
	constexpr size_t kLeast = 40;              // or a short name with zeroes around it
	constexpr size_t kSmall = 32 << 20;        // of such a file and smaller ones the pieces lie closer together
	constexpr size_t kStepOfSmall = 16, kStep = 64;
	constexpr size_t kBlock = 64 << 20;        // read at a time
	constexpr int kThreads = 4;
	constexpr int kFilterBits = 30;

	struct Shared
	{
		std::string path, data;
	};

	struct Place
	{
		uint64_t sum;
		uint32_t file, at;
	};


	std::vector<Shared> g_shared;
	std::vector<Place> g_places;    // by their sums
	std::vector<uint64_t> g_filter; // a bit for each sum's first bits: most pieces end here
	std::map<std::pair<std::string, uint32_t>, std::set<uint32_t>> g_matches; // the places in the shared file
	std::mutex g_lock; // guards the matches

	std::vector<std::string> ReadLines(const char* path)
	{
		std::vector<std::string> lines;
		std::ifstream file(path);
		for (std::string line; std::getline(file, line);)
		{
			lines.push_back(line);
		}
		return lines;
	}

	// Such as 1, 2, 3 and 4, in 32 bits each.
	bool GoesUpEvenly(const char* piece)
	{
		constexpr size_t kNumber = 4;
		for (size_t i = 0; i + 2 * kNumber < kPiece; ++i)
		{
			const char step = char(piece[i + kNumber] - piece[i]), next = char(piece[i + 2 * kNumber] - piece[i + kNumber]);
			if (step != next)
			{
				return false;
			}
		}
		return true;
	}

	bool SaysSomething(const char* piece)
	{
		int changes = 0;
		for (size_t i = 1; i < kPiece; ++i)
		{
			changes += piece[i] != piece[i - 1];
		}
		if (changes < kLeastChanges)
		{
			return false;
		}
		for (size_t repeat = 1; repeat <= kLongestRepeat; ++repeat)
		{
			if (!memcmp(piece, piece + repeat, kPiece - repeat))
			{
				return false;
			}
		}
		if (GoesUpEvenly(piece))
		{
			return false;
		}
		size_t from = 0, to = kPiece;
		for (; !piece[from]; ++from) {}
		for (; !piece[to - 1]; --to) {}
		return to - from >= kLeast;
	}

	uint64_t SumOf(const char* piece)
	{
		uint64_t parts[kPiece / 8], sum = 0;
		memcpy(parts, piece, kPiece);
		for (const uint64_t part : parts)
		{
			sum = (sum ^ part) * 0x9E3779B97F4A7C15ull;
			sum ^= sum >> 32;
		}
		return sum;
	}

	uint64_t FilterPlace(uint64_t sum) { return sum >> (64 - kFilterBits); }

	void ListPieces()
	{
		g_filter.resize((size_t(1) << kFilterBits) / 64);
		for (uint32_t file = 0; file < g_shared.size(); ++file)
		{
			const std::string& data = g_shared[file].data;
			for (size_t at = 0; at + kPiece <= data.size(); ++at)
			{
				if (SaysSomething(&data[at]))
				{
					const uint64_t sum = SumOf(&data[at]), bit = FilterPlace(sum);
					g_places.push_back({sum, file, uint32_t(at)});
					g_filter[bit / 64] |= uint64_t(1) << bit % 64;
				}
			}
		}
		std::sort(g_places.begin(), g_places.end(), [](const Place& a, const Place& b) { return a.sum < b.sum; });
	}

	void LookFor(const char* piece, const std::string& original)
	{
		const uint64_t sum = SumOf(piece), bit = FilterPlace(sum);
		if (!(g_filter[bit / 64] >> bit % 64 & 1) || !SaysSomething(piece))
		{
			return;
		}
		auto place = std::lower_bound(
			g_places.begin(), g_places.end(), sum, [](const Place& a, uint64_t wanted) { return a.sum < wanted; });
		for (uint32_t last = UINT32_MAX; place != g_places.end() && place->sum == sum; ++place)
		{
			if (place->file == last || memcmp(&g_shared[place->file].data[place->at], piece, kPiece))
			{
				continue;
			}
			last = place->file;
			std::lock_guard<std::mutex> hold(g_lock);
			g_matches[{original, place->file}].insert(place->at);
		}
	}

	bool Compare(const std::string& path)
	{
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		const size_t size = size_t(file.tellg()), step = size <= kSmall ? kStepOfSmall : kStep;
		file.seekg(0);
		std::string block(std::min(size, kBlock), '\0');
		size_t done = 0;
		while (done < size && file.read(block.data(), std::streamsize(std::min(size - done, kBlock))))
		{
			const size_t count = size_t(file.gcount());
			for (size_t at = 0; at + kPiece <= count; at += step)
			{
				LookFor(&block[at], path);
			}
			done += count;
		}
		return done == size;
	}
} // namespace

int main(int count, char** words)
{
	if (count != 3)
	{
		return 2;
	}
	for (const std::string& path : ReadLines(words[1]))
	{
		std::ifstream file(path, std::ios::binary);
		g_shared.push_back({path, {std::istreambuf_iterator<char>(file), {}}});
	}
	ListPieces();
	const std::vector<std::string> originals = ReadLines(words[2]);
	std::atomic<size_t> next = 0;
	std::atomic<bool> isWhole = !originals.empty() && !g_places.empty();
	std::vector<std::thread> threads;
	for (int i = 0; i < kThreads; ++i)
	{
		threads.emplace_back(
			[&]
			{
				for (size_t number; (number = next++) < originals.size();)
				{
					if (!Compare(originals[number]))
					{
						isWhole = false;
						fprintf(stderr, "not read: %s\n", originals[number].c_str());
					}
				}
			});
	}
	for (std::thread& thread : threads)
	{
		thread.join();
	}
	for (const auto& [files, places] : g_matches)
	{
		printf("%zu\t%zu\t%s\t%s\n", places.size(), size_t(*places.begin()), g_shared[files.second].path.c_str(), files.first.c_str());
	}
	return isWhole ? 0 : 1;
}
