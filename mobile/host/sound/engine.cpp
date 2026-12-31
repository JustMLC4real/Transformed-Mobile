#include "engine.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace sound
{
	Engine::Engine() : m_values(m_library), m_busVolumes(m_library, m_values), m_auxiliaryBuses(m_library) {}

	void Engine::SetLanguage(const char* name)
	{
		std::string lowerCase;
		for (const char* letter = name; *letter; ++letter)
		{
			lowerCase += char(tolower(*letter));
		}
		std::lock_guard<std::mutex> hold(m_lock);
		const auto found = m_library.languages.find(lowerCase);
		if (found != m_library.languages.end())
		{
			m_language = found->second;
		}
	}

	// ---- the game's calls

	void Engine::Do(std::function<void()> call)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_calls.push_back(std::move(call));
	}

	void Engine::Commit()
	{
		std::lock_guard<std::mutex> hold(m_lock);
		for (std::function<void()>& call : m_calls)
		{
			m_committedCalls.push_back(std::move(call));
		}
		m_calls.clear();
	}

	bool Engine::LoadBank(Id bank)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		const auto found = m_library.banks.find(bank);
		if (found == m_library.banks.end())
		{
			return false;
		}
		++found->second->timesLoaded;
		return true;
	}

	bool Engine::UnloadBank(Id bank)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		const auto found = m_library.banks.find(bank);
		if (found == m_library.banks.end())
		{
			return false;
		}
		if (found->second->timesLoaded)
		{
			--found->second->timesLoaded;
		}
		m_calls.push_back([this] { StopUnloaded(); });
		return true;
	}

	int Engine::TimesLoaded(Id bank) const
	{
		const auto found = m_library.banks.find(bank);
		return found == m_library.banks.end() ? -1 : found->second->timesLoaded;
	}

	void Engine::RegisterObject(Id id)
	{
		{
			std::lock_guard<std::mutex> hold(m_lock);
			m_registeredObjects.insert(id);
		}
		Do(
			[=]
			{
				GameObject& object = m_values.Object(id);
				const Vector position = object.position;
				object = GameObject();
				object.id = id;
				object.position = position;
			});
	}

	void Engine::UnregisterObject(Id object)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		m_registeredObjects.erase(object);
	}

	Id Engine::NewPlaying(Id event, Id object)
	{
		m_posted[++m_lastPlaying] = {event, object};
		return m_lastPlaying;
	}

	Id Engine::Post(Id event, Id object, uint32_t callbacks, uint64_t cookie)
	{
		Id id;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			const auto found = m_library.events.find(event);
			if (found == m_library.events.end())
			{
				return 0;
			}
			const std::vector<const Bank*>& banks = found->second.banks;
			const bool isLoaded =
				std::any_of(banks.begin(), banks.end(), [](const Bank* bank) { return bank->timesLoaded > 0; });
			if (!isLoaded || (object != kAllObjects && !m_registeredObjects.count(object)))
			{
				return 0;
			}
			id = NewPlaying(event, object);
		}
		Do(
			[=]
			{
				Playing& playing = Begin(id, event, object, callbacks, cookie);
				for (Id actionId : m_library.events[event].actions)
				{
					const auto action = m_library.actions.find(actionId);
					if (action != m_library.actions.end())
					{
						CarryOut(action->second, playing, false);
					}
				}
				Release(playing);
			});
		return id;
	}

	std::vector<Id> Engine::PlayingOn(Id object)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		std::vector<Id> playing;
		for (const auto& entry : m_posted)
		{
			if (entry.second.object == object)
			{
				playing.push_back(entry.first);
			}
		}
		return playing;
	}

	Id Engine::EventOf(Id playing)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		const auto found = m_posted.find(playing);
		return found == m_posted.end() ? 0 : found->second.event;
	}

	void Engine::StopObject(Id object, float fadeMilliseconds)
	{
		Do(
			[=]
			{
				StopWhere([=](const Playing& playing, const Node*)
					{ return object == kAllObjects || playing.object->id == object; }, fadeMilliseconds);
			});
	}

	void Engine::StopPlaying(Id id, float fadeMilliseconds)
	{
		Do([=] { StopWhere([=](const Playing& playing, const Node*) { return playing.id == id; }, fadeMilliseconds); });
	}

	void Engine::Seek(Id event, Id object, int milliseconds, float part)
	{
		Do(
			[=]
			{
				const auto isMeant = [=](const Playing& playing)
				{
					return playing.event == event && (object == kAllObjects || playing.object->id == object);
				};
				for (const std::unique_ptr<PlayingMusic>& music : m_music)
				{
					if (isMeant(*music->playing))
					{
						music->seekTo = milliseconds;
						music->seekToPart = part;
					}
				}
				for (const std::unique_ptr<Voice>& voice : m_voices)
				{
					if (!voice->music && isMeant(*voice->playing))
					{
						const Wave& wave = voice->reader.GetWave();
						voice->reader.Restart(milliseconds >= 0 ? uint32_t(uint64_t(milliseconds) * wave.rate / 1000)
																: uint32_t(part * wave.samples));
					}
				}
			});
	}

	Id Engine::OpenSequence(Id object, uint32_t callbacks, uint64_t cookie)
	{
		Id id;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			if (!m_registeredObjects.count(object))
			{
				return 0;
			}
			id = NewPlaying(0, object);
		}
		Do(
			[=]
			{
				Playing& playing = Begin(id, 0, object, callbacks, cookie);
				m_sequences[id] = std::unique_ptr<Sequence>(new Sequence{&playing});
			});
		return id;
	}

	void Engine::ActOnSequence(Id id, const std::function<void(Sequence&)>& act)
	{
		Do(
			[=]
			{
				const auto found = m_sequences.find(id);
				if (found != m_sequences.end())
				{
					act(*found->second);
				}
			});
	}

	void Engine::AddToSequence(Id id, Id node)
	{
		if (node)
		{
			ActOnSequence(id, [=](Sequence& sequence) { sequence.items.push_back(node); });
		}
	}

	void Engine::PlaySequence(Id id)
	{
		ActOnSequence(id,
			[=](Sequence& sequence)
			{
				sequence.isStarted = true;
				AdvanceSequence(sequence);
			});
	}

	void Engine::CloseSequence(Id id)
	{
		ActOnSequence(id,
			[=](Sequence& sequence)
			{
				sequence.isClosed = true;
				AdvanceSequence(sequence);
			});
	}

	Id Engine::ChooseDialogue(Id event, const Id* arguments, unsigned count)
	{
		std::lock_guard<std::mutex> hold(m_lock);
		const auto found = m_library.dialogues.find(event);
		return found == m_library.dialogues.end() ? 0 : found->second.Choose(arguments, count);
	}

	void Engine::SetRtpc(Id rtpc, Id object, float value)
	{
		Do([=] { m_values.SetRtpc(rtpc, object, value); });
	}

	void Engine::ResetRtpc(Id rtpc, Id object)
	{
		Do([=] { m_values.ResetRtpc(rtpc, object); });
	}

	void Engine::SetSwitch(Id group, Id value, Id object)
	{
		Do([=] { m_values.Object(object).switches[group] = value; });
	}

	void Engine::SetState(Id group, Id state)
	{
		Do([=] { m_values.SetState(group, state); });
	}

	void Engine::SetPosition(Id object, const Vector& position)
	{
		Do([=] { m_values.Object(object).position = position; });
	}

	void Engine::SetDistanceScale(Id object, float scale)
	{
		Do([=] { m_values.Object(object).distanceScale = scale; });
	}

	void Engine::SetBlocked(Id id, float obstruction, float occlusion)
	{
		Do(
			[=]
			{
				GameObject& object = m_values.Object(id);
				object.obstruction = obstruction;
				object.occlusion = occlusion;
			});
	}

	void Engine::SetSends(Id object, const std::vector<AuxiliarySend>& sends)
	{
		Do([=] { m_values.Object(object).sends = sends; });
	}

	void Engine::SetListenersOf(Id object, uint32_t listeners)
	{
		Do([=] { m_values.Object(object).listeners = listeners; });
	}

	void Engine::SetListener(int number, const Vector& position, const Vector& front, const Vector& top)
	{
		Do(
			[=]
			{
				Listener& listener = m_values.listeners[number];
				listener.position = position;
				listener.front = front;
				listener.top = top;
			});
	}

	void Engine::SetListenerActive(int listener, bool isActive)
	{
		Do([=] { m_values.listeners[listener].isActive = isActive; });
	}

	void Engine::SetListenerSpatial(int listener, bool isSpatial)
	{
		Do([=] { m_values.listeners[listener].isSpatial = isSpatial; });
	}

	void Engine::SetBusSpeakerVolume(Id id, float volume)
	{
		Do(
			[=]
			{
				if (Bus* const bus = m_library.FindBus(id))
				{
					bus->speakerVolume = volume;
				}
			});
	}

	void Engine::SetShaker(int player, bool isOn)
	{
		Do([=] { m_shakers[player].isOn = isOn; });
	}

	void Engine::SetShakerListener(int player, int listener)
	{
		Do([=] { m_shakers[player].listener = listener; });
	}

	// ---- what the game hears back

	bool Engine::TakeCallback(Callback& callback)
	{
		std::lock_guard<std::mutex> hold(m_callbackLock);
		if (m_callbacks.empty())
		{
			return false;
		}
		callback = m_callbacks.front();
		m_callbacks.pop_front();
		return true;
	}

	void Engine::ForgetCallbacks(uint64_t cookie, Id id)
	{
		std::lock_guard<std::mutex> hold(m_callbackLock);
		const auto isForgotten = [=](const Callback& callback)
		{
			return cookie ? callback.cookie == cookie : callback.playing == id;
		};
		m_callbacks.erase(std::remove_if(m_callbacks.begin(), m_callbacks.end(), isForgotten), m_callbacks.end());
		if (cookie)
		{
			m_silencedCookies.insert(cookie);
		}
		Do(
			[=]
			{
				for (const auto& entry : m_playing)
				{
					Playing& playing = *entry.second;
					if (cookie ? playing.cookie == cookie : playing.id == id)
					{
						playing.callbacks = 0;
					}
				}
				if (cookie)
				{
					std::lock_guard<std::mutex> holdAgain(m_callbackLock);
					m_silencedCookies.erase(cookie);
				}
			});
	}

	// timing: of the music, when it is about that.
	void Engine::Tell(const Playing& playing, Callback::Type type, const MusicTiming* timing)
	{
		if (!(playing.callbacks & type))
		{
			return;
		}
		Callback callback = {playing.cookie, type, playing.object->id, playing.id, playing.event, 0, 0, 0, 0};
		if (timing)
		{
			callback.beat = float(timing->Beat()) / 1000;
			callback.bar = float(timing->Bar()) / 1000;
			callback.grid = float(timing->Grid()) / 1000;
			callback.gridOffset = float(timing->gridOffset) / 1000;
		}
		std::lock_guard<std::mutex> hold(m_callbackLock);
		if (!m_silencedCookies.count(playing.cookie))
		{
			m_callbacks.push_back(callback);
		}
	}

	// ---- the life of a playing id

	Playing& Engine::Begin(Id id, Id event, Id object, uint32_t callbacks, uint64_t cookie)
	{
		std::unique_ptr<Playing>& playing = m_playing[id];
		playing.reset(new Playing{id, event, &m_values.Object(object), callbacks, cookie, 1});
		return *playing;
	}

	void Engine::Release(Playing& playing)
	{
		if (--playing.holds)
		{
			return;
		}
		const Id id = playing.id;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			m_posted.erase(id);
		}
		Tell(playing, Callback::kEndOfEvent);
		m_playing.erase(id);
	}

	// ---- a buffer

	// (By index: a playlist may add sounds and containers meanwhile.)
	void Engine::Render(float* out)
	{
		CarryOutCalls();
		std::fill(out, out + 2 * kBufferFrames, 0.0f);
		m_startedInBuffer = 0;
		CarryOutDelayedActions();
		m_values.AdvanceStates(kBufferFrames);
		UpdateBuses();
		for (size_t i = 0; i < m_containers.size(); ++i)
		{
			if (m_containers[i]->isFollowing && !m_containers[i]->isOver)
			{
				FollowSwitch(*m_containers[i]);
			}
		}
		for (size_t i = 0; i < m_music.size(); ++i)
		{
			StepMusic(*m_music[i]);
		}
		for (size_t i = 0; i < m_voices.size(); ++i)
		{
			Mix(*m_voices[i], out);
		}
		ShakeControllers();
		RemoveWhatIsOver();
		m_auxiliaryBuses.Process(out);
		m_statistics.peak = std::max(m_statistics.peak, m_limiter.Process(out));
		m_now += kBufferFrames;
		AdvanceMusicFades();
	}

	void Engine::CarryOutCalls()
	{
		std::vector<std::function<void()>> calls;
		{
			std::lock_guard<std::mutex> hold(m_lock);
			calls.swap(m_committedCalls);
		}
		for (const std::function<void()>& call : calls)
		{
			call();
		}
	}

	void Engine::CarryOutDelayedActions()
	{
		for (size_t i = 0; i < m_delayedActions.size();)
		{
			const DelayedAction delayed = m_delayedActions[i];
			if (delayed.at > m_now)
			{
				++i;
				continue;
			}
			m_delayedActions.erase(m_delayedActions.begin() + i);
			CarryOut(*delayed.action, *delayed.playing, true);
			Release(*delayed.playing);
		}
	}

	void Engine::UpdateBuses()
	{
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			if (voice->isHeard && !voice->isStopping)
			{
				m_busVolumes.CountSound(m_library.BusOf(voice->node));
			}
		}
		m_busVolumes.Update(m_now);
	}

	namespace
	{
		// Takes one out of a list whose order doesn't matter.
		template <class T>
		std::unique_ptr<T> TakeOut(std::vector<std::unique_ptr<T>>& list, size_t place)
		{
			std::unique_ptr<T> taken = std::move(list[place]);
			list[place] = std::move(list.back());
			list.pop_back();
			return taken;
		}
	} // namespace

	void Engine::RemoveWhatIsOver()
	{
		for (size_t i = 0; i < m_voices.size();)
		{
			if (m_voices[i]->isOver)
			{
				TakeOut(m_voices, i);
			}
			else
			{
				++i;
			}
		}
		for (size_t i = 0; i < m_containers.size();)
		{
			const ActiveContainer& container = *m_containers[i];
			if (container.isOver && !container.active)
			{
				if (container.holdsPlaying)
				{
					Release(*container.playing);
				}
				TakeOut(m_containers, i);
			}
			else
			{
				++i;
			}
		}
		for (size_t i = 0; i < m_music.size();)
		{
			const PlayingMusic& music = *m_music[i];
			// (a music switch goes on without music, until there is some for its value)
			const bool hasNothingLeft = music.isStarted && !music.segment && !music.isChanging && !music.source &&
										music.root->type != ObjectType::kMusicSwitch;
			if (!music.voices && (music.isStopping || hasNothingLeft))
			{
				Release(*TakeOut(m_music, i)->playing);
			}
			else
			{
				++i;
			}
		}
	}

	float Engine::Random(float from, float to)
	{
		return std::uniform_real_distribution<float>(from, to)(m_random);
	}

	std::vector<std::string> Engine::Describe() const
	{
		std::vector<std::string> lines;
		for (const std::unique_ptr<Voice>& voice : m_voices)
		{
			const Node& node = *voice->node;
			std::string path; // the types of the nodes, up to the root and its id
			for (const Node* above = &node; above; above = above->parent)
			{
				path += path.empty() ? "" : "<";
				path += std::to_string(int(above->type));
				if (!above->parent)
				{
					path += ":" + std::to_string(above->id);
				}
			}
			const Bus* const bus = m_library.BusOf(&node);
			char line[200];
			snprintf(line, sizeof(line),
				"event %u object %u source %u (%s) %.1f dB, bus %u %.1f dB, left %.3f right %.3f, wet %.3f, filter "
				"%.0f%s%s%s",
				voice->playing->event, voice->playing->object->id, node.type == ObjectType::kSound ? node.source.id : 0,
				path.c_str(), voice->loudness, bus ? bus->id : 0, m_busVolumes.VolumeOf(bus), voice->left, voice->right,
				voice->send, voice->filter.Amount(), voice->isHeard ? "" : ", not heard",
				voice->isStopping ? ", stopping" : "", voice->music ? ", music" : "");
			lines.push_back(line);
		}
		return lines;
	}
} // namespace sound
