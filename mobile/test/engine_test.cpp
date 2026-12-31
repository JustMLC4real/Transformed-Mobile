// Runs the sound engine by a list of orders and writes what it would play; for sound_test.py. Nothing is heard.
//
// usage: engine_test <the game's program> <folder of the packages> <out.wav> <orders...>
// SPOKEN=Spa: with the commentator in Spanish
//
// The orders, with names as the game has them, or #number:
//   load <bank>|all          rtpc <name> <value>        state <group> <state>     switch <group> <value>
//   post <event>             seek <event> <milliseconds>                          stop
//   object <number>          the one that the following orders are about; at first 1
//   at <x> <y> <z>           where the object is; the listener stays at 0 0 0
//   send <bus> <level>       how much of the object goes to an auxiliary bus
//   shaker                   a controller that shakes; at the end is told how strong its motors went, when that changed
//   wait <milliseconds>      plays so long
//   say <dialogue> <argument> <times>    a line of the commentator, and tells how often it was heard
//   every                    plays each event for a moment, and tells of which nothing is heard
//   cut                      stops each event before it could be heard, in each of the ways that the game can
#include "../host/sound/engine.h"
#include "sound_files.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

using sound::Id;

namespace
{
	const uint32_t kAllCallbacks = sound::Callback::kAllMusic | sound::Callback::kEndOfEvent;
	const Id kObjectForAll = 5; // on which every and cut post

	class EngineTest
	{
	public:
		EngineTest(const char* program, const std::string& folder)
		{
			sound::Library& library = m_engine.GetLibrary();
			UseCodebooksOf(program, library);
			const auto begin = Clock::now();
			const bool isSpanish = getenv("SPOKEN") && !strcmp(getenv("SPOKEN"), "Spa");
			const char* const spoken = isSpanish ? "StreamsSpa.pck" : "StreamsEng.pck";
			for (const char* package : {spoken, "StreamsMulti.pck", "SoundBanks.pck"})
			{
				printf("%s %d\n", package, library.AddPackage(folder + "/" + package));
			}
			library.Link();
			m_engine.SetLanguage(isSpanish ? "Spanish(Spain)" : "English(US)");
			printf("%zu nodes %zu events %zu buses %zu banks %zu media %zu streams %zu dialogues, %d not understood, "
				   "language %u, threshold %g, %.0f ms\n",
				library.nodes.size(), library.events.size(), library.buses.size(), library.banks.size(),
				library.bankMedia.size(), library.packageMedia.size(), library.dialogues.size(), library.misreadObjects,
				m_engine.Language(), library.threshold, MillisecondsSince(begin));
			for (Id id : library.firstMisread)
			{
				printf("  not understood: %u\n", id);
			}
			m_engine.RegisterObject(m_object);
		}

		void Run(char** orders, char** end)
		{
			const std::map<std::string, void (EngineTest::*)()> kOrders = {
				{"load", &EngineTest::Load},
				{"rtpc", &EngineTest::SetRtpc},
				{"state", &EngineTest::SetState},
				{"switch", &EngineTest::SetSwitch},
				{"post", &EngineTest::Post},
				{"seek", &EngineTest::Seek},
				{"stop", &EngineTest::Stop},
				{"object", &EngineTest::TakeObject},
				{"at", &EngineTest::SetPosition},
				{"send", &EngineTest::Send},
				{"shaker", &EngineTest::UseShaker},
				{"wait", &EngineTest::Wait},
				{"say", &EngineTest::Say},
				{"every", &EngineTest::PlayEveryEvent},
				{"cut", &EngineTest::CutEveryEvent},
			};
			m_next = orders;
			m_end = end;
			while (m_next < m_end)
			{
				const char* const name = Word();
				const auto order = kOrders.find(name);
				if (order == kOrders.end())
				{
					printf("no such order: %s\n", name);
					exit(1);
				}
				(this->*order->second)();
			}
		}

		void Finish(const char* path) const
		{
			if (!m_shaking.empty())
			{
				printf("shaking: %s\n", m_shaking.c_str());
			}
			printf("%d buffers, %.3f ms each (10.7 ms of sound), at most %u voices\n", m_buffers,
				m_spent / std::max(1, m_buffers), m_engine.m_statistics.mostAtOnce);
			WriteWave(path, m_samples, 2, sound::kSampleRate);
		}

	private:
		using Clock = std::chrono::steady_clock;

		static double MillisecondsSince(Clock::time_point begin)
		{
			return std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
		}

		// ---- the words of an order

		const char* Word() { return m_next < m_end ? *m_next++ : ""; }

		float Number() { return float(atof(Word())); }

		static Id Named(const char* name)
		{
			return *name == '#' ? Id(strtoul(name + 1, nullptr, 10)) : sound::Hash(name);
		}

		Id Named() { return Named(Word()); }

		// ---- the orders

		void Load()
		{
			const char* const name = Word();
			if (strcmp(name, "all"))
			{
				printf("bank %s: %d\n", name, m_engine.LoadBank(Named(name)));
				return;
			}
			int count = 0;
			for (const auto& bank : m_engine.GetLibrary().banks)
			{
				count += m_engine.LoadBank(bank.first);
			}
			printf("%d banks\n", count);
		}

		void SetRtpc()
		{
			const Id rtpc = Named();
			m_engine.SetRtpc(rtpc, sound::kAllObjects, Number());
		}

		void SetState()
		{
			const Id group = Named();
			m_engine.SetState(group, Named());
		}

		void SetSwitch()
		{
			const Id group = Named();
			m_engine.SetSwitch(group, Named(), m_object);
		}

		void Post()
		{
			const char* const event = Word();
			printf("post %s: %u\n", event, m_engine.Post(Named(event), m_object, kAllCallbacks, 7));
		}

		void Seek()
		{
			const Id event = Named();
			m_engine.Seek(event, m_object, atoi(Word()), -1);
		}

		void Stop() { m_engine.StopObject(m_object); }

		void TakeObject()
		{
			m_object = Id(atoi(Word()));
			m_engine.RegisterObject(m_object);
		}

		void SetPosition()
		{
			sound::Vector position;
			position.x = Number();
			position.y = Number();
			position.z = Number();
			m_engine.SetPosition(m_object, position);
		}

		void Send()
		{
			const Id bus = Named();
			m_engine.SetSends(m_object, {{bus, Number()}});
		}

		void UseShaker() { m_engine.SetShaker(0, true); }

		// In hundredths, at most ten times a second.
		void NoteShaking()
		{
			const sound::Engine::Strength strength = m_engine.ShakingOf(0);
			char text[60];
			snprintf(text, sizeof(text), "%.0f %.0f", strength.heavy * 100, strength.light * 100);
			if (text != m_lastShaking && m_engine.Now() >= m_nextNote)
			{
				m_lastShaking = text;
				m_nextNote = m_engine.Now() + sound::ToFrames(100);
				snprintf(text, sizeof(text), "%s%.2f s %s", m_shaking.empty() ? "" : ", ",
					m_engine.Now() / double(sound::kSampleRate), m_lastShaking.c_str());
				m_shaking += text;
			}
		}

		void Wait()
		{
			const int64_t end = m_engine.Now() + sound::ToFrames(atoi(Word()));
			const size_t first = m_samples.size();
			double sum = 0;
			int peak = 0;
			while (m_engine.Now() < end)
			{
				const auto begin = Clock::now();
				MakeBuffer();
				m_spent += MillisecondsSince(begin);
				NoteShaking();
				++m_buffers;
				for (float sample : m_buffer)
				{
					const int whole = int(sample * 32767);
					m_samples.push_back(int16_t(whole));
					sum += sample * sample;
					peak = std::max(peak, abs(whole));
				}
			}
			int ends = 0, beats = 0;
			sound::Callback callback;
			while (m_engine.TakeCallback(callback))
			{
				++(callback.type == sound::Callback::kEndOfEvent ? ends : beats);
			}
			const double level = 10 * log10(sum / std::max<size_t>(1, m_samples.size() - first) + 1e-12);
			printf("  at %.1f s: level %.1f dB, highest %.1f dB, %zu voices, %d ends and %d beats told, %u missing\n",
				m_engine.Now() / double(sound::kSampleRate), level, 20 * log10(peak / 32767.0 + 1e-6),
				m_engine.Voices(), ends, beats, m_engine.m_statistics.notFound);
		}

		void MakeBuffer()
		{
			m_engine.Commit();
			m_engine.Render(m_buffer);
		}

		void Say()
		{
			const int kBuffersEach = 200; // 2.1 seconds
			const Id event = Named(), argument = Named();
			const int times = atoi(Word());
			int heard = 0;
			for (int i = 0; i < times; ++i)
			{
				const Id sequence = m_engine.OpenSequence(m_object, 0, 0);
				m_engine.AddToSequence(sequence, m_engine.ChooseDialogue(event, &argument, 1));
				m_engine.PlaySequence(sequence);
				m_engine.CloseSequence(sequence);
				float peak = 0;
				for (int buffer = 0; buffer < kBuffersEach; ++buffer)
				{
					MakeBuffer();
					for (float sample : m_buffer)
					{
						peak = std::max(peak, fabsf(sample));
					}
				}
				heard += peak > 0;
			}
			printf("said: %d of %d times\n", heard, times);
		}

		// ---- all events

		bool Plays(const sound::Event& event)
		{
			const auto isPlay = [&](Id action)
			{
				return m_engine.GetLibrary().actions.at(action).type == sound::ActionType::kPlay;
			};
			return std::any_of(event.actions.begin(), event.actions.end(), isPlay);
		}

		void PlayEveryEvent()
		{
			const int kBuffersEach = 150; // 1.6 seconds
			int heard = 0, silent = 0, refused = 0;
			for (const auto& event : m_engine.GetLibrary().events)
			{
				if (!Plays(event.second))
				{
					continue;
				}
				m_engine.RegisterObject(kObjectForAll);
				const unsigned startedBefore = m_engine.m_statistics.started;
				if (!m_engine.Post(event.first, kObjectForAll, sound::Callback::kEndOfEvent, 0))
				{
					++refused;
					continue;
				}
				float peak = 0;
				for (int i = 0; i < kBuffersEach; ++i)
				{
					MakeBuffer();
					for (float sample : m_buffer)
					{
						peak = std::max(peak, fabsf(sample));
					}
				}
				const bool startsNothing = m_engine.m_statistics.started == startedBefore;
				if (startsNothing || peak == 0)
				{
					++silent;
					printf("  event %u: %s\n", event.first, startsNothing ? "starts nothing" : "not heard");
				}
				else
				{
					++heard;
				}
				m_engine.StopObject(kObjectForAll);
				for (int i = 0; i < 4; ++i)
				{
					MakeBuffer();
				}
			}
			printf("every event: %d heard, %d silent, %d refused; %zu voices left, %u missing\n", heard, silent,
				refused, m_engine.Voices(), m_engine.m_statistics.notFound);
		}

		void CutEveryEvent()
		{
			int posts = 0;
			for (int way = 0; way < 3; ++way)
			{
				for (const auto& event : m_engine.GetLibrary().events)
				{
					m_engine.RegisterObject(kObjectForAll);
					const Id playing = m_engine.Post(event.first, kObjectForAll, sound::Callback::kEndOfEvent, 0);
					if (!playing)
					{
						continue;
					}
					++posts;
					Cut(way, event.first, playing);
					m_engine.UnregisterObject(kObjectForAll);
					m_engine.Commit();
					for (int i = 0; i < 3; ++i)
					{
						m_engine.Render(m_buffer);
					}
					sound::Callback callback;
					while (m_engine.TakeCallback(callback))
					{
					}
				}
			}
			printf("cut: %d posts, %zu voices left\n", posts, m_engine.Voices());
		}

		void Cut(int way, Id event, Id playing)
		{
			switch (way)
			{
			case 0:
				m_engine.StopObject(kObjectForAll);
				break;
			case 1:
				m_engine.StopPlaying(playing, 100);
				break;
			case 2:
				m_engine.Post(event, kObjectForAll, sound::Callback::kEndOfEvent, 0);
				MakeBuffer();
				m_engine.StopObject(sound::kAllObjects, 50);
				m_engine.StopObject(kObjectForAll);
				break;
			}
		}

		std::string m_shaking, m_lastShaking = "0 0";
		int64_t m_nextNote = 0;
		sound::Engine m_engine;
		Id m_object = 1;
		char **m_next = nullptr, **m_end = nullptr; // the words that are left
		float m_buffer[2 * sound::kBufferFrames];
		std::vector<int16_t> m_samples; // everything of all waits
		double m_spent = 0;             // on the buffers of the waits, in milliseconds
		int m_buffers = 0;
	};
} // namespace

int main(int count, char** arguments)
{
	if (count < 4)
	{
		printf("usage: engine_test <the game's program> <folder of the packages> <out.wav> <orders...>\n");
		return 1;
	}
	EngineTest test(arguments[1], arguments[2]);
	test.Run(arguments + 4, arguments + count);
	test.Finish(arguments[3]);
}
