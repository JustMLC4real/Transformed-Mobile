#include "inverse_mdct.h"
#include "bit_reader.h"
#include <cmath>

namespace sound
{
	void InverseMdct::Make(unsigned size)
	{
		const unsigned quarter = size / 4;
		m_size = size;
		for (auto* list : {&m_cosines, &m_sines, &m_fourierCosines, &m_fourierSines, &m_real, &m_imaginary})
		{
			list->resize(quarter);
		}
		for (unsigned i = 0; i < quarter; ++i)
		{
			const double angle = 2 * M_PI * (i + 0.125) / size;
			m_cosines[i] = float(cos(angle));
			m_sines[i] = float(sin(angle));
			m_fourierCosines[i] = float(cos(2 * M_PI * i / quarter));
			m_fourierSines[i] = float(-sin(2 * M_PI * i / quarter));
		}

		m_order.resize(quarter);
		const unsigned bits = BitsIn(quarter) - 1;
		for (unsigned i = 0; i < quarter; ++i)
		{
			unsigned reversed = 0;
			for (unsigned bit = 0; bit < bits; ++bit)
			{
				reversed |= (i >> bit & 1) << (bits - 1 - bit);
			}
			m_order[i] = reversed;
		}

		m_window.resize(size / 2);
		for (unsigned i = 0; i < size / 2; ++i)
		{
			const double sine = sin((i + 0.5) / (size / 2) * M_PI / 2);
			m_window[i] = float(sin(M_PI / 2 * sine * sine));
		}
	}

	// By a Fourier transform of a quarter of the size, with a turn of every number before and after it.
	void InverseMdct::Transform(const float* frequencies, float* samples) const
	{
		const unsigned half = m_size / 2, quarter = m_size / 4;
		for (unsigned i = 0; i < quarter; ++i)
		{
			Rotate(i, frequencies[2 * i], frequencies[half - 1 - 2 * i], m_order[i]);
		}
		FastFourier();
		for (unsigned i = 0; i < quarter; ++i)
		{
			Rotate(i, m_real[i], m_imaginary[i], i);
		}
		for (unsigned i = 0; i < quarter; ++i)
		{
			Place(samples, 2 * i, m_real[i]);
			Place(samples, half - 1 - 2 * i, -m_imaginary[i]);
		}
	}

	void InverseMdct::Rotate(unsigned i, float real, float imaginary, unsigned to) const
	{
		m_real[to] = real * m_cosines[i] + imaginary * m_sines[i];
		m_imaginary[to] = imaginary * m_cosines[i] - real * m_sines[i];
	}

	void InverseMdct::FastFourier() const
	{
		const unsigned quarter = m_size / 4;
		const float *const cosines = m_fourierCosines.data(), *const sines = m_fourierSines.data();
		float *const real = m_real.data(), *const imaginary = m_imaginary.data();
		for (unsigned size = 2; size <= quarter; size *= 2)
		{
			const unsigned half = size / 2, step = quarter / size;
			for (unsigned start = 0; start < quarter; start += size)
			{
				for (unsigned i = 0; i < half; ++i)
				{
					const float cosine = cosines[i * step], sine = sines[i * step];
					const unsigned a = start + i, b = a + half;
					const float turnedReal = real[b] * cosine - imaginary[b] * sine;
					const float turnedImaginary = real[b] * sine + imaginary[b] * cosine;
					real[b] = real[a] - turnedReal;
					imaginary[b] = imaginary[a] - turnedImaginary;
					real[a] += turnedReal;
					imaginary[a] += turnedImaginary;
				}
			}
		}
	}

	// Only half of the samples are really worked out: each of those is at two places of the block, mirrored.
	void InverseMdct::Place(float* samples, unsigned i, float value) const
	{
		const unsigned quarter = m_size / 4;
		if (i < quarter)
		{
			samples[3 * quarter + i] = -value;
			samples[3 * quarter - 1 - i] = -value;
		}
		else
		{
			samples[i - quarter] = value;
			samples[3 * quarter - 1 - i] = -value;
		}
	}
} // namespace sound
