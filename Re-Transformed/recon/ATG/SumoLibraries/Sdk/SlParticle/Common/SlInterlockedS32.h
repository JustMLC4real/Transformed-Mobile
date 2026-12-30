#pragma once
// SlInterlockedS32 (name and constructor from the original): a 32-bit counter changed only through the kernel32
// interlocked calls. Its constructor zeroes it with InterlockedExchange, so every static one has a dynamic initializer
// of its own, and no destructor. Guessed: the member function names.
#include "SlRender/Common/SlInterlocked.h"

class SlInterlockedS32
{
public:
	SlInterlockedS32()
	{
		InterlockedExchange(&m_value, 0);
	}

	// the value, read with a full barrier
	int Get()
	{
		return InterlockedExchangeAdd(&m_value, 0);
	}

	// stores the value and returns the old one
	int Set(int value)
	{
		return InterlockedExchange(&m_value, value);
	}

	int Increment()
	{
		return InterlockedIncrement(&m_value);
	}

	int Decrement()
	{
		return InterlockedDecrement(&m_value);
	}

	// stores exchange when the value is comparand; returns the value before
	int CompareExchange(int exchange, int comparand)
	{
		return InterlockedCompareExchange(&m_value, exchange, comparand);
	}

	int volatile m_value; // +0x0
};
