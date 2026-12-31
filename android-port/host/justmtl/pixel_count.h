// Has the chip count the pixels that are drawn, for Direct3D's queries.
#pragma once
#include "driver.h"
#include <vector>

namespace justmtl
{
	class PixelCount
	{
	public:
		~PixelCount() { Forget(); }

		// Within a step. There can be several, which are added up.
		void Start(Commands commands);
		void Stop(Commands commands);

		// The sum of it all, once that is done; then it is forgotten.
		u64 Take();
		void Forget();

		// Where the chip writes them all: each step has to know (Painter).
		static id<MTLBuffer> Counts();

	private:
		std::vector<u32> m_places;
	};
} // namespace justmtl
