// Checks the drift button's flick for stunts (StuntSwipe) on a device: prints each case and returns the number that
// failed.
#include <cstdio>
#include <vector>
#include "../../Re-Transformed/recon/Libraries/Race/Source/StuntSwipe.h"
static int s_failed;

struct Point
{
	float time, x, y;
}; // seconds, thousandths of the 16:9 area; straight lines between

struct Seen
{
	int flicks;
	float angle;
};

static Seen Run(const std::vector<Point>& path, float step = 1.0f / 60.0f, bool onButton = true)
{
	StuntSwipe swipe;
	Seen seen = {};
	swipe.Begin(17, path[0].x, path[0].y);
	for (float t = 0.0f; t <= path.back().time + step * 0.5f; t += step)
	{
		size_t i = 0;
		while (i + 2 < path.size() && path[i + 1].time < t)
		{
			++i;
		}
		const Point& a = path[i];
		const Point& b = path[i + 1];
		float part = (t - a.time) / (b.time - a.time);
		part = part > 1 ? 1 : part;
		swipe.Update(a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part, onButton, step);
		if (swipe.m_flicked)
		{
			++seen.flicks;
			seen.angle = swipe.m_angle;
		}
	}
	return seen;
}

static void Check(const char* name, bool ok, Seen s)
{
	printf("%s %s (%d flicks, %.2f)\n", ok ? "ok  " : "FAIL", name, s.flicks, s.angle);
	s_failed += !ok;
}

// a flick from rest: slow at both ends, as a thumb's is
static bool EveryFlickCountsOnce(float rest)
{
	for (float millimetres = 6; millimetres <= 25; ++millimetres)
	{
		for (float time = 0.06f; time <= 0.201f; time += 0.02f)
		{
			for (float phase = 0; phase < 0.3f; phase += 0.007f)
			{
				const float begins = rest > 0 ? rest + phase : phase * 0.05f;
				std::vector<Point> path = {{0, 850, 800}, {begins + 0.0001f, 850, 800}};
				for (int i = 1; i <= 20; ++i)
				{
					const float u = i / 20.0f;
					const float part = u * u * u * (10 - 15 * u + 6 * u * u);
					path.push_back({begins + time * u, 850 - millimetres * 1000 / 121 * part, 800});
				}
				path.push_back({begins + time + 0.3f, path.back().x, 800});
				if (Run(path).flicks != 1)
				{
					printf(
						"  %.0f mm in %.0f ms after %.3f s: %d\n", millimetres, time * 1000, begins, Run(path).flicks);
					return false;
				}
			}
		}
	}
	return true;
}

static bool Towards(float x, float y, float angle)
{
	StuntSwipe swipe;
	swipe.Begin(17, 850, 800);
	int seen = 0;
	const float all[] = {0.0f, 3.14159265f, -1.57079633f, 1.57079633f};
	for (int i = 0; i <= 4; ++i)
	{
		swipe.Update(850 + x * i / 4, 800 + y * i / 4, true, 1.0f / 60.0f);
		for (float a : all)
		{
			if (swipe.IsTowards(a, 0.78539816f))
			{
				seen += a == angle ? 1 : 100;
			}
		}
	}
	return seen == 1;
}

int main()
{
	Seen s = Run({{0, 850, 800}, {2, 850, 800}});
	Check("held still", s.flicks == 0, s);
	s = Run({{0, 850, 800}, {1.5f, 700, 800}});
	Check("slides slowly while drifting", s.flicks == 0, s);
	s = Run({{0, 850, 800}, {0.5f, 850, 800}, {0.9f, 885, 850}, {2, 830, 780}, {3, 850, 800}});
	Check("a thumb that shifts about", s.flicks == 0, s);
	s = Run({{0, 850, 800}, {0.08f, 850, 700}});
	Check("flick at once", s.flicks == 1, s);
	s = Run({{0, 850, 800}, {1.0f, 850, 800}, {1.1f, 850, 640}, {2, 850, 640}});
	Check("flick after holding", s.flicks == 1, s);
	s = Run({{0, 850, 800}, {1.5f, 800, 800}, {1.58f, 800, 700}, {2, 800, 700}});
	Check("flick after drifting and sliding", s.flicks == 1, s);
	s = Run({{0, 850, 800}, {0.1f, 850, 720}, {0.6f, 850, 720}, {0.7f, 850, 880}, {1, 850, 880}});
	Check("two flicks in one hold", s.flicks == 2, s);
	s = Run({{0, 850, 800}, {1.0f, 790, 800}, {1.08f, 790, 700}, {2, 790, 700}}, 1.0f / 60.0f, false);
	Check("a flick by a thumb that has slid off the button", s.flicks == 0, s);
	s = Run({{0, 850, 800}, {0.1f, 850, 700}}, 1.0f / 30.0f);
	Check("flick at 30 updates", s.flicks >= 1, s);
	// (121 mm of glass is 1000: the test phone's)
	Check("flicks of 6 to 25 mm in 60 to 200 ms, from rest at any moment", EveryFlickCountsOnce(1.0f), {});
	Check("the same by a thumb that has just come down", EveryFlickCountsOnce(0.0f), {});
	s = Run({{0, 850, 800}, {1, 850, 800}, {1.1f, 850, 680}, {1.2f, 850, 680}, {1.3f, 850, 800}, {2, 850, 800}});
	Check("a flick and the thumb's way back", s.flicks == 1, s);
	s = Run({{0, 850, 800}, {1, 850, 800}, {1.1f, 850, 700}, {1.3f, 850, 700}, {1.4f, 770, 700}, {2, 770, 700}});
	Check("up, and then to the left", s.flicks == 2 && s.angle > 3.0f, s);
	s = Run({{0, 850, 800}, {0.04f, 860, 806}, {0.08f, 850, 800}, {1, 850, 800}});
	Check("the wobble of a tap", s.flicks == 0, s);

	const struct
	{
		const char* name;
		float x, y, angle;
	} ways[] = {{"right", 60, 0, 0.0f}, {"left", -60, 0, 3.14159265f}, {"left and a little up", -60, -10, 3.14159265f},
		{"left and a little down", -60, 10, 3.14159265f}, {"up", 5, -100, -1.57079633f},
		{"down", -5, 100, 1.57079633f}};

	for (const auto& w : ways)
	{
		const bool ok = Towards(w.x, w.y, w.angle);
		printf("%s %s\n", ok ? "ok  " : "FAIL", w.name);
		s_failed += !ok;
	}
	return s_failed;
}
