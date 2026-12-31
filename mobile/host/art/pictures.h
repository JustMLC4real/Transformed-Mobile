// Pictures: unpacking the kinds the game's files have, and calculating with them.
#pragma once
#include "bytes.h"
#include <array>

namespace art
{
	// As it is in the game's files, unpacked: red, green, blue and opacity, one byte each.
	struct Sheet
	{
		int width = 0, height = 0;
		Bytes pixels;

		const uint8_t* At(int x, int y) const { return &pixels[(size_t(y) * width + x) * 4]; }

		uint8_t* At(int x, int y) { return &pixels[(size_t(y) * width + x) * 4]; }
	};

	// To calculate with: the colours are multiplied by the opacity (0 to 255), so that pixels can be added up.
	struct Picture
	{
		int width = 0, height = 0;
		std::vector<double> values;

		Picture() = default;

		Picture(int w, int h) : width(w), height(h), values(size_t(w) * h * 4) {}

		const double* At(int x, int y) const { return &values[(size_t(y) * width + x) * 4]; }

		double* At(int x, int y) { return &values[(size_t(y) * width + x) * 4]; }
	};

	// A part of a sheet, in pixels.
	struct Cut
	{
		int left, top, right, bottom;

		int Width() const { return right - left; }

		int Height() const { return bottom - top; }
	};

	using Corners = std::array<double, 8>; // of a picture on its sheet: four times x and y, as parts of the sheet

	Sheet UnpackJpegXr(const Bytes& data, int width, int height);
	Sheet UnpackPvrtc4(const Bytes& data, int width, int height); // PowerVR's, 4 bits a pixel
	Sheet UnpackDds(const Bytes& data);                           // DXT1, DXT3, DXT5 or not packed

	Cut CutOf(const Sheet& sheet, const Corners& corners);
	Picture Multiplied(const Sheet& sheet, const Cut& cut); // that part of the sheet, to calculate with
	Picture TwiceAsLarge(const Picture& picture);
	Picture WithNarrowEdges(const Picture& picture); // for one that was made larger: its edges look sharp again

	void SavePng(const std::string& path, int width, int height, int channels, const Bytes& pixels);
} // namespace art
