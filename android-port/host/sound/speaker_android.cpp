#ifdef __ANDROID__
#include "speaker.h"
#include "guest.h"
#include "sound.h"
#include <aaudio/AAudio.h>

namespace sound
{
	namespace
	{
		const int kCapacity = 4096, kKeptReady = 2048; // frames
		const int64_t kLongestWait = 200000000;        // nanoseconds

		class AndroidSpeaker final : public Speaker
		{
		public:
			explicit AndroidSpeaker(std::function<void()> onLost) : m_onLost(std::move(onLost)) {}

			~AndroidSpeaker() override
			{
				if (m_stream)
				{
					AAudioStream_close(m_stream);
				}
			}

			bool Start()
			{
				AAudioStreamBuilder* builder = nullptr;
				if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
				{
					return false;
				}
				AAudioStreamBuilder_setSampleRate(builder, kSampleRate);
				AAudioStreamBuilder_setChannelCount(builder, 2);
				AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
				AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
				AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
				AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
				AAudioStreamBuilder_setBufferCapacityInFrames(builder, kCapacity);
				AAudioStreamBuilder_setErrorCallback(builder, OnError, this);
				const aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &m_stream);
				AAudioStreamBuilder_delete(builder);
				if (result != AAUDIO_OK)
				{
					m_stream = nullptr;
					Log("sound: no output (%s)", AAudio_convertResultToText(result));
					return false;
				}
				const int size = AAudioStream_setBufferSizeInFrames(m_stream, kKeptReady);
				AAudioStream_requestStart(m_stream);
				Log("sound: output open, %d frames kept ready of %d", size,
					AAudioStream_getBufferCapacityInFrames(m_stream));
				return true;
			}

			bool Write(const float* samples, int frames) override
			{
				return AAudioStream_write(m_stream, samples, frames, kLongestWait) >= 0;
			}

			void Stop() override { AAudioStream_requestStop(m_stream); }

			int Gaps() const override { return AAudioStream_getXRunCount(m_stream); }

		private:
			static void OnError(AAudioStream*, void* speaker, aaudio_result_t)
			{
				static_cast<AndroidSpeaker*>(speaker)->m_onLost();
			}

			const std::function<void()> m_onLost;
			AAudioStream* m_stream = nullptr;
		};
	} // namespace

	std::unique_ptr<Speaker> Speaker::Open(std::function<void()> onLost)
	{
		auto speaker = std::make_unique<AndroidSpeaker>(std::move(onLost));
		return speaker->Start() ? std::move(speaker) : nullptr;
	}
} // namespace sound
#endif
