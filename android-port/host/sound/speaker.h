// The device's speaker, or headphones: sound that is heard. By AAudio on Android (speaker_android.cpp) and by Core Audio on
// iOS (speaker_ios.cpp). 48000 Hz, stereo.
#pragma once
#include <functional>
#include <memory>

namespace sound
{
	class Speaker
	{
	public:
		// onLost: is called, from any thread, when this one can't be used any more, e.g. as headphones were put in.
		// nullptr: there is none now.
		static std::unique_ptr<Speaker> Open(std::function<void()> onLost);

		virtual ~Speaker() = default;

		// Returns when there is room for these frames and they are taken. False: it is lost.
		virtual bool Write(const float* samples, int frames) = 0;
		virtual void Stop() = 0;       // after what was written has been heard
		virtual int Gaps() const = 0; // how many times there was nothing to play
	};
} // namespace sound
