// Checks the game's qsort (guest/src/runtime/sort.h) against Visual C++'s. sort_test.py gives the lists, each with the
// order that the library of Windows itself makes of it.
//
// Input, a line for each list: the keys, then a bar, then for each place of the sorted list which item came there.
#include "../guest/src/runtime/sort.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
	struct Item
	{
		int key;
		int number; // its place before the sort
	};

	int CompareKeys(const void* a, const void* b)
	{
		return static_cast<const Item*>(a)->key - static_cast<const Item*>(b)->key;
	}

	std::vector<int> ReadNumbers(char* text)
	{
		std::vector<int> numbers;
		for (char* word = strtok(text, " \n"); word != nullptr; word = strtok(nullptr, " \n"))
		{
			numbers.push_back(atoi(word));
		}
		return numbers;
	}

	bool IsSortedAsOnWindows(char* line)
	{
		char* const bar = strchr(line, '|');
		if (bar == nullptr)
		{
			return false;
		}
		*bar = 0;
		const std::vector<int> keys = ReadNumbers(line);
		const std::vector<int> wanted = ReadNumbers(bar + 1);
		std::vector<Item> items;
		for (size_t i = 0; i < keys.size(); ++i)
		{
			items.push_back({keys[i], static_cast<int>(i)});
		}
		runtime::Sort(items.data(), items.size(), sizeof(Item), CompareKeys);
		if (wanted.size() != items.size())
		{
			return false;
		}
		for (size_t i = 0; i < items.size(); ++i)
		{
			if (items[i].number != wanted[i])
			{
				return false;
			}
		}
		return true;
	}
} // namespace

int main()
{
	static char line[1 << 16];
	int lists = 0, wrong = 0;
	while (fgets(line, sizeof(line), stdin) != nullptr)
	{
		++lists;
		wrong += IsSortedAsOnWindows(line) ? 0 : 1;
	}
	printf("%d lists, %d sorted otherwise than on Windows\n", lists, wrong);
	return wrong != 0 || lists == 0;
}
