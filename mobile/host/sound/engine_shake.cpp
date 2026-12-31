// What a controller feels: it shakes by events, as sounds are played. The events don't tell their strength; the bank
// does.
#include "engine.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	float Shake::StrengthOf(int motor, float seconds) const
	{
		if (motors[motor].points.empty())
		{
			return 0;
		}
		const float strength = motors[motor].RawAt(period > 0 ? fmodf(seconds, period) : 0);
		if (!isByEnvelope)
		{
			return strength;
		}
		if (seconds < attack)
		{
			return strength * seconds / attack;
		}
		if (seconds < attack + decay)
		{
			return strength * (1 + (sustainLevel - 1) * (seconds - attack) / decay);
		}
		const float left = Length() - seconds;
		return strength * sustainLevel * (left < release ? std::max(0.0f, left / release) : 1);
	}

	// What the stronger motor is growing to from there, or how strong it is when it is not.
	static float TopOf(const Shake& shake, float seconds, bool isEndless)
	{
		const float kLongest = 0.25f, kStep = float(kBufferFrames) / kSampleRate;
		float top = 0;
		for (float at = seconds; at < seconds + kLongest && (isEndless || at < shake.Length()); at += kStep)
		{
			const float strength = std::max(shake.StrengthOf(0, at), shake.StrengthOf(1, at));
			if (strength < top)
			{
				break;
			}
			top = strength;
		}
		return top;
	}

	void Engine::StartShaking(const Node& node, Playing& playing, float fade)
	{
		const auto shake = m_library.shakes.find(node.source.id);
		if (shake == m_library.shakes.end())
		{
			return;
		}
		m_shakings.push_back(std::unique_ptr<Shaking>(new Shaking{&node, &playing, &shake->second}));
		Shaking& shaking = *m_shakings.back();
		shaking.isEndless = node.properties.Has(kTimesToPlay) && !node.properties.Int(kTimesToPlay);
		if (fade > 0)
		{
			shaking.fade.FadeIn(fade);
		}
		++playing.holds;
	}

	void Engine::StopShaking(Shaking& shaking, float fade)
	{
		shaking.isStopping = true;
		shaking.fade.GoTo(0, fade);
	}

	// What shakes a controller at the same time is added up. It has no distance: it is the player's own car.
	void Engine::ShakeControllers()
	{
		for (Shaker& shaker : m_shakers)
		{
			shaker.strength = {};
		}
		for (size_t i = 0; i < m_shakings.size();)
		{
			Shaking& shaking = *m_shakings[i];
			const float seconds = float(shaking.played) / kSampleRate;
			const bool isOver = !shaking.isEndless && seconds >= shaking.shake->Length();
			if (isOver || (shaking.isStopping && shaking.fade.value <= 0))
			{
				Playing& playing = *shaking.playing;
				m_shakings.erase(m_shakings.begin() + i);
				Release(playing);
				continue;
			}
			++i;
			if (shaking.pauses)
			{
				continue;
			}
			for (Shaker& shaker : m_shakers)
			{
				if (shaker.isOn && shaking.playing->object->listeners >> shaker.listener & 1)
				{
					Strength& strength = shaker.strength;
					const float gain = shaking.fade.value;
					strength.heavy = std::min(1.0f, strength.heavy + gain * shaking.shake->StrengthOf(0, seconds));
					strength.light = std::min(1.0f, strength.light + gain * shaking.shake->StrengthOf(1, seconds));
					const float top = TopOf(*shaking.shake, seconds, shaking.isEndless);
					strength.top = std::min(1.0f, strength.top + gain * top);
				}
			}
			shaking.fade.Advance(kBufferFrames);
			shaking.played += kBufferFrames;
		}
	}
} // namespace sound
