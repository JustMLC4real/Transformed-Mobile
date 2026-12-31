// The other ways to cut holes (android/dxvk/vk_holes.cpp) for a whole list of programs: holes_test.py.
#include "../../android/dxvk/vk_holes.cpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace dxvk::vkcompat
{
	Missing g_missing;
}

// usage: holes_test <file with programs> <file for what they become>    each program after its number of words
int main(int, char** argv)
{
	using namespace dxvk::vkcompat;
	std::ifstream in(argv[1], std::ios::binary);
	std::ofstream out(argv[2], std::ios::binary);
	uint32_t words;
	while (in.read(reinterpret_cast<char*>(&words), sizeof words))
	{
		std::vector<uint32_t> code(words);
		in.read(reinterpret_cast<char*>(code.data()), words * sizeof(uint32_t));
		for (int ways = 1; ways <= 3; ++ways)
		{
			g_missing.endsAtHoles = ways & 1;
			g_missing.depthOfHoles = ways & 2;
			const std::vector<uint32_t> made = CutAnotherWay(code.data(), code.size());
			const uint32_t count = uint32_t(made.size());
			out.write(reinterpret_cast<const char*>(&count), sizeof count);
			out.write(reinterpret_cast<const char*>(made.data()), count * sizeof(uint32_t));
		}
	}
}
