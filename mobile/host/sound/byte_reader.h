// Takes numbers one after the other from an object of a sound bank. At the end of the data they are 0, and the reader
// says that something was wrong: such an object isn't understood.
#pragma once
#include "curve.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace sound
{
	class ByteReader
	{
	public:
		ByteReader(const uint8_t* data, size_t size) : m_next(data), m_end(data + size) {}

		template <class T>
		T Take()
		{
			T value = T();
			if (sizeof(T) > Left())
			{
				SetBad();
			}
			else
			{
				memcpy(&value, m_next, sizeof(T));
				m_next += sizeof(T);
			}
			return value;
		}

		uint8_t U8() { return Take<uint8_t>(); }

		uint16_t U16() { return Take<uint16_t>(); }

		uint32_t U32() { return Take<uint32_t>(); }

		int32_t I32() { return Take<int32_t>(); }

		float Float() { return Take<float>(); }

		double Double() { return Take<double>(); }

		bool Bool() { return U8() != 0; }

		void Skip(size_t bytes)
		{
			if (bytes > Left())
			{
				SetBad();
			}
			else
			{
				m_next += bytes;
			}
		}

		// How many of something follow. A number that is larger than the bytes that are left can't be right.
		size_t Count()
		{
			const uint32_t count = U32();
			if (count > Left())
			{
				SetBad();
				return 0;
			}
			return count;
		}

		// Reads so many of something, as long as nothing is wrong.
		template <class Function>
		void Repeat(size_t count, Function readOne)
		{
			while (count-- && !m_isBad)
			{
				readOne();
			}
		}

		void ReadPoints(Curve& curve, size_t count)
		{
			curve.points.clear();
			Repeat(count,
				[&]
				{
					const float x = Float(), y = Float();
					curve.points.push_back({x, y, U32()});
				});
		}

		void SkipRest() { m_next = m_end; }

		const uint8_t* Next() const { return m_next; }

		size_t Left() const { return size_t(m_end - m_next); }

		bool IsBad() const { return m_isBad; }

		void SetBad()
		{
			m_isBad = true;
			m_next = m_end;
		}

	private:
		const uint8_t* m_next;
		const uint8_t* m_end;
		bool m_isBad = false;
	};
} // namespace sound
