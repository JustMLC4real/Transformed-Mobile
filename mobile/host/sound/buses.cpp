#include "buses.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	void BusVolumes::CountSound(const Bus* bus)
	{
		for (; bus; bus = bus->parent)
		{
			++m_sounds[bus];
		}
	}

	void BusVolumes::Update(int64_t now)
	{
		const Volumes ducked = UpdateDucking(now);
		m_sounds.clear();
		m_volumes.clear();
		for (const auto& entry : m_library.buses)
		{
			Bus& bus = *entry.second;
			bus.mute.Advance(kBufferFrames);
			float volume = OwnVolumeOf(bus);
			const auto ducking = ducked.find(&bus);
			if (ducking != ducked.end())
			{
				volume += ducking->second;
			}
			m_volumes[&bus] = volume + ToDecibels(bus.mute.value);
		}
	}

	std::vector<BusVolumes::Ducking>& BusVolumes::DuckingsOf(const Bus& bus)
	{
		std::vector<Ducking>& duckings = m_duckings[&bus];
		if (duckings.empty())
		{
			for (const Bus::Duck& duck : bus.ducks)
			{
				duckings.push_back({m_library.FindBus(duck.bus), &duck});
			}
		}
		return duckings;
	}

	// Gives how much each bus is made softer.
	BusVolumes::Volumes BusVolumes::UpdateDucking(int64_t now)
	{
		Volumes ducked;
		for (const auto& entry : m_library.buses)
		{
			const Bus& bus = *entry.second;
			if (bus.ducks.empty())
			{
				continue;
			}
			for (Ducking& ducking : DuckingsOf(bus))
			{
				if (!ducking.target)
				{
					continue;
				}
				if (m_sounds.count(&bus))
				{
					ducking.isOn = true;
					ducking.lastSound = now;
				}
				else if (now - ducking.lastSound > ToFrames(bus.duckRecovery))
				{
					ducking.isOn = false;
				}
				const float full = fabsf(ducking.duck->volume);
				const float fade = float(std::max(1, ducking.isOn ? ducking.duck->fadeOut : ducking.duck->fadeIn));
				const float step = full * kBufferFrames / ToFrames(fade);
				ducking.amount =
					ducking.isOn ? std::min(full, ducking.amount + step) : std::max(0.0f, ducking.amount - step);
				ducked[ducking.target] -= ducking.amount;
			}
		}
		return ducked;
	}

	// As the bank, the states and the RTPCs have it.
	float BusVolumes::OwnVolumeOf(const Bus& bus) const
	{
		float volume = bus.properties.Float(kBusVolume) + bus.properties.Float(kVolume) +
					   m_values.FromStates(bus.states, kBusVolume) + m_values.FromStates(bus.states, kVolume);
		for (const RtpcUse& use : bus.rtpcs)
		{
			if (use.target == kRtpcBusVolume || use.target == kRtpcVolume)
			{
				volume += use.curve.At(m_values.Rtpc(use.rtpc, nullptr));
			}
		}
		return volume;
	}

	float BusVolumes::VolumeOf(const Bus* bus) const
	{
		float volume = 0;
		for (; bus; bus = bus->parent)
		{
			const auto found = m_volumes.find(bus);
			volume += found == m_volumes.end() ? 0 : found->second;
		}
		return volume;
	}

	std::vector<float>& AuxiliaryBuses::InputOf(const Bus& bus)
	{
		Room& room = m_rooms[bus.id];
		if (room.in.empty())
		{
			room.in.assign(kBufferFrames, 0.0f);
			// Its first effect is the echo; the others aren't played.
			const auto effect = bus.effects.empty() ? m_library.effects.end() : m_library.effects.find(bus.effects[0]);
			if (effect != m_library.effects.end())
			{
				room.reverb = Reverb(effect->second);
			}
		}
		return room.in;
	}

	void AuxiliaryBuses::Process(float* out)
	{
		for (auto& entry : m_rooms)
		{
			Room& room = entry.second;
			room.reverb.Process(room.in, out);
			std::fill(room.in.begin(), room.in.end(), 0.0f);
		}
	}
} // namespace sound
