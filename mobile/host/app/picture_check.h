// Judges small pictures of what the game draws (d3d9/small_pictures.h).
#pragma once
#include "guest.h"
#include <string>
#include <vector>

using SmallPicture = std::vector<u32>; // kSmallWidth by kSmallHeight, a byte each for blue, green, red and nothing

// How much of a picture has the same colour as most of it, from 0 to 1.
double ShareOfOneColour(const SmallPicture& picture);

// Several frames in which nothing moved: how much of the picture is not the same in all of them, from 0 to 1.
double ShareThatFlickers(const std::vector<SmallPicture>& pictures);

// The picture that every screen shows, whatever its shape: the middle, 4 by 3. Rough: the mean colour of a few squares.
struct RoughPicture
{
	static const int kAcross = 12, kDown = 9;
	u8 colours[kAcross * kDown][3]; // red, green and blue

	std::string Text() const; // as test_pictures.inl has it
};

RoughPicture Roughly(const SmallPicture& picture, float shape); // shape: of the frame, its width by its height

// How much of it is not at all as it is to be, from 0 to 1.
double ShareThatDiffers(const RoughPicture& picture, const char* expected);
