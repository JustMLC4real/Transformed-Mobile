// How loud each bus is at this moment, and the auxiliary buses with their echoes.
#pragma once
#include "game_values.h"
#include "library.h"
#include "reverb.h"
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

namespace sound
{
	class BusVolumes
	{
	public:
		BusVolumes(const Library& library, const GameValues& values) : m_library(library), m_values(values) {}

		// Before each buffer: a call for the bus of every sound that is heard, and then the update.
		void CountSound(const Bus* bus);
		void Update(int64_t now); // in frames

		// Of this bus and all those above it, in decibels.
		float VolumeOf(const Bus* bus) const;

	private:
		// One bus making another softer.
		struct Ducking
		{
			const Bus* target;
			const Bus::Duck* duck;
			float amount = 0; // decibels
			int64_t lastSound = 0;
			bool isOn = false;
		};

		using Volumes = std::unordered_map<const Bus*, float>;

		std::vector<Ducking>& DuckingsOf(const Bus& bus);
		Volumes UpdateDucking(int64_t now);
		float OwnVolumeOf(const Bus& bus) const;

		const Library& m_library;
		const GameValues& m_values;
		std::unordered_map<const Bus*, int> m_sounds; // that play on it or on one below it
		std::unordered_map<const Bus*, std::vector<Ducking>> m_duckings;
		Volumes m_volumes;
	};

	class AuxiliaryBuses
	{
	public:
		explicit AuxiliaryBuses(const Library& library) : m_library(library) {}

		// What is sent to this bus in this buffer: one channel, to be added to.
		std::vector<float>& InputOf(const Bus& bus);

		// Adds the echoes to the mix.
		void Process(float* out);

	private:
		struct Room
		{
			std::vector<float> in;
			Reverb reverb;
		};

		const Library& m_library;
		std::map<Id, Room> m_rooms;
	};
} // namespace sound
