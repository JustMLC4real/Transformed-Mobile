#include "game_file.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>

namespace art
{
	HashTable::HashTable(const std::vector<Id>& names) : displacements(names.size()), order(names.size())
	{
		const uint32_t count = uint32_t(names.size());
		std::vector<std::vector<Id>> buckets(count);
		for (Id name : names)
		{
			buckets[name % count].push_back(name);
		}
		std::vector<uint32_t> fullestFirst(count);
		std::iota(fullestFirst.begin(), fullestFirst.end(), 0);
		std::stable_sort(fullestFirst.begin(), fullestFirst.end(),
			[&](uint32_t a, uint32_t b) { return buckets[a].size() > buckets[b].size(); });

		std::vector<bool> isTaken(count);
		const auto fits = [&](const std::vector<Id>& bucket, uint32_t displacement)
		{
			std::set<uint32_t> places;
			for (Id name : bucket)
			{
				const uint32_t place = (displacement ^ name) % count;
				if (isTaken[place] || !places.insert(place).second)
				{
					return false;
				}
			}
			return true;
		};
		for (uint32_t number : fullestFirst)
		{
			const std::vector<Id>& bucket = buckets[number];
			uint32_t displacement = 0;
			while (!bucket.empty() && !fits(bucket, displacement))
			{
				if (++displacement > 100000000)
				{
					Fail("no order found for the names");
				}
			}
			displacements[number] = displacement;
			for (Id name : bucket)
			{
				const uint32_t place = (displacement ^ name) % count;
				order[place] = name;
				isTaken[place] = true;
			}
		}
	}

	uint32_t LinkedData::Add(const Bytes& piece)
	{
		data.resize((data.size() + 3) & ~size_t(3));
		const uint32_t place = uint32_t(data.size());
		Append(data, piece);
		return place;
	}

	void LinkedData::Link(uint32_t at, uint32_t to)
	{
		WriteU32(data, at, to);
		links.push_back(at);
	}

	PictureSheet::PictureSheet(const std::vector<NamedPicture>& pictures)
	{
		int left = 1, top = 1, highest = 0;
		for (const NamedPicture& named : pictures)
		{
			const Picture& picture = *named.picture;
			if (left + picture.width + 1 > kWidth)
			{
				left = 1;
				top += highest + 2;
				highest = 0;
			}
			if (top + picture.height + 1 > 2 * kWidth)
			{
				Fail("too many pictures");
			}
			places.push_back({named.name, left, top, picture.width, picture.height});
			left += picture.width + 2;
			highest = std::max(highest, picture.height);
		}
		height = (top + highest + 64) & ~63;

		// see-through white between them: at a picture's edge a little of that is mixed in
		pixels.assign(size_t(kWidth) * height * 4, 255);
		for (size_t i = 3; i < pixels.size(); i += 4)
		{
			pixels[i] = 0;
		}
		const auto whole = [](double value)
		{
			return uint8_t(nearbyint(std::max(0.0, std::min(255.0, value))));
		};
		for (size_t i = 0; i < pictures.size(); ++i)
		{
			const Picture& picture = *pictures[i].picture;
			for (int y = 0; y < picture.height; ++y)
			{
				for (int x = 0; x < picture.width; ++x)
				{
					const double* const from = picture.At(x, y);
					uint8_t* const to = &pixels[(size_t(places[i].top + y) * kWidth + places[i].left + x) * 4];
					for (int c = 0; c < 3 && from[3] > .5; ++c)
					{
						to[2 - c] = whole(from[c] * 255 / from[3]);
					}
					to[3] = whole(from[3]);
				}
			}
		}
	}

	Bytes PictureSheet::Dds() const
	{
		Bytes head = {'D', 'D', 'S', ' '};
		for (uint32_t value : {124u, 0x100fu, uint32_t(height), uint32_t(kWidth), uint32_t(kWidth * 4), 0u, 0u})
		{
			AddU32(head, value);
		}
		head.resize(head.size() + 44);
		for (uint32_t value : {32u, 0x41u, 0u, 32u, 0xff0000u, 0xff00u, 0xffu, 0xff000000u, 0x1000u, 0u, 0u, 0u, 0u})
		{
			AddU32(head, value);
		}
		return head;
	}

	void PictureSheet::AddRecord(Bytes& to, const PlacedPicture& of) const
	{
		const int right = of.left + of.width, bottom = of.top + of.height;
		const int corners[4][2] = {{of.left, of.top}, {right, of.top}, {right, bottom}, {of.left, bottom}};
		AddU32(to, of.name);
		for (const auto& corner : corners)
		{
			AddFloat(to, double(corner[0]) / kWidth);
			AddFloat(to, double(corner[1]) / height);
		}
		AddU32(to, 0); // the sheet's number
	}
} // namespace art
