#include "pitched_reader.h"
#include <algorithm>

namespace sound
{
	PitchedReader::PitchedReader(std::shared_ptr<const Wave> wave)
		: m_reader(std::move(wave)), m_loopEnd(m_reader.GetWave().samples)
	{
	}

	void PitchedReader::UseLoopOfWave()
	{
		const Wave& wave = GetWave();
		m_loopBegin = wave.loopBegin;
		m_loopEnd = std::min(wave.loopEnd, wave.samples);
	}

	void PitchedReader::Seek(uint32_t sample)
	{
		m_reader.Seek(sample);
		m_ahead.clear();
		m_position = 0;
	}

	void PitchedReader::Restart(uint32_t sample)
	{
		Seek(sample);
		m_isReadToEnd = false;
	}

	bool PitchedReader::IsOverAfter(double samples) const
	{
		return m_timesToPlay != kEndless && m_reader.Position() + samples >= double(GetWave().samples) * m_timesToPlay;
	}

	void PitchedReader::SkipAhead(double samples)
	{
		if (samples <= 0 || m_loopEnd <= m_loopBegin)
		{
			return;
		}
		uint64_t to = m_reader.Position() + uint64_t(samples);
		if (to >= m_loopEnd)
		{
			to = m_loopBegin + (to - m_loopBegin) % (m_loopEnd - m_loopBegin);
		}
		Seek(uint32_t(to));
	}

	// Makes sure that this many frames are ready, as far as the wave goes.
	void PitchedReader::ReadAhead(size_t frames)
	{
		const unsigned channels = GetWave().channels;
		size_t ready = m_ahead.size() / channels;
		while (ready < frames && !m_isReadToEnd)
		{
			const bool isLastTime = m_timesToPlay == 1;
			const uint32_t end = isLastTime ? GetWave().samples : m_loopEnd, position = m_reader.Position();
			if (position >= end)
			{
				if (isLastTime)
				{
					m_isReadToEnd = true;
					return;
				}
				if (m_timesToPlay != kEndless)
				{
					--m_timesToPlay;
				}
				m_reader.Seek(m_loopBegin);
				continue;
			}
			const unsigned wanted = unsigned(std::min<size_t>(frames - ready, end - position));
			m_ahead.resize((ready + wanted) * channels);
			const unsigned got = m_reader.Read(&m_ahead[ready * channels], wanted);
			ready += got;
			m_ahead.resize(ready * channels);
			if (!got)
			{
				m_isReadToEnd = true;
			}
		}
	}

	int PitchedReader::Read(double step, int frames, float* out, bool& isOver)
	{
		const unsigned channels = GetWave().channels;
		const size_t needed = size_t(m_position + step * frames) + 4;
		if (m_ahead.empty())
		{
			m_ahead.assign(channels, 0.0f); // silence before the first sample
			m_position += 1;
		}
		ReadAhead(needed + 1);

		const size_t end = m_ahead.size() / channels;
		if (m_isReadToEnd)
		{
			m_ahead.resize((end + 3) * channels, 0.0f); // silence after the last one
		}
		const size_t ready = m_ahead.size() / channels;
		double position = m_position;
		int done = 0;
		isOver = false;
		for (; done < frames; ++done, position += step)
		{
			const size_t whole = size_t(position);
			if (whole >= end || whole + 2 >= ready)
			{
				isOver = m_isReadToEnd;
				break;
			}
			const float part = float(position - whole);
			for (unsigned channel = 0; channel < channels; ++channel)
			{
				const float* const at = &m_ahead[whole * channels + channel];
				const float p0 = *(at - channels), p1 = *at, p2 = at[channels], p3 = at[2 * channels];
				out[done * channels + channel] =
					p1 +
					0.5f * part * (p2 - p0 + part * (2 * p0 - 5 * p1 + 4 * p2 - p3 + part * (3 * (p1 - p2) + p3 - p0)));
			}
		}

		const size_t passed = std::min(size_t(position) - 1, end);
		m_ahead.resize(end * channels);
		m_ahead.erase(m_ahead.begin(), m_ahead.begin() + passed * channels);
		m_position = position - passed;
		if (m_isReadToEnd && m_ahead.size() <= channels)
		{
			isOver = true;
		}
		return done;
	}
} // namespace sound
