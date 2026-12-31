// The last step of Vorbis: turns the frequencies of a block back into samples (the inverse of the "modified discrete
// cosine transform"). Blocks overlap, and each fades in and out by a window.
#pragma once
#include <vector>

namespace sound
{
	class InverseMdct
	{
	public:
		void Make(unsigned size); // of a block in samples: a power of two

		// Half as many frequencies as the block has samples. Works in memory of its own: for one thread at a time.
		void Transform(const float* frequencies, float* samples) const;

		// The half of the window that goes up, for blocks of this size.
		const float* Window() const { return m_window.data(); }

	private:
		void Rotate(unsigned i, float real, float imaginary, unsigned to) const;
		void FastFourier() const;
		void Place(float* samples, unsigned i, float value) const;

		unsigned m_size = 0;
		std::vector<float> m_cosines, m_sines;               // of the turn before and after the Fourier transform
		std::vector<float> m_fourierCosines, m_fourierSines; // of the Fourier transform, once around
		std::vector<unsigned> m_order; // in which it wants its input: the bits of the place reversed
		std::vector<float> m_window;
		mutable std::vector<float> m_real, m_imaginary; // the Fourier transform's numbers, a quarter of the block
	};
} // namespace sound
