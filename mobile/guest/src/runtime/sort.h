// qsort as Visual C++'s library does it, step for step, so that what compares equal comes out in the same order as on
// the PC. That order shows: racers that are level keep or change places by it, and a racer's place decides which items
// it is given. test/sort_test.py holds it against the library of Windows itself.
//
// Up to eight items: the largest of what is left goes to the back, each time. More: the middle one of the first, the
// middle and the last is taken, the smaller ones are put before it and the larger ones after it, and the two parts are
// sorted the same way, the smaller part first.
#pragma once
#include <stddef.h>

namespace runtime
{
	typedef int (*CompareItems)(const void*, const void*);

	inline void SwapItems(char* a, char* b, size_t size)
	{
		if (a == b)
		{
			return;
		}
		for (size_t i = 0; i < size; ++i)
		{
			const char kept = a[i];
			a[i] = b[i];
			b[i] = kept;
		}
	}

	inline void SortFew(char* first, char* last, size_t size, CompareItems compare)
	{
		while (last > first)
		{
			char* largest = first; // (of equal ones the first)
			for (char* item = first + size; item <= last; item += size)
			{
				if (compare(item, largest) > 0)
				{
					largest = item;
				}
			}
			SwapItems(largest, last, size);
			last -= size;
		}
	}

	// Puts what is smaller than the middle item before it and what is larger after it. Gives the last item of the part
	// before the items equal to the middle one, and the first of the part after them.
	inline void Divide(
		char* first, char* last, size_t size, CompareItems compare, char*& endOfSmaller, char*& startOfLarger)
	{
		char* middle = first + ((last - first) / size + 1) / 2 * size;
		if (compare(first, middle) > 0)
		{
			SwapItems(first, middle, size);
		}
		if (compare(first, last) > 0)
		{
			SwapItems(first, last, size);
		}
		if (compare(middle, last) > 0)
		{
			SwapItems(middle, last, size);
		}
		char* low = first;
		char* high = last;
		for (;;)
		{
			if (middle > low)
			{
				do
				{
					low += size;
				} while (low < middle && compare(low, middle) <= 0);
			}
			if (middle <= low)
			{
				do
				{
					low += size;
				} while (low <= last && compare(low, middle) <= 0);
			}
			do
			{
				high -= size;
			} while (high > middle && compare(high, middle) > 0);
			if (high < low)
			{
				break;
			}
			SwapItems(low, high, size);
			if (middle == high)
			{
				middle = low; // (the middle item itself was moved)
			}
		}
		// the items equal to the middle one, right before the larger ones, belong to neither part
		high += size;
		if (middle < high)
		{
			do
			{
				high -= size;
			} while (high > middle && compare(high, middle) == 0);
		}
		if (middle >= high)
		{
			do
			{
				high -= size;
			} while (high > first && compare(high, middle) == 0);
		}
		endOfSmaller = high;
		startOfLarger = low;
	}

	inline void Sort(void* base, size_t count, size_t size, CompareItems compare)
	{
		const size_t kFew = 8;
		const int kMostWaiting =
			8 * sizeof(void*) - 2; // (a part that waits is at least as large as the one sorted first)
		char* firstWaiting[kMostWaiting];
		char* lastWaiting[kMostWaiting];
		int waiting = 0;
		if (count < 2)
		{
			return;
		}
		char* first = (char*)base;
		char* last = first + size * (count - 1);
		for (;;)
		{
			const size_t items = (last - first) / size + 1;
			bool goesOn = false;
			if (items <= kFew)
			{
				SortFew(first, last, size, compare);
			}
			else
			{
				char* endOfSmaller;
				char* startOfLarger;
				Divide(first, last, size, compare, endOfSmaller, startOfLarger);
				if (endOfSmaller - first >= last - startOfLarger)
				{
					if (first < endOfSmaller)
					{
						firstWaiting[waiting] = first;
						lastWaiting[waiting++] = endOfSmaller;
					}
					if (startOfLarger < last)
					{
						first = startOfLarger;
						goesOn = true;
					}
				}
				else
				{
					if (startOfLarger < last)
					{
						firstWaiting[waiting] = startOfLarger;
						lastWaiting[waiting++] = last;
					}
					if (first < endOfSmaller)
					{
						last = endOfSmaller;
						goesOn = true;
					}
				}
			}
			if (goesOn)
			{
				continue;
			}
			if (waiting == 0)
			{
				return;
			}
			--waiting;
			first = firstWaiting[waiting];
			last = lastWaiting[waiting];
		}
	}
} // namespace runtime
