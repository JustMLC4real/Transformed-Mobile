// Checks the item button's swipe (TouchSwipe) on a device: prints each case and returns the number that failed.
#include <cstdio>
#include "../../Re-Transformed/recon/Libraries/Race/Source/TouchSwipe.h"
static int s_failed;

struct Seen
{
	int pressed, held, released, direction;
};

static Seen Run(float endX, float endY, int frames)
{
	TouchSwipe swipe;
	Seen seen = {};
	for (int i = 0; i < frames + 4; ++i)
	{
		const bool down = i < frames;
		const float part = down ? float(i + 1) / frames : 0.0f;
		swipe.Update(down, endX * part, endY * part, 1.0f / 60.0f);
		seen.pressed += swipe.m_pressed;
		seen.held += swipe.m_held;
		seen.released += swipe.m_released;
		if (swipe.m_pressed)
		{
			seen.direction = swipe.m_direction;
		}
	}
	return seen;
}

static void Check(const char* name, Seen s, int direction)
{
	const bool ok = s.pressed == 1 && s.released == 1 && s.held >= 1 && s.direction == direction;
	printf("%s %s (pressed %d, held %d, released %d, direction %d)\n", ok ? "ok  " : "FAIL", name, s.pressed, s.held,
		s.released, s.direction);
	s_failed += !ok;
}

int main()
{
	Check("tap", Run(5, 8, 5), TouchSwipe::kDirection_None);
	Check("one frame tap", Run(0, 0, 1), TouchSwipe::kDirection_None);
	Check("swipe up", Run(20, -200, 8), TouchSwipe::kDirection_Up);
	Check("swipe down", Run(-30, 200, 8), TouchSwipe::kDirection_Down);
	Check("short swipe up", Run(0, -30, 8), TouchSwipe::kDirection_Up);
	Check("short swipe down", Run(0, 30, 8), TouchSwipe::kDirection_Down);
	Check("wobbly tap", Run(0, 20, 8), TouchSwipe::kDirection_None);
	Check("more sideways than up", Run(20, -30, 8), TouchSwipe::kDirection_None);
	Check("sideways", Run(200, 20, 8), TouchSwipe::kDirection_None);
	Check("hold", Run(0, 0, 60), TouchSwipe::kDirection_None);
	{
		// a swipe down at 5 frames a second: the first two frames have hardly moved
		TouchSwipe slow;
		const float at[] = {0, 15, 60, 92};
		int direction = -1;
		for (float y : at)
		{
			slow.Update(true, 0, y, 0.2f);
			if (slow.m_pressed)
			{
				direction = slow.m_direction;
			}
		}
		const bool ok = direction == TouchSwipe::kDirection_Down;
		printf("%s swipe down in slow frames (direction %d)\n", ok ? "ok  " : "FAIL", direction);
		s_failed += !ok;
	}
	TouchSwipe idle;
	idle.Update(false, 0, 0, 0.1f);
	if (idle.m_pressed || idle.m_held || idle.m_released)
	{
		puts("FAIL idle");
		++s_failed;
	}
	else
	{
		puts("ok   idle");
	}
	return s_failed;
}
