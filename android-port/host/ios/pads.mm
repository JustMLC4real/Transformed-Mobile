#include "apple.h"
#include "menu/pad_choice.h"
#include "pads.h"
#include "run.h"
#include <CoreHaptics/CoreHaptics.h>
#include <GameController/GameController.h>
#include <array>
#include <cmath>
#include <optional>
#include <sys/sysctl.h>
#include <thread>

namespace
{
	constexpr int kMost = 4;

	// ---- something that shakes, by Core Haptics

	class Motor
	{
	public:
		explicit Motor(CHHapticEngine* engine) : m_engine(engine)
		{
			m_engine.playsHapticsOnly = YES;
			__weak CHHapticEngine* const weakEngine = engine;
			m_engine.resetHandler = ^{ [weakEngine startAndReturnError:nil]; };
		}

		// From now on; 0 to 1.
		void Shake(float strength)
		{
			if (strength <= 0)
			{
				[m_player stopAtTime:0 error:nil];
				m_player = nil;
				return;
			}
			if (!m_player && !Start())
			{
				return;
			}
			CHHapticDynamicParameter* const its =
				[[CHHapticDynamicParameter alloc] initWithParameterID:CHHapticDynamicParameterIDHapticIntensityControl
																value:std::min(strength, 1.f)
														 relativeTime:0];
			[m_player sendParameters:@[ its ] atTime:0 error:nil];
		}

	private:
		// (again each time: iOS stops it while the app is away)
		bool Start()
		{
			constexpr double kLongest = 30; // seconds: what Core Haptics allows; then it begins again
			if (![m_engine startAndReturnError:nil])
			{
				return false;
			}
			CHHapticEventParameter* const strongest =
				[[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticIntensity value:1];
			CHHapticEvent* const event = [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
																	   parameters:@[ strongest ]
																	 relativeTime:0
																		 duration:kLongest];
			CHHapticPattern* const pattern = [[CHHapticPattern alloc] initWithEvents:@[ event ] parameters:@[] error:nil];
			m_player = [m_engine createAdvancedPlayerWithPattern:pattern error:nil];
			m_player.loopEnabled = YES;
			return [m_player startAtTime:0 error:nil];
		}

		CHHapticEngine* const m_engine;
		id<CHHapticAdvancedPatternPlayer> m_player;
	};

	// ---- the controllers

	struct Slot
	{
		GCController* controller; // nil when it has gone: it keeps its place, for when it comes back
		std::string key;
		std::optional<Motor> heavy, light;
	};

	std::array<Slot, kMost> g_slots;
	int g_last = 0; // the one that was used last
	std::function<void()> g_changed;
	std::string g_folder; // with the player's choices; nothing before the game starts

	std::string Text(NSString* text)
	{
		return text.UTF8String ?: "";
	}

	std::string KeyOf(GCController* controller)
	{
		return Text(controller.productCategory);
	}

	bool IsSony(const std::string& key)
	{
		return key.find("Dual") != std::string::npos;
	}

	// XInput's buttons in bits, in its order.
	int ButtonsOf(GCExtendedGamepad* pad)
	{
		GCControllerButtonInput* const buttons[] = {pad.dpad.up, pad.dpad.down, pad.dpad.left, pad.dpad.right, pad.buttonMenu,
			pad.buttonOptions, pad.leftThumbstickButton, pad.rightThumbstickButton, pad.leftShoulder, pad.rightShoulder, nil, nil,
			pad.buttonA, pad.buttonB, pad.buttonX, pad.buttonY};
		int bits = 0;
		for (size_t i = 0; i < std::size(buttons); ++i)
		{
			bits |= int(buttons[i].isPressed) << i;
		}
		return bits;
	}

	std::array<float, 6> AxesOf(GCExtendedGamepad* pad)
	{
		return {pad.leftTrigger.value, pad.rightTrigger.value, pad.leftThumbstick.xAxis.value, pad.leftThumbstick.yAxis.value,
			pad.rightThumbstick.xAxis.value, pad.rightThumbstick.yAxis.value};
	}

	void TellGame(int number)
	{
		if (g_folder.empty())
		{
			return;
		}
		GCExtendedGamepad* const pad = g_slots[size_t(number)].controller.extendedGamepad;
		const std::array<float, 6> axes = pad ? AxesOf(pad) : std::array<float, 6>{};
		HostPad(number, pad ? ButtonsOf(pad) : -1, axes.data());
	}

	void TellChoice(int number)
	{
		const Slot& slot = g_slots[size_t(number)];
		if (!g_folder.empty() && slot.controller)
		{
			HostPadButtons(number, menu::PadChoice(g_folder, slot.key, IsSony(slot.key)).ForGame().data());
			Log("pad %d is a %s with %d motors", number, slot.key.c_str(), int(slot.heavy.has_value()) + int(slot.light.has_value()));
		}
	}

	// The place it had, else a free one.
	int PlaceFor(const std::string& key)
	{
		for (const bool isSame : {true, false})
		{
			for (int i = 0; i < kMost; ++i)
			{
				const Slot& slot = g_slots[size_t(i)];
				if (!slot.controller && (!isSame || slot.key == key))
				{
					return i;
				}
			}
		}
		return -1;
	}

	void Changed()
	{
		if (g_changed)
		{
			g_changed();
		}
	}

	void Added(GCController* controller)
	{
		const std::string key = KeyOf(controller);
		const int number = controller.extendedGamepad ? PlaceFor(key) : -1;
		if (number < 0)
		{
			return;
		}
		Slot& slot = g_slots[size_t(number)];
		slot.controller = controller;
		slot.key = key;
		slot.heavy.reset();
		slot.light.reset();
		if (CHHapticEngine* const engine = [controller.haptics createEngineWithLocality:GCHapticsLocalityLeftHandle])
		{
			slot.heavy.emplace(engine);
		}
		if (CHHapticEngine* const engine = [controller.haptics createEngineWithLocality:GCHapticsLocalityRightHandle])
		{
			slot.light.emplace(engine);
		}
		// (what iOS itself does with the buttons in the middle would come between)
		GCExtendedGamepad* const pad = controller.extendedGamepad;
		pad.buttonMenu.preferredSystemGestureState = GCSystemGestureStateDisabled;
		pad.buttonOptions.preferredSystemGestureState = GCSystemGestureStateDisabled;
		pad.valueChangedHandler = ^(GCExtendedGamepad*, GCControllerElement*) {
			g_last = number;
			TellGame(number);
			Changed();
		};
		g_last = number;
		TellChoice(number);
		TellGame(number);
		Changed();
	}

	void Removed(GCController* controller)
	{
		for (int i = 0; i < kMost; ++i)
		{
			Slot& slot = g_slots[size_t(i)];
			if (slot.controller == controller)
			{
				slot.controller = nil;
				slot.heavy.reset();
				slot.light.reset();
				TellGame(i);
				Changed();
			}
		}
	}

	void ShakePad(Slot& slot, float heavy, float light)
	{
		if (slot.heavy)
		{
			slot.heavy->Shake(slot.light ? heavy : std::max(heavy, light));
		}
		if (slot.light)
		{
			slot.light->Shake(light);
		}
	}

	// ---- the device itself

	// An iPhone 7 has a motor, but no Core Haptics: there it gets a tap many times a second.
	bool HasOnlyTaps()
	{
		static const bool s_has = []
		{
			char machine[32] = "";
			size_t size = sizeof(machine) - 1;
			sysctlbyname("hw.machine", machine, &size, nullptr, 0);
			return !strncmp(machine, "iPhone9,", 8);
		}();
		return s_has;
	}

	constexpr float kTrial = .63f; // the strength of a tap or a trial at 100%

	void Tap(float strength)
	{
		static UIImpactFeedbackGenerator* const s_tapper =
			[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];
		[s_tapper impactOccurredWithIntensity:std::min(strength, 1.f)];
	}

	void KeepTapping(float strength)
	{
		constexpr double kEvery = .06; // seconds
		static NSTimer* s_timer;
		static float s_strength;
		s_strength = strength;
		if (strength <= 0)
		{
			[s_timer invalidate];
			s_timer = nil;
			return;
		}
		if (!s_timer)
		{
			void (^const tap)(NSTimer*) = ^(NSTimer*) { Tap(s_strength); };
			s_timer = [NSTimer scheduledTimerWithTimeInterval:kEvery repeats:YES block:tap];
			tap(s_timer);
		}
	}

	void ShakeDevice(float strength)
	{
		static std::optional<Motor> s_motor;
		if (HasOnlyTaps())
		{
			KeepTapping(strength);
			return;
		}
		if (!s_motor && CanDeviceShake())
		{
			s_motor.emplace([[CHHapticEngine alloc] initAndReturnError:nil]);
		}
		if (s_motor)
		{
			s_motor->Shake(strength);
		}
	}

	void After(double seconds, dispatch_block_t then)
	{
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(seconds * NSEC_PER_SEC)), dispatch_get_main_queue(), then);
	}
} // namespace

void WatchPads(std::function<void()> changed)
{
	const bool isFirst = !g_changed;
	g_changed = std::move(changed);
	if (!isFirst)
	{
		return;
	}
	NSNotificationCenter* const center = NSNotificationCenter.defaultCenter;
	[center addObserverForName:GCControllerDidConnectNotification
						object:nil
						 queue:NSOperationQueue.mainQueue
					usingBlock:^(NSNotification* told) { Added(told.object); }];
	[center addObserverForName:GCControllerDidDisconnectNotification
						object:nil
						 queue:NSOperationQueue.mainQueue
					usingBlock:^(NSNotification* told) { Removed(told.object); }];
	for (GCController* const controller in GCController.controllers)
	{
		Added(controller);
	}
}

menu::Pad PadNow()
{
	menu::Pad now;
	const Slot* slot = &g_slots[size_t(g_last)];
	for (const Slot& other : g_slots)
	{
		slot = slot->controller ? slot : &other;
	}
	GCExtendedGamepad* const pad = slot->controller.extendedGamepad;
	if (!pad)
	{
		return now;
	}
	now.isThere = true;
	now.key = slot->key;
	now.name = Text(slot->controller.vendorName ?: slot->controller.productCategory);
	now.isSony = IsSony(slot->key);
	now.canShake = slot->heavy.has_value();
	constexpr float kIsPressed = .6f;
	const std::array<float, 6> axes = AxesOf(pad);
	now.pressed = uint32_t(ButtonsOf(pad));
	for (int i = 0; i < 2; ++i)
	{
		now.pressed |= uint32_t(axes[size_t(i)] > kIsPressed) << (menu::PadChoice::kLeftTrigger + i);
	}
	for (int i = 0; i < 4; ++i)
	{
		const float value = axes[size_t(i + 2)];
		now.pressed |= uint32_t(-value > kIsPressed) << (menu::PadChoice::kSticks + 2 * i);
		now.pressed |= uint32_t(value > kIsPressed) << (menu::PadChoice::kSticks + 2 * i + 1);
	}
	return now;
}

void GivePadsToGame(const std::string& folder)
{
	g_folder = folder;
	WatchPads([] {});
	for (int i = 0; i < kMost; ++i)
	{
		if (g_slots[size_t(i)].controller)
		{
			TellChoice(i);
			TellGame(i);
		}
	}
	static bool s_isShaking;
	if (s_isShaking)
	{
		return;
	}
	s_isShaking = true;
	std::thread(
		[]
		{
			while (true)
			{
				const int shake = HostNextShake();
				const size_t number = size_t(shake >> 16);
				const float heavy = float(shake >> 8 & 0xFF) / 255, light = float(shake & 0xFF) / 255;
				dispatch_async(dispatch_get_main_queue(),
					^{ number < kMost ? ShakePad(g_slots[number], heavy, light) : ShakeDevice(std::max(heavy, light)); });
			}
		})
		.detach();
}

void TakePadsFromGame()
{
	g_folder.clear();
}

bool CanDeviceShake()
{
	return HasOnlyTaps() || CHHapticEngine.capabilitiesForHardware.supportsHaptics;
}

void TapDevice(int percent)
{
	if (percent > 0)
	{
		Tap(kTrial * float(percent) / 100);
	}
}

void TryDeviceShake(int percent)
{
	static int s_trials;
	const int its = ++s_trials;
	ShakeDevice(kTrial * float(percent) / 100);
	After(.25, ^{
		if (its == s_trials) // (else another one has begun meanwhile)
		{
			ShakeDevice(0);
		}
	});
}

void TryPadShake(int percent)
{
	const float strength = .5f * float(percent) / 100;
	for (Slot& slot : g_slots)
	{
		ShakePad(slot, strength, strength);
	}
	After(.6, ^{
		for (Slot& slot : g_slots)
		{
			ShakePad(slot, 0, 0);
		}
	});
}
