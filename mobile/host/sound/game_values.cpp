#include "game_values.h"
#include <algorithm>

namespace sound
{
	GameObject& GameValues::Object(Id id)
	{
		std::unique_ptr<GameObject>& object = m_objects[id];
		if (!object)
		{
			object = std::make_unique<GameObject>();
			object->id = id;
		}
		return *object;
	}

	void GameValues::SetRtpc(Id rtpc, Id object, float value)
	{
		(object == kAllObjects ? m_rtpcs : Object(object).rtpcs)[rtpc] = value;
	}

	void GameValues::ResetRtpc(Id rtpc, Id object)
	{
		(object == kAllObjects ? m_rtpcs : Object(object).rtpcs).erase(rtpc);
	}

	float GameValues::Rtpc(Id rtpc, const GameObject* object) const
	{
		if (object)
		{
			const auto ofObject = object->rtpcs.find(rtpc);
			if (ofObject != object->rtpcs.end())
			{
				return ofObject->second;
			}
		}
		const auto ofAll = m_rtpcs.find(rtpc);
		if (ofAll != m_rtpcs.end())
		{
			return ofAll->second;
		}
		const auto standard = m_library.rtpcDefaults.find(rtpc);
		return standard == m_library.rtpcDefaults.end() ? 0 : standard->second;
	}

	void GameValues::SetState(Id group, Id newState)
	{
		State& state = m_states[group];
		if (state.to == newState)
		{
			return;
		}
		int milliseconds = 0;
		const auto change = m_library.stateChanges.find(group);
		if (change != m_library.stateChanges.end())
		{
			const auto between = change->second.betweenTwo.find({state.to, newState});
			milliseconds = between == change->second.betweenTwo.end() ? change->second.standard : between->second;
		}
		state.from = state.to;
		state.to = newState;
		state.part = milliseconds > 0 ? 0 : 1;
		state.step = milliseconds > 0 ? 1.0f / ToFrames(milliseconds) : 1;
	}

	void GameValues::AdvanceStates(int frames)
	{
		for (auto& entry : m_states)
		{
			State& state = entry.second;
			if (state.part < 1)
			{
				state.part = std::min(1.0f, state.part + state.step * frames);
			}
		}
	}

	float GameValues::PropertyIn(const StateUse& use, Id state, Property property) const
	{
		for (const StateUse::Settings& settings : use.settings)
		{
			if (settings.state == state)
			{
				const auto properties = m_library.stateProperties.find(settings.properties);
				if (properties != m_library.stateProperties.end())
				{
					return properties->second.Float(property);
				}
			}
		}
		return 0;
	}

	float GameValues::FromStates(const std::vector<StateUse>& uses, Property property) const
	{
		float sum = 0;
		for (const StateUse& use : uses)
		{
			const auto found = m_states.find(use.group);
			if (found == m_states.end())
			{
				continue;
			}
			const State& state = found->second;
			const float to = PropertyIn(use, state.to, property);
			if (state.part >= 1)
			{
				sum += to;
			}
			else
			{
				const float from = PropertyIn(use, state.from, property);
				sum += from + (to - from) * state.part;
			}
		}
		return sum;
	}

	Id GameValues::ChoiceOf(const SwitchChoice& choice, const GameObject& object) const
	{
		Id value = 0;
		if (choice.isByState)
		{
			const auto state = m_states.find(choice.group);
			value = state == m_states.end() ? 0 : state->second.to;
		}
		else
		{
			const auto ofObject = object.switches.find(choice.group);
			if (ofObject != object.switches.end())
			{
				value = ofObject->second;
			}
			else if (m_objects.count(kAllObjects))
			{
				const auto& ofAll = m_objects.at(kAllObjects)->switches;
				const auto found = ofAll.find(choice.group);
				value = found == ofAll.end() ? 0 : found->second;
			}
		}
		return value && choice.children.count(value) ? value : choice.standard;
	}
} // namespace sound
