// Turns the whole mix down where it would be louder than full, and slowly up again.
#pragma once

namespace sound
{
	class Limiter
	{
	public:
		// One buffer with two channels. Gives how loud it was at its loudest: 1 is full.
		float Process(float* buffer);

	private:
		float m_gain = 1;
	};
} // namespace sound
