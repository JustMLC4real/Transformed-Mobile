// What the player presses: fingers, keys and pads, as Windows tells a game about them.
//
// The app calls HostTouch, HostKey and HostPad (GameActivity, through app/game_screen.cpp). Fingers reach the game as a
// message with a handle, with which it fetches them; the keys and pads it reads itself, each frame.
#include "run.h"
#include "next_game.h"
#include "user.h"
#include "windows/pad_buttons.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <stdlib.h>
#include <unistd.h>

namespace
{
	const u32 kDeviceChange = 0x219, kDevicesChanged = 7; // WM_DEVICECHANGE, DBT_DEVNODES_CHANGED
	const u32 kTouch = 0x240;                             // WM_TOUCH

	// ---- fingers

	const int kMostFingers = 10;

	// Windows' flags of a finger: TOUCHEVENTF_MOVE, _UP and _INRANGE
	const u32 kMoves = 1;
	const u32 kGoesUp = 4;
	const u32 kTouches = 8;

	// TOUCHINPUT
	struct Finger
	{
		i32 x, y; // in hundredths of a pixel
		Handle source;
		u32 id, flags, mask, time;
		u64 extra;
		u32 width, height;
	};

	static_assert(sizeof(Finger) == 48, "as the game has it");

	bool GoesUp(const Finger& finger)
	{
		return (finger.flags & kGoesUp) != 0;
	}

	struct Fingers
	{
		int count;
		Finger fingers[kMostFingers];
	};

	// The last changes, one after the other in a ring: long enough for the game to fetch each in time. A handle tells
	// the place in the ring.
	const u32 kKeptChanges = 64;
	const Handle kFirstTouchHandle = 0x30000, kTouchHandleStep = 16;
	Fingers g_changes[kKeptChanges];
	u32 g_nextChange;

	int U_GetTouchInputInfo(Handle handle, u32 count, Finger* out, i32)
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		const Fingers& change = g_changes[handle / kTouchHandleStep % kKeptChanges];
		if (handle < kFirstTouchHandle || int(count) > change.count)
		{
			return 0;
		}
		memcpy(out, change.fingers, count * sizeof(Finger));
		return 1;
	}

	int U_CloseTouchInputHandle()
	{
		return 1;
	}

	int U_RegisterTouchWindow()
	{
		return 1;
	}

	// Keeps a change in the ring, and posts the message with which the game fetches it.
	void PostChange(const Finger* fingers, int count)
	{
		Handle handle;
		{
			std::lock_guard<std::mutex> hold(g_userLock);
			const u32 place = g_nextChange++ % kKeptChanges;
			Fingers& change = g_changes[place];
			change.count = count;
			std::copy(fingers, fingers + count, change.fingers);
			handle = kFirstTouchHandle + place * kTouchHandleStep;
		}
		HostPostMessage(kTouch, u32(count), i64(handle));
	}

	// The change in which only the first of the fingers that go up does so: the others of them still touch.
	void PostFirstLift(const Finger* fingers, int count)
	{
		Finger change[kMostFingers];
		bool isOneUp = false;
		for (int i = 0; i < count; ++i)
		{
			change[i] = fingers[i];
			if (GoesUp(change[i]))
			{
				if (isOneUp)
				{
					change[i].flags = kMoves | kTouches;
				}
				isOneUp = true;
			}
		}
		PostChange(change, count);
	}

	// ---- keys

	const int kKeys = 256;
	const u8 kDown = 0x80;
	u8 g_keys[kKeys]; // by DirectInput's number

	void h_KeyState(u8* out)
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		memcpy(out, g_keys, sizeof g_keys);
	}

	// ---- pads

	const int kPads = 4;
	const u32 kNoSuchPad = 1167; // ERROR_DEVICE_NOT_CONNECTED

	// XINPUT_STATE
	struct PadState
	{
		u32 packet; // goes up with every change
		u16 buttons;
		u8 leftTrigger, rightTrigger;
		int16_t leftX, leftY, rightX, rightY;
	};

	static_assert(sizeof(PadState) == 16, "as the game has it");

	struct Pad
	{
		PadValues values;
		PadButtons choice;
		u32 changes;
		bool isThere;
		u16 pressed; // since the game last read it: also what went down and up again in between

		// What was held while the game went from driving to a menu, or back, is not a press there.
		bool wasDriving;
		u16 given; // to the game, the last time
		u16 heldOver;
	};

	Pad g_pads[kPads];

	// The player drives: the game says so with each update that it reads the pads for it.
	const double kDrivesOn = 0.3; // seconds after the last time
	double g_drivesAt = -1;
	bool g_isOtherStyle; // of the two layouts in the game's options

	void h_PadDrives(int isOtherStyle)
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		g_drivesAt = Seconds();
		g_isOtherStyle = isOtherStyle != 0;
	}

	int16_t StickValue(float part)
	{
		return int16_t(part < -1 ? -32767 : part > 1 ? 32767 : part * 32767);
	}

	u8 TriggerValue(float part)
	{
		return u8(part < 0 ? 0 : part > 1 ? 255 : part * 255);
	}

	bool IsPadLogged()
	{
		static const bool s_isLogged = getenv("SASRT_PADLOG") != nullptr;
		return s_isLogged;
	}

	PadValues ValuesForGame(Pad& pad)
	{
		PadValues values = pad.values;
		values.buttons |= pad.pressed;
		pad.pressed = 0;
		const bool isDriving = g_drivesAt >= 0 && Seconds() - g_drivesAt < kDrivesOn;
		if (isDriving)
		{
			values = pad.choice.Apply(values, g_isOtherStyle);
		}
		if (isDriving != pad.wasDriving)
		{
			pad.wasDriving = isDriving;
			pad.heldOver = values.buttons & ~pad.given;
		}
		pad.heldOver &= values.buttons;
		values.buttons &= ~pad.heldOver;
		if (IsPadLogged() && values.buttons != pad.given)
		{
			Log("pad gives %x to %s", values.buttons, isDriving ? "the race" : "the menu");
		}
		pad.given = values.buttons;
		return values;
	}

	u32 U_XInputGetState(u32 number, PadState* out)
	{
		static u32 asked; // a bit for each pad
		if (number < kPads && !(asked >> number & 1))
		{
			asked |= 1u << number;
			Log("pad %u is read", number);
		}
		std::lock_guard<std::mutex> hold(g_userLock);
		if (number >= kPads || !g_pads[number].isThere)
		{
			return kNoSuchPad;
		}
		Pad& pad = g_pads[number];
		const PadValues values = ValuesForGame(pad);
		*out = {pad.changes, values.buttons, TriggerValue(values.triggers[0]), TriggerValue(values.triggers[1]),
			StickValue(values.sticks[0]), StickValue(values.sticks[1]), StickValue(values.sticks[2]),
			StickValue(values.sticks[3])};
		return 0;
	}

	int h_PadThere(u32 number)
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		return number < kPads && g_pads[number].isThere;
	}

	std::atomic<bool> g_isPadUsed;

	void h_PadUsed(int isUsed)
	{
		g_isPadUsed = isUsed != 0;
	}

	// XINPUT_VIBRATION
	struct PadMotors
	{
		u16 heavy, light;
	};

	// (The game only stops them with this; it shakes a pad by events of its sound.)
	u32 U_XInputSetState(u32 number, const PadMotors* motors)
	{
		if (number >= kPads || !h_PadThere(number))
		{
			return kNoSuchPad;
		}
		const float heavy = motors->heavy / 65535.0f, light = motors->light / 65535.0f;
		HostShake(int(number), heavy, light, std::max(heavy, light));
		return 0;
	}

	const Export input[] = {
		USER_EXPORT(GetTouchInputInfo),
		USER_EXPORT(CloseTouchInputHandle),
		USER_EXPORT(RegisterTouchWindow),
		{"h_KeyState", (void*)&h_KeyState},
		USER_EXPORT(XInputGetState),
		USER_EXPORT(XInputSetState),
		{"h_PadThere", (void*)&h_PadThere},
		{"h_PadDrives", (void*)&h_PadDrives},
		{"h_PadUsed", (void*)&h_PadUsed},
	};
	EXPORTS(input);
} // namespace

namespace
{
	std::mutex g_shakeLock;
	std::condition_variable g_shakeChanged;
	const int kDevice = kPads; // the phone or tablet itself, after the pads (GamePads.java)
	const int kShakers = kPads + 1;
	int g_shakesWanted[kShakers], g_shakesTold[kShakers]; // the heavy motor << 8 | the light one

	std::atomic<bool> g_hasShares; // they were read since the game started
	std::atomic<float> g_padShare, g_deviceShare;

	// what the player made of a strength in the launcher, in percent (Options.java)
	float ShareFrom(const char* variable, float otherwise)
	{
		const char* const percent = getenv(variable);
		return percent != nullptr ? float(atof(percent)) / 100 : otherwise;
	}

	// In steps: each other one takes a message to the motors, and nobody feels the difference. A phone starts its motor
	// anew for each, so it gets fewer.
	int ShakeLevel(int shaker, float strength)
	{
		const int steps = shaker == kDevice ? 8 : 31;
		return int(lroundf(std::clamp(strength, 0.0f, 1.0f) * float(steps))) * 255 / steps;
	}

	void Shake(int shaker, float heavy, float light)
	{
		const int wanted = ShakeLevel(shaker, heavy) << 8 | ShakeLevel(shaker, light);
		{
			std::lock_guard<std::mutex> hold(g_shakeLock);
			if (g_shakesWanted[shaker] == wanted)
			{
				return;
			}
			g_shakesWanted[shaker] = wanted;
		}
		g_shakeChanged.notify_one();
	}
} // namespace

// The first player feels it in the device itself while playing by touch: not on PC or iOS, and off in the launcher as
// wanted. A hit grows to its full strength in steps of a hundredth of a second. Android passed most of those over, the
// strongest too, as each came before the motor had begun with the one before; so the device gets the top
// of it at once.
void HostShake(int number, float heavy, float light, float top)
{
	if (!g_hasShares.exchange(true))
	{
		g_padShare = ShareFrom("SASRT_SHAKE", 1);
		g_deviceShare = ShareFrom("SASRT_SHAKEDEVICE", 0);
	}
	const bool isByTouch = number == 0 && !g_isPadUsed;
	const float padShare = isByTouch ? 0 : g_padShare.load();
	Shake(number, heavy * padShare, light * padShare);
	if (number == 0)
	{
		const float deviceShare = isByTouch ? g_deviceShare.load() : 0;
		Shake(kDevice, top * deviceShare, 0);
	}
}

int HostNextShake()
{
	usleep(16000); // a frame: what changes meanwhile goes to the pad as one message
	std::unique_lock<std::mutex> hold(g_shakeLock);
	while (true)
	{
		for (int i = 0; i < kShakers; ++i)
		{
			if (g_shakesTold[i] != g_shakesWanted[i])
			{
				g_shakesTold[i] = g_shakesWanted[i];
				static bool s_hasShaken;
				if (IsPadLogged() || !s_hasShaken)
				{
					s_hasShaken = true; // (the first time always: whether the game asks for it at all)
					Log("%s %d shakes: %d %d", i == kDevice ? "device" : "pad", i, g_shakesTold[i] >> 8,
						g_shakesTold[i] & 0xff);
				}
				return i << 16 | g_shakesTold[i];
			}
		}
		g_shakeChanged.wait(hold);
	}
}

void HostTouch(const int* idXYFlags, int count)
{
	count = std::min(count, kMostFingers);
	Finger fingers[kMostFingers];
	for (int i = 0; i < count; ++i)
	{
		const int* const values = idXYFlags + i * 4;
		Finger& finger = fingers[i];
		finger = {};
		finger.id = u32(values[0]);
		finger.x = values[1] * 100;
		finger.y = values[2] * 100;
		finger.source = 1;
		finger.flags = u32(values[3]);
		finger.time = MessageTime();
	}

	// Each finger that goes up gets a change of its own. Of the touches that end in one change the game ends only every
	// other one: it puts the last touch it holds in the place of the one that ended, and does not look at that place
	// again for the same change (SlTouchPad_Platform::UpdateTouchDatabase). A touch that is passed over stays held
	// with no finger down, and Android calls all fingers off in one go when it takes the screen for itself.
	for (int goingUp = int(std::count_if(fingers, fingers + count, GoesUp)); goingUp > 1; --goingUp)
	{
		PostFirstLift(fingers, count);
		Finger* const lifted = std::find_if(fingers, fingers + count, GoesUp);
		std::copy(lifted + 1, fingers + count, lifted);
		--count;
	}
	PostChange(fingers, count);
}

void HostKey(int scanCode, bool isDown)
{
	std::lock_guard<std::mutex> hold(g_userLock);
	g_keys[scanCode & (kKeys - 1)] = isDown ? kDown : 0;
}

void HostPad(int number, int buttons, const float* triggersAndSticks)
{
	if (number < 0 || number >= kPads)
	{
		return;
	}
	const bool isThere = buttons >= 0;
	bool wasThere;
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		wasThere = g_pads[number].isThere;
		g_pads[number].isThere = isThere;
	}
	if (wasThere != isThere)
	{
		Log("pad %d %s", number, isThere ? "there" : "gone");
		HostPostMessage(kDeviceChange, kDevicesChanged, 0);
	}

	if (!isThere)
	{
		buttons = 0;
	}
	const float* const values = triggersAndSticks;
	if (IsPadLogged())
	{
		Log("pad %d: buttons %x, %.2f %.2f, %.2f %.2f %.2f %.2f", number, buttons, values[0], values[1], values[2],
			values[3], values[4], values[5]);
	}

	std::lock_guard<std::mutex> hold(g_userLock);
	Pad& pad = g_pads[number];
	pad.pressed |= u16(buttons);
	pad.values.buttons = u16(buttons);
	std::copy(values, values + 2, pad.values.triggers);
	std::copy(values + 2, values + 6, pad.values.sticks);
	++pad.changes;
}

void HostPadButtons(int number, const int* buttons)
{
	if (number >= 0 && number < kPads)
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		g_pads[number].choice.Choose(buttons);
	}
}

void ForgetInput()
{
	{
		std::lock_guard<std::mutex> hold(g_userLock);
		g_drivesAt = -1;
		g_isOtherStyle = false;
	}
	g_isPadUsed = false;
	g_hasShares = false;
	for (int shaker = 0; shaker < kShakers; ++shaker)
	{
		Shake(shaker, 0, 0);
	}
}
