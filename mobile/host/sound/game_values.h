// What the game has set: the game objects with their places and values, RTPCs, switches and states.
#pragma once
#include "library.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace sound
{
	struct Vector
	{
		float x = 0, y = 0, z = 0;

		Vector operator-(const Vector& other) const { return {x - other.x, y - other.y, z - other.z}; }

		float Dot(const Vector& other) const { return x * other.x + y * other.y + z * other.z; }

		Vector Cross(const Vector& other) const
		{
			return {y * other.z - z * other.y, z * other.x - x * other.z, x * other.y - y * other.x};
		}
	};

	// How much of an object's sound goes to an auxiliary bus. The game gives these as they are here (AkAuxSendValue).
	struct AuxiliarySend
	{
		Id bus;
		float level;
	};

	struct GameObject
	{
		Id id = 0;
		Vector position;
		uint32_t listeners = 1; // which of them hear it: a bit for each
		std::unordered_map<Id, float> rtpcs;
		std::unordered_map<Id, Id> switches; // the value of each group
		std::vector<AuxiliarySend> sends;
		float distanceScale = 1;              // with 2 it is heard twice as far away
		float obstruction = 0, occlusion = 0; // 0 to 1
	};

	// The ears of one player.
	struct Listener
	{
		Vector position, front{0, 0, 1}, top{0, 1, 0};
		bool isActive = true;
		bool isSpatial = true; // hears where a sound comes from
	};

	class GameValues
	{
	public:
		static const int kListeners = 8;

		explicit GameValues(const Library& library) : m_library(library) {}

		Listener listeners[kListeners];

		// Made when it isn't there yet; it stays for good. kAllObjects has values for all of them.
		GameObject& Object(Id id);

		void SetRtpc(Id rtpc, Id object, float value);
		void ResetRtpc(Id rtpc, Id object);
		float Rtpc(Id rtpc, const GameObject* object) const; // of the object, else of all, else the bank's own

		void SetState(Id group, Id state);
		void AdvanceStates(int frames);

		// What the states that are on now add to a property.
		float FromStates(const std::vector<StateUse>& uses, Property property) const;

		// Which value of a switch or state a container goes by now.
		Id ChoiceOf(const SwitchChoice& choice, const GameObject& object) const;

	private:
		struct State
		{
			Id from = 0, to = 0;
			float part = 1, step = 0; // how far it has gone from one to the other, and how much more each frame
		};

		float PropertyIn(const StateUse& use, Id state, Property property) const;

		const Library& m_library;
		std::unordered_map<Id, std::unique_ptr<GameObject>> m_objects;
		std::unordered_map<Id, float> m_rtpcs;  // for all objects
		std::unordered_map<Id, State> m_states; // by group
	};
} // namespace sound
