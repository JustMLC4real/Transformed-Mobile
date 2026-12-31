// Making files of the game's own kinds, which it then reads like its own.
#pragma once
#include "pictures.h"
#include <utility>

namespace art
{
	// The game's hash tables have no collisions: a name goes to the place (displacement of its bucket ^ name) % count,
	// where the bucket is name % count. This finds the displacements.
	struct HashTable
	{
		explicit HashTable(const std::vector<Id>& names);

		std::vector<uint32_t> displacements;
		std::vector<Id> order; // which name is at which place
	};

	// Data with addresses in it. Until the game has it in memory these are places in the data.
	class LinkedData
	{
	public:
		explicit LinkedData(size_t headSize) : data(headSize) {}

		uint32_t Add(const Bytes& piece); // returns where it is, a multiple of 4
		void Link(uint32_t at, uint32_t to);

		Bytes data;
		std::vector<uint32_t> links; // the places of the addresses
	};

	struct NamedPicture
	{
		Id name;
		const Picture* picture;
	};

	struct PlacedPicture
	{
		Id name;
		int left, top, width, height;
	};

	// Pictures side by side on one sheet, in the order they are given (the highest first saves space).
	class PictureSheet
	{
	public:
		explicit PictureSheet(const std::vector<NamedPicture>& pictures);

		static const int kWidth = 2048;
		int height;
		std::vector<PlacedPicture> places;
		Bytes pixels; // blue, green, red, opacity

		Bytes Dds() const;                                        // the head of a .dds file with these pixels
		void AddRecord(Bytes& to, const PlacedPicture& of) const; // where it is, as the game's texture packs say it
	};
} // namespace art
