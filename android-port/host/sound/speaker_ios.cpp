#ifdef __APPLE__
#include "speaker.h"
#include "guest.h"
#include "sound.h"
#define Handle AppleHandle // (Apple has a type of that name too)
#include <AudioToolbox/AudioToolbox.h>
#undef Handle
#include <algorithm>
#include <atomic>
#include <dispatch/dispatch.h>

namespace sound
{
	namespace
	{
		const u32 kRoom = 2048;                 // frames that are kept ready, a power of two
		const int64_t kLongestWait = 200000000; // nanoseconds

		// iOS asks for frames whenever it needs some, on a thread of its own that may not wait. They come from a ring that
		// Write fills.
		class IosSpeaker final : public Speaker
		{
		public:
			~IosSpeaker() override
			{
				if (m_unit)
				{
					AudioOutputUnitStop(m_unit);
					AudioComponentInstanceDispose(m_unit);
				}
				dispatch_release(m_wasRead);
			}

			bool Start()
			{
				const AudioComponentDescription wanted = {
					kAudioUnitType_Output, kAudioUnitSubType_RemoteIO, kAudioUnitManufacturer_Apple, 0, 0};
				const AudioComponent component = AudioComponentFindNext(nullptr, &wanted);
				if (!component || AudioComponentInstanceNew(component, &m_unit))
				{
					Log("sound: no output");
					return false;
				}
				const u32 kFrameSize = 2 * sizeof(float);
				const AudioStreamBasicDescription format = {kSampleRate, kAudioFormatLinearPCM,
					kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, kFrameSize, 1, kFrameSize, 2, 32, 0};
				const AURenderCallbackStruct callback = {Render, this};
				OSStatus result = AudioUnitSetProperty(
					m_unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof format);
				result = result ? result
								: AudioUnitSetProperty(m_unit, kAudioUnitProperty_SetRenderCallback,
									  kAudioUnitScope_Input, 0, &callback, sizeof callback);
				result = result ? result : AudioUnitInitialize(m_unit);
				result = result ? result : AudioOutputUnitStart(m_unit);
				Log(result ? "sound: no output (%d)" : "sound: output open (%d)", int(result));
				return !result;
			}

			bool Write(const float* samples, int frames) override
			{
				for (u32 left = u32(frames); left;)
				{
					const u32 written = m_written.load(std::memory_order_relaxed);
					const u32 room = kRoom - (written - m_read.load(std::memory_order_acquire));
					const u32 count = std::min({left, room, kRoom - written % kRoom});
					if (!count)
					{
						if (dispatch_semaphore_wait(m_wasRead, dispatch_time(DISPATCH_TIME_NOW, kLongestWait)))
						{
							return false; // (another app has the speaker, such as the phone itself)
						}
						continue;
					}
					std::copy_n(samples, 2 * count, m_ring + 2 * (written % kRoom));
					m_written.store(written + count, std::memory_order_release);
					samples += 2 * count;
					left -= count;
				}
				return true;
			}

			void Stop() override {}

			int Gaps() const override { return m_gaps; }

		private:
			static OSStatus Render(void* speaker, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 frames,
				AudioBufferList* out)
			{
				static_cast<IosSpeaker*>(speaker)->Give(static_cast<float*>(out->mBuffers[0].mData), frames);
				return noErr;
			}

			void Give(float* out, u32 frames)
			{
				const u32 read = m_read.load(std::memory_order_relaxed);
				const u32 ready = std::min(frames, m_written.load(std::memory_order_acquire) - read);
				for (u32 i = 0; i < ready; ++i)
				{
					const float* const from = m_ring + 2 * ((read + i) % kRoom);
					out[2 * i] = from[0];
					out[2 * i + 1] = from[1];
				}
				std::fill(out + 2 * ready, out + 2 * frames, 0.f);
				m_gaps += read && ready < frames;
				m_read.store(read + ready, std::memory_order_release);
				dispatch_semaphore_signal(m_wasRead);
			}

			const dispatch_semaphore_t m_wasRead = dispatch_semaphore_create(0);
			AudioUnit m_unit = nullptr;
			float m_ring[2 * kRoom] = {};
			std::atomic<u32> m_written{0}, m_read{0}; // frames since the start
			std::atomic<int> m_gaps{0};
		};
	} // namespace

	// (iOS goes on by itself when headphones are put in, so it is only lost when Write can't go on)
	std::unique_ptr<Speaker> Speaker::Open(std::function<void()>)
	{
		auto speaker = std::make_unique<IosSpeaker>();
		return speaker->Start() ? std::move(speaker) : nullptr;
	}
} // namespace sound
#endif
