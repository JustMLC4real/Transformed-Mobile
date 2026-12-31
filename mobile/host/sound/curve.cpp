#include "curve.h"
#include "sound.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	namespace
	{
		// As Wwise numbers them.
		enum CurveShape : uint32_t
		{
			kLogarithmic3 = 0,
			kSine = 1,
			kLogarithmic1 = 2,
			kInvertedS = 3,
			kLinear = 4,
			kS = 5,
			kExponential1 = 6,
			kInvertedSine = 7,
			kExponential3 = 8,
			kConstant = 9, // stays at the first point, up to the next
		};

		// How far the curve has gone up, when x has gone this part of the way.
		float Bend(float part, uint32_t shape)
		{
			part = std::clamp(part, 0.0f, 1.0f);
			const float rest = 1 - part;
			switch (shape)
			{
			case kLogarithmic3:
				return 1 - rest * rest * rest;
			case kSine:
				return sinf(part * (float)M_PI / 2);
			case kLogarithmic1:
				return part * (3 - part) / 2;
			case kInvertedS:
				return part < 0.5f ? 0.5f * (1 - powf(1 - 2 * part, 3)) : 0.5f + 0.5f * powf(2 * part - 1, 3);
			case kS:
				return part * part * (3 - 2 * part);
			case kExponential1:
				return part * (1 + part) / 2;
			case kInvertedSine:
				return 1 - cosf(part * (float)M_PI / 2);
			case kExponential3:
				return part * part * part;
			default:
				return part;
			}
		}
	} // namespace

	float Curve::RawAt(float x) const
	{
		if (points.empty())
		{
			return 0;
		}
		if (x <= points[0].x)
		{
			return points[0].y;
		}
		for (size_t i = 1; i < points.size(); ++i)
		{
			if (x < points[i].x)
			{
				const Point &a = points[i - 1], &b = points[i];
				return a.shape == kConstant ? a.y : a.y + (b.y - a.y) * Bend((x - a.x) / (b.x - a.x), a.shape);
			}
		}
		return points.back().y;
	}

	float Curve::At(float x) const
	{
		const float value = RawAt(x);
		if (!isVolume)
		{
			return value;
		}
		if (value < 0)
		{
			return ToDecibels(1 + value);
		}
		return value > 0 ? -ToDecibels(1 - value) : 0;
	}
} // namespace sound
