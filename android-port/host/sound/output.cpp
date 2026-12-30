#include "output.h"
#include "guest.h"
#include "run.h"
#include "sound.h"
#include <unistd.h>

namespace sound
{
	namespace
	{
		const int kBuffersBetweenTries = 100;
	} // namespace

	void Output::Start(bool isPlayed, FILE* file, double mostBehind)
	{
		m_isPlayed = isPlayed;
		m_file = file;
		m_mostBehind = mostBehind;
		m_buffersToNextTry = 0;
		m_due = Seconds();
	}

	void Output::KeepOpen()
	{
		if (m_isLost) // headphones went in or out, for one
		{
			m_gapsBefore = Gaps();
			Close(); // (and another one is opened at once)
			m_isLost = false;
		}
		if (m_isPlayed && !m_speaker && m_buffersToNextTry-- <= 0)
		{
			m_speaker = Speaker::Open([this] { SetLost(); });
			m_buffersToNextTry = kBuffersBetweenTries;
		}
	}

	void Output::Write(const float* samples)
	{
		if (!m_speaker)
		{
			WriteToFile(samples);
			WaitForTime();
		}
		else if (!m_speaker->Write(samples, kBufferFrames))
		{
			m_isLost = true;
		}
	}

	void Output::WriteToFile(const float* samples)
	{
		if (!m_file)
		{
			return;
		}
		int16_t whole[2 * kBufferFrames];
		for (int i = 0; i < 2 * kBufferFrames; ++i)
		{
			whole[i] = int16_t(samples[i] * 32767);
		}
		fwrite(whole, sizeof(whole), 1, m_file);
	}

	void Output::WaitForTime()
	{
		m_due += double(kBufferFrames) / kSampleRate;
		const double wait = m_due - Seconds();
		if (wait > 0)
		{
			usleep(useconds_t(wait * 1e6));
		}
		else if (wait < -m_mostBehind)
		{
			m_due = Seconds();
		}
	}

	void Output::Close()
	{
		m_speaker.reset();
		m_buffersToNextTry = 0;
		m_due = Seconds();
	}

	void Output::FinishAndClose()
	{
		if (m_speaker)
		{
			m_speaker->Stop();
			usleep(60000);
		}
		Close();
	}

	int Output::Gaps() const
	{
		return m_gapsBefore + (m_speaker ? m_speaker->Gaps() : 0);
	}
} // namespace sound
