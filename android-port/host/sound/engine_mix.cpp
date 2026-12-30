// One sound: how loud, from which side, how high and how dull; and into the mix.
#include "engine.h"
#include <algorithm>
#include <cmath>

namespace sound
{
	namespace
	{
		const float kSquareRootOf2 = 1.41421356f;

		// Divides a sound over left and right so that it is as loud on every side. side: -1 is left, 1 is right.
		void AddPanned(float gain, float side, float& left, float& right)
		{
			left += gain * sqrtf((1 - side) / 2);
			right += gain * sqrtf((1 + side) / 2);
		}

		// From which side a listener hears what is in this direction, so far away.
		float SideOf(const Listener& listener, const Vector& direction, float distance)
		{
			if (!listener.isSpatial || distance <= 0.001f)
			{
				return 0;
			}
			const Vector right = listener.top.Cross(listener.front);
			const float length = sqrtf(right.Dot(right));
			return length > 0 ? right.Dot(direction) / (length * distance) : 0;
		}

		// How many samples of the wave go by in each frame.
		double StepOf(const Wave& wave, float pitch)
		{
			const float kCentsPerOctave = 1200, kFurthest = 4 * kCentsPerOctave;
			return double(wave.rate) / kSampleRate *
				   pow(2.0, std::clamp(pitch, -kFurthest, kFurthest) / kCentsPerOctave);
		}
	} // namespace

	void Engine::Mix(Voice& voice, float* out)
	{
		const PlayingMusic* const music = voice.music;
		const Bus* const bus = m_library.BusOf(voice.node);
		const int64_t clock = music ? music->clock : m_now;
		const bool isPausedItself =
			music ? music->pauses && music->pause.value <= 0 : voice.pauses && voice.pause.value <= 0;
		if (voice.isOver || isPausedItself)
		{
			return;
		}
		if (voice.isStopping && voice.fade.value <= 0)
		{
			Finish(voice, m_now);
			return;
		}
		if (voice.start >= clock + kBufferFrames || (!music && IsBusPaused(bus)))
		{
			return;
		}

		const Settings settings = SettingsOf(voice);
		Heard heard = settings.place->is3d && settings.place->isAtObject ? HearInSpace(settings, *voice.playing->object)
																		 : HearFlat(settings);
		const Wave& wave = voice.reader.GetWave();
		ApplyFades(voice, settings.gain, wave.channels, heard);
		const bool isHeard = voice.loudness > m_library.threshold;
		const double step = StepOf(wave, settings.pitch);
		if (!music && !GoOn(voice, *settings.threshold, isHeard, step))
		{
			return;
		}
		voice.isHeard = isHeard;
		Play(voice, settings, heard, step, clock, out);
	}

	void Engine::Play(
		Voice& voice, const Settings& settings, const Heard& heard, double step, int64_t clock, float* out)
	{
		const unsigned channels = voice.reader.GetWave().channels;
		// Where in the buffer it begins and ends, if it does so in this one.
		const int first = int(std::max<int64_t>(0, voice.start - clock));
		const int last =
			voice.stop < clock + kBufferFrames ? int(std::max<int64_t>(0, voice.stop - clock)) : kBufferFrames;
		bool isAtEnd = false;
		const int frames = first < last ? voice.reader.Read(step, last - first, m_samples, isAtEnd) : 0;
		voice.filter.Process(m_samples, frames, channels, heard.lowPass);
		if (voice.isNew)
		{
			voice.left = heard.left;
			voice.right = heard.right;
			voice.send = heard.send;
			voice.isNew = false;
		}
		AddToMix(voice, heard, frames, out + first * 2);
		if (settings.sends->usesSends && heard.send > 0.0005f)
		{
			AddToSends(voice, heard, first, frames);
		}
		voice.left = heard.left;
		voice.right = heard.right;
		voice.send = heard.send;
		if (isAtEnd || voice.stop <= clock + kBufferFrames)
		{
			Finish(voice, m_now + first + frames);
		}
	}

	bool Engine::IsBusPaused(const Bus* bus)
	{
		for (; bus; bus = bus->parent)
		{
			if (bus->isPaused)
			{
				return true;
			}
		}
		return false;
	}

	// ---- what the nodes say

	Engine::Settings Engine::SettingsOf(const Voice& voice) const
	{
		const GameObject& object = *voice.playing->object;
		Settings settings;
		settings.volume = voice.volume;
		settings.pitch = voice.pitch;
		settings.lowPass = voice.lowPass;
		const Node* child = nullptr;
		for (const Node* node = voice.node; node; child = node, node = node->parent)
		{
			const Properties& properties = node->properties;
			settings.volume += properties.Float(kVolume) + m_values.FromStates(node->states, kVolume);
			settings.pitch += properties.Float(kPitch) + m_values.FromStates(node->states, kPitch);
			settings.lowPass += properties.Float(kLowPass) + m_values.FromStates(node->states, kLowPass);
			settings.sendVolume += properties.Float(kSendVolume);
			settings.volume += properties.Float(kOutputVolume);
			if (properties.Has(kPan))
			{
				settings.pan += properties.Float(kPan);
				settings.isPanned = true;
			}
			AddRtpcs(settings, node->rtpcs, object);
			if (node->type == ObjectType::kBlendContainer && child)
			{
				AddLayers(settings, *node, *child, object);
			}

			const bool isRoot = !node->parent;
			if (!settings.place && (node->hasOwnPlace || isRoot))
			{
				settings.place = node;
			}
			if (!settings.sends && (node->hasOwnSends || isRoot))
			{
				settings.sends = node;
			}
			if (!settings.threshold && (node->hasOwnThreshold || isRoot))
			{
				settings.threshold = node;
			}
		}
		settings.volume += m_busVolumes.VolumeOf(m_library.BusOf(voice.node));
		return settings;
	}

	void Engine::AddRtpcs(Settings& settings, const std::vector<RtpcUse>& uses, const GameObject& object) const
	{
		for (const RtpcUse& use : uses)
		{
			const float value = use.curve.At(m_values.Rtpc(use.rtpc, &object));
			switch (use.target)
			{
			case kRtpcVolume:
			case kRtpcOutputVolume:
				settings.volume += value;
				break;
			case kRtpcPitch:
				settings.pitch += value;
				break;
			case kRtpcLowPass:
				settings.lowPass += value;
				break;
			case kRtpcPan:
				settings.pan += value;
				settings.isPanned = true;
				break;
			}
		}
	}

	// Of a blend container, for the one of its children that the sound is under.
	void Engine::AddLayers(Settings& settings, const Node& container, const Node& child, const GameObject& object) const
	{
		for (const BlendLayer& layer : container.layers)
		{
			const auto curve = layer.children.find(child.id);
			if (curve == layer.children.end())
			{
				continue;
			}
			if (!curve->second.points.empty())
			{
				settings.gain *= std::clamp(curve->second.RawAt(m_values.Rtpc(layer.rtpc, &object)), 0.0f, 1.0f);
			}
			AddRtpcs(settings, layer.rtpcs, object);
		}
	}

	// ---- how it is heard

	// Without a place: menus, voices, music.
	Engine::Heard Engine::HearFlat(const Settings& settings) const
	{
		Heard heard;
		heard.volume = settings.volume;
		heard.lowPass = settings.lowPass;
		heard.send = ToGain(settings.volume + settings.sendVolume);
		const float side = settings.isPanned ? std::clamp(settings.pan / 100, -1.0f, 1.0f) : 0;
		AddPanned(ToGain(settings.volume), side, heard.left, heard.right);
		return heard;
	}

	// By all listeners of the object together. In a race with several players each has one.
	Engine::Heard Engine::HearInSpace(const Settings& settings, const GameObject& object) const
	{
		static const Attenuation kNone;
		const auto found = m_library.attenuations.find(settings.place->attenuation);
		const Attenuation& attenuation = found == m_library.attenuations.end() ? kNone : found->second;

		const BlockedCurves &obstruction = m_library.obstruction, &occlusion = m_library.occlusion;
		const float obstructed = object.obstruction * 100, occluded = object.occlusion * 100;
		const float blockedVolume = obstruction.volume.At(obstructed) + occlusion.volume.At(occluded);
		const float blockedLowPass = obstruction.lowPass.At(obstructed) + occlusion.lowPass.At(occluded);

		Heard heard;
		heard.volume = -200;
		float lowPass = 0;
		for (int i = 0; i < GameValues::kListeners; ++i)
		{
			const Listener& listener = m_values.listeners[i];
			if (!(object.listeners >> i & 1) || !listener.isActive)
			{
				continue;
			}
			const Vector direction = object.position - listener.position;
			const float distance = sqrtf(direction.Dot(direction));
			const float scaled = distance / std::max(0.001f, object.distanceScale);

			const float volume = settings.volume + blockedVolume + attenuation.At(Attenuation::kDistanceVolume, scaled);
			if (volume > heard.volume)
			{
				heard.volume = volume;
				lowPass = blockedLowPass + attenuation.At(Attenuation::kDistanceLowPass, scaled);
			}
			const float spread = std::clamp(attenuation.At(Attenuation::kSpread, scaled) / 100, 0.0f, 1.0f);
			const float side = SideOf(listener, direction, distance) * (1 - spread);
			AddPanned(ToGain(volume), std::clamp(side, -1.0f, 1.0f), heard.left, heard.right);
			const float send = settings.volume + settings.sendVolume + blockedVolume +
							   attenuation.At(Attenuation::kDistanceSendVolume, scaled);
			heard.send = std::max(heard.send, ToGain(send));
		}
		heard.lowPass = settings.lowPass + lowPass;
		return heard;
	}

	// Its own fades and those of the music that it is in. gain: from the blend containers.
	void Engine::ApplyFades(Voice& voice, float gain, unsigned channels, Heard& heard)
	{
		const PlayingMusic* const music = voice.music;
		const float ofMusic = music ? music->fade.value * music->pause.value * voice.segment->fade.value : 1;
		const float fade = gain * voice.fade.Advance(kBufferFrames) * voice.pause.Advance(kBufferFrames) * ofMusic;
		voice.loudness = heard.volume + ToDecibels(gain);
		if (channels == 2)
		{
			// (a sound with two channels is there on both sides already: in the middle it is as loud as it was made)
			const float most = ToGain(heard.volume);
			heard.left = std::min(heard.left * kSquareRootOf2, most) * fade;
			heard.right = std::min(heard.right * kSquareRootOf2, most) * fade;
			heard.send *= fade * 0.7f;
		}
		else
		{
			heard.left *= fade;
			heard.right *= fade;
			heard.send *= fade;
		}
	}

	// ---- sounds that are too soft to hear

	// What such a sound does is set in the bank: it stops, it plays all the same, or it costs nothing until it can be
	// heard again. false: it isn't to be mixed. (Not for music, which must stay in time.)
	bool Engine::GoOn(Voice& voice, const Node& rules, bool isHeard, double step)
	{
		if (!isHeard && rules.belowThreshold == BelowThreshold::kStop)
		{
			// With the playlist that it is from, which would otherwise go through all its sounds for ever.
			for (ActiveContainer* container = voice.container; container && !container->isFollowing;
				container = container->parent)
			{
				container->isOver = true;
			}
			Finish(voice, m_now);
			return false;
		}
		voice.isWaiting = false;
		if (rules.belowThreshold != BelowThreshold::kPlayUnheard || voice.isHeard)
		{
			return true;
		}
		if (!isHeard && !voice.isStopping)
		{
			voice.isWaiting = true;
			voice.isNew = false;
			if (rules.comeBack == ComeBack::kWhereItWouldBe)
			{
				voice.samplesUnheard += step * kBufferFrames;
				if (voice.reader.IsOverAfter(voice.samplesUnheard))
				{
					Finish(voice, m_now);
				}
			}
			return false;
		}
		if (isHeard && !voice.isNew)
		{
			if (rules.comeBack == ComeBack::kFromStart)
			{
				voice.reader.Seek(0);
			}
			else if (rules.comeBack == ComeBack::kWhereItWouldBe)
			{
				voice.reader.SkipAhead(voice.samplesUnheard);
			}
			voice.samplesUnheard = 0;
		}
		return true;
	}

	// ---- into the mix

	// Goes from the gains of the last buffer to those of this one, so that no step is heard.
	void Engine::AddToMix(const Voice& voice, const Heard& heard, int frames, float* out) const
	{
		const float left = voice.left, right = voice.right;
		const float leftStep = (heard.left - left) / kBufferFrames, rightStep = (heard.right - right) / kBufferFrames;
		if (voice.reader.GetWave().channels == 1)
		{
			for (int i = 0; i < frames; ++i)
			{
				out[i * 2] += m_samples[i] * (left + leftStep * i);
				out[i * 2 + 1] += m_samples[i] * (right + rightStep * i);
			}
		}
		else
		{
			for (int i = 0; i < frames; ++i)
			{
				out[i * 2] += m_samples[i * 2] * (left + leftStep * i);
				out[i * 2 + 1] += m_samples[i * 2 + 1] * (right + rightStep * i);
			}
		}
	}

	// To the auxiliary buses that the game has given the object, for an echo.
	void Engine::AddToSends(const Voice& voice, const Heard& heard, int first, int frames)
	{
		for (const AuxiliarySend& send : voice.playing->object->sends)
		{
			const Bus* const bus = m_library.FindBus(send.bus);
			if (!bus || send.level <= 0)
			{
				continue;
			}
			float* const to = m_auxiliaryBuses.InputOf(*bus).data() + first;
			const float level = send.level * bus->speakerVolume * ToGain(m_busVolumes.VolumeOf(bus));
			const float gain = voice.send * level, step = (heard.send - voice.send) * level / kBufferFrames;
			if (voice.reader.GetWave().channels == 1)
			{
				for (int i = 0; i < frames; ++i)
				{
					to[i] += m_samples[i] * (gain + step * i);
				}
			}
			else
			{
				for (int i = 0; i < frames; ++i)
				{
					to[i] += (m_samples[i * 2] + m_samples[i * 2 + 1]) * 0.5f * (gain + step * i);
				}
			}
		}
	}
} // namespace sound
