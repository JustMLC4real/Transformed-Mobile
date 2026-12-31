// The work of printf (text.h).
#include "text.h"
#include <algorithm>

extern "C" int h_FormatDouble(char* out, unsigned size, const char* format, double value);

namespace
{
	using text::IsDigit;
	using text::Size;

	const int kMostDigits = 60;
	const int kNumberRoom = kMostDigits + 3; // a sign and 0x with them
	const int kMostWidth = 300;              // for a number with a fraction

	// One % of the format, taken apart.
	struct Field
	{
		bool isLeft = false;       // -
		bool hasPlus = false;      // +
		bool hasSpace = false;     // a space, where a plus would have been
		bool hasPrefix = false;    // #
		bool isZeroFilled = false; // 0
		int width = 0;
		int precision = -1; // below 0: as if it isn't there
		Size size = Size::Plain;
		char letter = 0; // says what it is; 0: the format ended
	};

	char NarrowLetter(char letter)
	{
		return letter;
	}

	char NarrowLetter(wchar_t letter)
	{
		return letter < 256 ? (char)letter : '?';
	}

	unsigned BaseOf(char letter)
	{
		switch (letter)
		{
		case 'x':
		case 'X':
			return 16;
		case 'o':
			return 8;
		default:
			return 10;
		}
	}

	class Formatter
	{
	public:
		Formatter(char* to, size_t room, const char* format, va_list arguments, bool isWideFormat)
			: m_to(to), m_room(room), m_format(format), m_isWideFormat(isWideFormat)
		{
			va_copy(m_arguments, arguments);
		}

		~Formatter() { va_end(m_arguments); }

		int Run()
		{
			while (*m_format)
			{
				if (*m_format != '%')
				{
					Put(*m_format++);
					continue;
				}
				const char* const start = m_format++;
				const Field field = ReadField();
				if (!field.letter)
				{
					break;
				}
				if (!PutField(field)) // not known: as it is written
				{
					PutLetters(start, int(m_format - start));
				}
			}
			if (m_room)
			{
				m_to[m_length < m_room ? m_length : m_room - 1] = 0;
			}
			return int(m_length);
		}

	private:
		// ---- reading the format

		Field ReadField()
		{
			Field field;
			while (ReadFlag(field))
			{
				++m_format;
			}
			field.width = ReadNumber();
			if (field.width < 0) // (given as an argument)
			{
				field.isLeft = true;
				field.width = -field.width;
			}
			if (*m_format == '.')
			{
				++m_format;
				field.precision = ReadNumber();
			}
			field.size = text::ReadSize(m_format);
			field.letter = *m_format;
			if (field.letter)
			{
				++m_format;
			}
			return field;
		}

		bool ReadFlag(Field& field) const
		{
			switch (*m_format)
			{
			case '-':
				return field.isLeft = true;
			case '+':
				return field.hasPlus = true;
			case ' ':
				return field.hasSpace = true;
			case '#':
				return field.hasPrefix = true;
			case '0':
				return field.isZeroFilled = true;
			default:
				return false;
			}
		}

		// A width or a precision; * for one that is an argument.
		int ReadNumber()
		{
			if (*m_format == '*')
			{
				++m_format;
				return va_arg(m_arguments, int);
			}
			int number = 0;
			while (IsDigit(*m_format))
			{
				number = number * 10 + *m_format++ - '0';
			}
			return number;
		}

		// ---- writing

		// Counts on when it is full, so that the whole length comes out.
		void Put(char letter)
		{
			if (m_length + 1 < m_room)
			{
				m_to[m_length] = letter;
			}
			++m_length;
		}

		void Fill(char letter, int count)
		{
			while (count-- > 0)
			{
				Put(letter);
			}
		}

		template <class Letter>
		void PutLetters(const Letter* letters, int length)
		{
			for (int i = 0; i < length; ++i)
			{
				Put(NarrowLetter(letters[i]));
			}
		}

		template <class Letter>
		void PutPadded(const Field& field, const Letter* letters, int length, char pad = ' ')
		{
			if (!field.isLeft)
			{
				Fill(pad, field.width - length);
			}
			PutLetters(letters, length);
			if (field.isLeft)
			{
				Fill(' ', field.width - length);
			}
		}

		// False: there is no such letter.
		bool PutField(const Field& field)
		{
			switch (field.letter)
			{
			case 'd':
			case 'i':
				PutSigned(field);
				return true;
			case 'u':
			case 'x':
			case 'X':
			case 'o':
				PutWhole(field, UnsignedArgument(field.size), 0);
				return true;
			case 'p':
				PutAddress(field);
				return true;
			case 'f':
			case 'F':
			case 'e':
			case 'E':
			case 'g':
			case 'G':
			case 'a':
			case 'A':
				PutFraction(field);
				return true;
			case 'c':
			case 'C':
			{
				const char letter = (char)va_arg(m_arguments, int);
				PutPadded(field, &letter, 1);
				return true;
			}
			case 's':
			case 'S':
				PutText(field);
				return true;
			case 'n':
				*va_arg(m_arguments, int*) = int(m_length);
				return true;
			case '%':
				Put('%');
				return true;
			default:
				return false;
			}
		}

		// ---- whole numbers

		long long SignedArgument(Size size)
		{
			if (size == Size::Bits64)
			{
				return va_arg(m_arguments, long long);
			}
			const int value = va_arg(m_arguments, int);
			return size == Size::Short ? (short)value : size == Size::Byte ? (signed char)value : value;
		}

		unsigned long long UnsignedArgument(Size size)
		{
			if (size == Size::Bits64)
			{
				return va_arg(m_arguments, unsigned long long);
			}
			const unsigned value = va_arg(m_arguments, unsigned);
			return size == Size::Short ? (unsigned short)value : size == Size::Byte ? (unsigned char)value : value;
		}

		void PutSigned(const Field& field)
		{
			const long long value = SignedArgument(field.size);
			const bool isNegative = value < 0;
			const char sign = isNegative ? '-' : field.hasPlus ? '+' : field.hasSpace ? ' ' : 0;
			PutWhole(field, isNegative ? 0 - (unsigned long long)value : value, sign);
		}

		void PutAddress(Field field)
		{
			field.letter = 'X';
			field.hasPrefix = false;
			field.precision = 8;
			PutWhole(field, (unsigned)(uintptr_t)va_arg(m_arguments, void*), 0);
		}

		// sign: 0 for none
		void PutWhole(const Field& field, unsigned long long value, char sign)
		{
			const unsigned base = BaseOf(field.letter);
			const bool hasPrefix = field.hasPrefix && base == 16 && value != 0;

			int leastDigits = field.precision < 0 ? 1 : field.precision;
			if (field.isZeroFilled && !field.isLeft && field.precision < 0)
			{
				leastDigits = std::max(leastDigits, field.width - (sign ? 1 : 0) - (hasPrefix ? 2 : 0));
			}
			leastDigits = std::min(leastDigits, kMostDigits);

			// written from the back
			char buffer[kNumberRoom];
			char* const end = buffer + kNumberRoom;
			char* start = end;
			const char* const digits = field.letter == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
			for (; value; value /= base)
			{
				*--start = digits[value % base];
			}
			while (end - start < leastDigits)
			{
				*--start = '0';
			}
			if (hasPrefix)
			{
				*--start = field.letter;
				*--start = '0';
			}
			if (sign)
			{
				*--start = sign;
			}
			PutPadded(field, start, int(end - start));
		}

		// ---- numbers with a fraction: the host gets a format of its own, made again from the parts

		void PutFraction(const Field& field)
		{
			char format[40];
			char* to = format;
			*to++ = '%';

			const struct
			{
				bool isThere;
				char letter;
			} kFlags[] = {{field.isLeft, '-'}, {field.hasPlus, '+'}, {field.hasSpace, ' '}, {field.hasPrefix, '#'},
				{field.isZeroFilled, '0'}};

			for (const auto& flag : kFlags)
			{
				if (flag.isThere)
				{
					*to++ = flag.letter;
				}
			}
			if (field.width > 0)
			{
				to += snprintf(to, 12, "%d", std::min(field.width, kMostWidth));
			}
			if (field.precision >= 0)
			{
				to += snprintf(to, 12, ".%d", std::min(field.precision, kMostDigits));
			}
			*to++ = field.letter;
			*to = 0;

			char number[kMostWidth + 120];
			const int length = h_FormatDouble(number, sizeof number, format, va_arg(m_arguments, double));
			PutLetters(number, length);
		}

		// ---- text

		// %s is one of the format's own kind and %S one of the other, %ls is always a wide one.
		void PutText(const Field& field)
		{
			const bool isOwnKind = field.letter == 's';
			const bool isWide =
				m_isWideFormat ? isOwnKind || field.size == Size::Long : isOwnKind == (field.size == Size::Long);
			if (isWide)
			{
				PutTextOf(field, va_arg(m_arguments, const wchar_t*), L"(null)");
			}
			else
			{
				PutTextOf(field, va_arg(m_arguments, const char*), "(null)");
			}
		}

		template <class Letter>
		void PutTextOf(const Field& field, const Letter* letters, const Letter* whenNull)
		{
			if (!letters)
			{
				letters = whenNull;
			}
			int length = 0;
			while ((field.precision < 0 || length < field.precision) && letters[length])
			{
				++length;
			}
			PutPadded(field, letters, length, field.isZeroFilled ? '0' : ' ');
		}

		char* m_to;
		size_t m_room;
		size_t m_length = 0;
		const char* m_format;
		va_list m_arguments;
		bool m_isWideFormat;
	};

	bool StartsWith(const char* text, const char* start)
	{
		while (*start && *text == *start)
		{
			++text;
			++start;
		}
		return !*start;
	}
} // namespace

namespace text
{
	Size ReadSize(const char*& format)
	{
		const struct
		{
			const char* letters;
			Size size;
		} kSizes[] = {
			{"I64", Size::Bits64},
			{"I32", Size::Plain},
			{"ll", Size::Bits64},
			{"l", Size::Long},
			{"w", Size::Long},
			{"j", Size::Bits64},
			{"q", Size::Bits64},
			{"z", Size::Plain},
			{"t", Size::Plain},
			{"L", Size::Plain},
			{"hh", Size::Byte},
			{"h", Size::Short},
		};

		for (const auto& known : kSizes)
		{
			if (StartsWith(format, known.letters))
			{
				format += strlen(known.letters);
				return known.size;
			}
		}
		return Size::Plain;
	}

	int Format(char* to, size_t room, const char* format, va_list arguments, bool isWideFormat)
	{
		return Formatter(to, room, format, arguments, isWideFormat).Run();
	}
} // namespace text
