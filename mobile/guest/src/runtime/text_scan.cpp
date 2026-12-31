// The work of scanf (text.h).
#include "text.h"

extern "C" double h_ParseDouble(const char* text, unsigned length);

namespace
{
	using text::IsDigit;
	using text::Size;

	const int kNoLimit = 1000; // the width of a number without one
	const int kSmall = 32;     // the bit that makes a small letter of a capital

	// One % of the format, taken apart.
	struct Field
	{
		bool isSkipped = false; // *: a value that isn't wanted
		int width = 0;          // 0: no limit
		Size size = Size::Plain;
		char letter = 0; // says what it is; 0: the format ended
	};

	bool IsSpace(char c)
	{
		return c == ' ' || (c >= '\t' && c <= '\r');
	}

	unsigned DigitOf(char c)
	{
		if (IsDigit(c))
		{
			return c - '0';
		}
		const char letter = c | kSmall;
		return letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : 99;
	}

	// The letters of a set, such as %[a-z], or those that aren't in it: %[^,]
	class LetterSet
	{
	public:
		// format: behind the [. It is moved past the ].
		explicit LetterSet(const char*& format)
		{
			m_isInverted = *format == '^';
			if (m_isInverted)
			{
				++format;
			}
			const char* const first = format; // (a ] here belongs to the set)
			for (; *format && (*format != ']' || format == first); ++format)
			{
				const bool isRange = format[1] == '-' && format[2] && format[2] != ']';
				const unsigned char from = format[0];
				const unsigned char to = isRange ? format[2] : from;
				for (int letter = from; letter <= to; ++letter)
				{
					m_isInSet[letter] = true;
				}
				if (isRange)
				{
					format += 2;
				}
			}
			if (*format)
			{
				++format;
			}
		}

		bool Has(char letter) const { return m_isInSet[(unsigned char)letter] != m_isInverted; }

	private:
		bool m_isInSet[256] = {};
		bool m_isInverted;
	};

	class Scanner
	{
	public:
		Scanner(const char* from, const char* format, va_list arguments) : m_begin(from), m_text(from), m_format(format)
		{
			va_copy(m_arguments, arguments);
		}

		~Scanner() { va_end(m_arguments); }

		int Run()
		{
			while (*m_format && Step())
			{
			}
			return m_count == 0 && m_hasTextEnded ? -1 : m_count;
		}

	private:
		// The next thing in the format. False: the text has something else there, and it ends here.
		bool Step()
		{
			if (IsSpace(*m_format))
			{
				++m_format;
				SkipSpaces();
				return true;
			}
			if (*m_format != '%')
			{
				return TakeLetter(*m_format++);
			}
			++m_format;
			if (*m_format == '%')
			{
				++m_format;
				SkipSpaces();
				return TakeLetter('%');
			}
			return ReadValue(ReadField());
		}

		Field ReadField()
		{
			Field field;
			if (*m_format == '*')
			{
				field.isSkipped = true;
				++m_format;
			}
			while (IsDigit(*m_format))
			{
				field.width = field.width * 10 + *m_format++ - '0';
			}
			field.size = text::ReadSize(m_format);
			field.letter = *m_format;
			if (field.letter)
			{
				++m_format;
			}
			return field;
		}

		bool ReadValue(const Field& field)
		{
			if (field.letter == 'n')
			{
				*va_arg(m_arguments, int*) = int(m_text - m_begin);
				return true;
			}
			if (field.letter != 'c' && field.letter != '[')
			{
				SkipSpaces();
			}
			if (!*m_text)
			{
				m_hasTextEnded = true;
				return false;
			}
			switch (field.letter)
			{
			case 'd':
			case 'i':
			case 'u':
			case 'x':
			case 'X':
			case 'o':
				return ReadWhole(field);
			case 'f':
			case 'g':
			case 'e':
			case 'G':
			case 'E':
				return ReadFraction(field);
			case 's':
				return ReadWord(field, [](char letter) { return !IsSpace(letter); });
			case '[':
			{
				const LetterSet set(m_format);
				return ReadWord(field, [&](char letter) { return set.Has(letter); });
			}
			case 'c':
				return ReadLetters(field);
			default:
				return false;
			}
		}

		// ---- the text

		void SkipSpaces()
		{
			while (IsSpace(*m_text))
			{
				++m_text;
			}
		}

		bool TakeLetter(char letter)
		{
			if (*m_text != letter)
			{
				m_hasTextEnded = !*m_text;
				return false;
			}
			++m_text;
			return true;
		}

		// Whether there is a minus. Moves past that, or a plus.
		bool TakeSign()
		{
			const bool isNegative = *m_text == '-';
			if (isNegative || *m_text == '+')
			{
				++m_text;
			}
			return isNegative;
		}

		int TakeDigits(const char* end)
		{
			const char* const from = m_text;
			while (m_text < end && IsDigit(*m_text))
			{
				++m_text;
			}
			return int(m_text - from);
		}

		const char* EndOf(const Field& field) const { return m_text + (field.width ? field.width : kNoLimit); }

		// ---- the values

		template <class Value>
		void Store(Value value)
		{
			*va_arg(m_arguments, Value*) = value;
		}

		bool ReadWhole(const Field& field)
		{
			const char* const end = EndOf(field);
			const bool isNegative = TakeSign();
			const unsigned base = TakeBase(field.letter);
			unsigned long long value = 0;
			const char* const from = m_text;
			for (; m_text < end && DigitOf(*m_text) < base; ++m_text)
			{
				value = value * base + DigitOf(*m_text);
			}
			if (m_text == from)
			{
				return false;
			}
			if (!field.isSkipped)
			{
				StoreWhole(field.size, isNegative ? 0 - value : value);
				++m_count;
			}
			return true;
		}

		// Moves past a 0x too.
		unsigned TakeBase(char letter)
		{
			const bool isHexadecimal = letter == 'x' || letter == 'X';
			if ((isHexadecimal || letter == 'i') && m_text[0] == '0' && (m_text[1] | kSmall) == 'x')
			{
				m_text += 2;
				return 16;
			}
			if (letter == 'o' || (letter == 'i' && *m_text == '0'))
			{
				return 8;
			}
			return isHexadecimal ? 16 : 10;
		}

		void StoreWhole(Size size, unsigned long long value)
		{
			switch (size)
			{
			case Size::Bits64:
				return Store(value);
			case Size::Short:
				return Store((unsigned short)value);
			case Size::Byte:
				return Store((unsigned char)value);
			default:
				return Store((unsigned)value);
			}
		}

		bool ReadFraction(const Field& field)
		{
			const char* const from = m_text;
			const char* const end = EndOf(field);
			TakeSign();
			int digits = TakeDigits(end);
			if (m_text < end && *m_text == '.')
			{
				++m_text;
				digits += TakeDigits(end);
			}
			if (!digits)
			{
				return false;
			}
			TakeExponent(end);
			const double value = h_ParseDouble(from, unsigned(m_text - from));
			if (!field.isSkipped)
			{
				if (field.size == Size::Long || field.size == Size::Bits64)
				{
					Store(value);
				}
				else
				{
					Store((float)value);
				}
				++m_count;
			}
			return true;
		}

		// Such as e-5. An e without a number behind it isn't one.
		void TakeExponent(const char* end)
		{
			const char* const from = m_text;
			if (m_text < end && (*m_text | kSmall) == 'e')
			{
				++m_text;
				TakeSign();
				if (!TakeDigits(end))
				{
					m_text = from;
				}
			}
		}

		// The letters for as long as they are wanted, and a zero behind them.
		template <class IsWanted>
		bool ReadWord(const Field& field, IsWanted isWanted)
		{
			const char* const from = m_text;
			while (*m_text && isWanted(*m_text) && (!field.width || m_text - from < field.width))
			{
				++m_text;
			}
			const size_t length = m_text - from;
			if (!length)
			{
				return false;
			}
			if (!field.isSkipped)
			{
				char* const to = va_arg(m_arguments, char*);
				memcpy(to, from, length);
				to[length] = 0;
				++m_count;
			}
			return true;
		}

		// As many letters as asked, spaces too, and without a zero behind them.
		bool ReadLetters(const Field& field)
		{
			const int wanted = field.width ? field.width : 1;
			char* const to = field.isSkipped ? 0 : va_arg(m_arguments, char*);
			for (int i = 0; i < wanted; ++i, ++m_text)
			{
				if (!*m_text)
				{
					return false;
				}
				if (to)
				{
					to[i] = *m_text;
				}
			}
			m_count += to ? 1 : 0;
			return true;
		}

		const char* const m_begin;
		const char* m_text;
		const char* m_format;
		va_list m_arguments;
		int m_count = 0;
		bool m_hasTextEnded = false;
	};
} // namespace

namespace text
{
	int Scan(const char* from, const char* format, va_list arguments)
	{
		return Scanner(from, format, arguments).Run();
	}
} // namespace text
