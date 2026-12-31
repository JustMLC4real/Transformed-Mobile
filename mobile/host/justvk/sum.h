// A number that stands for some bytes (FNV-1a): other bytes give another one.
#pragma once
#include "driver.h"
#include <cstddef>

namespace justvk
{
	inline u64 SumOf(const void* data, size_t size, u64 sum = 14695981039346656037ull)
	{
		const u8* const bytes = static_cast<const u8*>(data);
		for (size_t i = 0; i < size; ++i)
		{
			sum = (sum ^ bytes[i]) * 1099511628211ull;
		}
		return sum;
	}
} // namespace justvk
