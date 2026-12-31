// The C library's text functions: printf, scanf and what is around them, strtok, rand and qsort (text.h).
#include "text.h"
#include "sort.h"

// Without this the compiler sees what a function does and puts a call to that same function in it.
#define NB __attribute__((no_builtin))

namespace
{
	NB void Narrow(char* to, size_t size, const wchar_t* from)
	{
		size_t i = 0;
		for (; from[i] && i + 1 < size; ++i)
		{
			to[i] = from[i] < 256 ? (char)from[i] : '?';
		}
		to[i] = 0;
	}

	const size_t kNoSize = 0x7fffffff; // for the functions that don't know how much room there is
} // namespace

extern "C"
{
	// ---- printf and its kin

	int vsnprintf(char* to, size_t size, const char* format, va_list arguments)
	{
		return text::Format(to, size, format, arguments, false);
	}

	int vsprintf(char* to, const char* format, va_list arguments)
	{
		return text::Format(to, kNoSize, format, arguments, false);
	}

	int _vscprintf(const char* format, va_list arguments)
	{
		return text::Format(0, 0, format, arguments, false);
	}

	int snprintf(char* to, size_t size, const char* format, ...)
	{
		va_list arguments;
		va_start(arguments, format);
		int length = text::Format(to, size, format, arguments, false);
		va_end(arguments);
		return length;
	}

	int sprintf(char* to, const char* format, ...)
	{
		va_list arguments;
		va_start(arguments, format);
		int length = text::Format(to, kNoSize, format, arguments, false);
		va_end(arguments);
		return length;
	}

	int vfprintf(FILE* file, const char* format, va_list arguments)
	{
		char letters[4096];
		int length = text::Format(letters, sizeof letters, format, arguments, false);
		fwrite(letters, 1, strlen(letters), file);
		return length;
	}

	NB int fprintf(FILE* file, const char* format, ...)
	{
		va_list arguments;
		va_start(arguments, format);
		int length = vfprintf(file, format, arguments);
		va_end(arguments);
		return length;
	}

	NB int printf(const char* format, ...)
	{
		va_list arguments;
		va_start(arguments, format);
		int length = vfprintf(stdout, format, arguments);
		va_end(arguments);
		return length;
	}

	NB int wprintf(const wchar_t* format, ...)
	{
		char narrow[1024];
		Narrow(narrow, sizeof narrow, format);
		char letters[2048];
		va_list arguments;
		va_start(arguments, format);
		int length = text::Format(letters, sizeof letters, narrow, arguments, true);
		va_end(arguments);
		fwrite(letters, 1, strlen(letters), stdout);
		return length;
	}

	NB int swprintf(wchar_t* to, size_t size, const wchar_t* format, ...)
	{
		char narrow[1024];
		Narrow(narrow, sizeof narrow, format);
		char letters[2048];
		va_list arguments;
		va_start(arguments, format);
		int length = text::Format(letters, sizeof letters, narrow, arguments, true);
		va_end(arguments);
		size_t i = 0;
		for (; letters[i] && i + 1 < size; ++i)
		{
			to[i] = (unsigned char)letters[i];
		}
		if (size)
		{
			to[i] = 0;
		}
		return length;
	}

	// ---- reading text

	int sscanf(const char* text, const char* format, ...)
	{
		va_list arguments;
		va_start(arguments, format);
		int count = text::Scan(text, format, arguments);
		va_end(arguments);
		return count;
	}

	NB char* strtok_r(char* s, const char* separators, char** next)
	{
		if (!s)
		{
			s = *next;
		}
		if (!s)
		{
			return 0;
		}
		while (*s && strchr(separators, *s))
		{
			++s;
		}
		if (!*s)
		{
			*next = 0;
			return 0;
		}
		char* const word = s;
		while (*s && !strchr(separators, *s))
		{
			++s;
		}
		if (*s)
		{
			*s = 0;
			*next = s + 1;
		}
		else
		{
			*next = 0;
		}
		return word;
	}

	char* strtok(char* s, const char* separators)
	{
		static thread_local char* save;
		return strtok_r(s, separators, &save);
	}

	// ---- wide text: a letter has 16 bits here, and 32 in Android's own functions

	NB size_t wcslen(const wchar_t* s)
	{
		size_t length = 0;
		while (s[length])
		{
			++length;
		}
		return length;
	}

	NB int _wcsicmp(const wchar_t* a, const wchar_t* b)
	{
		for (;; ++a, ++b)
		{
			int x = *a, y = *b;
			if (x >= 'A' && x <= 'Z')
			{
				x += 32;
			}
			if (y >= 'A' && y <= 'Z')
			{
				y += 32;
			}
			if (x != y)
			{
				return x - y;
			}
			if (!x)
			{
				return 0;
			}
		}
	}

	FILE* _wfopen(const wchar_t* name, const wchar_t* mode)
	{
		char narrowName[520], narrowMode[8];
		Narrow(narrowName, sizeof narrowName, name);
		Narrow(narrowMode, sizeof narrowMode, mode);
		return fopen(narrowName, narrowMode);
	}

	// ---- chance and order

	// Visual C++'s generator (the game divides by 32767). There too every thread has its own, which starts at 1.
	int rand()
	{
		static thread_local unsigned state;
		static thread_local bool seeded;
		if (!seeded)
		{
			seeded = true;
			state = 1;
		}
		state = state * 214013u + 2531011u;
		return state >> 16 & 0x7FFF;
	}

	// As Visual C++'s (sort.h).
	NB void qsort(void* base, size_t count, size_t size, int (*compare)(const void*, const void*))
	{
		runtime::Sort(base, count, size, compare);
	}
}
