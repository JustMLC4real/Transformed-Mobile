// Has the chip count the pixels that are drawn, for Direct3D's queries.
#pragma once
#include "driver.h"
#include <vector>

namespace justvk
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

	private:
		struct Place
		{
			VkQueryPool pool;
			u32 index;
		};

		bool Add();

		bool m_isCounting = false;
		std::vector<Place> m_places;
	};
} // namespace justvk
