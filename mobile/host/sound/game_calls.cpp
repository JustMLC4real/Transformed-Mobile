// The functions by which the game makes its sound (h_Snd...: guest/include/AK turns its calls to Wwise into these), and
// the thread that plays it.
//
// SASRT_SOUND in the environment, for tests:
//   null   everything runs, but nothing is played
//   mute   the same, with the device's output open and given silence
//   file   as null, and written to sound.raw next to the log (48000 Hz, stereo, 16 bits)
// SASRT_SOUNDLIST: the log tells every ten seconds what plays, and which banks come and go; when it is "all", also each
// event and value that the game gives, by their numbers (h_SndHash of the name), and what plays twice a second.
#include "guest.h"
#include "next_game.h"
#include "run.h"
#include "threads.h"
#include "codebooks_file.h"
#include "engine.h"
#include "game_sound.h"
#include "output.h"
#include "windows/mods.h"
#include <atomic>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <pthread.h>
#include <unistd.h>

namespace
{
	sound::Engine* g_engine; // null: the game hasn't started it
	std::atomic<bool> g_isWanted;
	pthread_t g_thread;
	std::vector<u8> g_codebooks;
	std::mutex g_packagesLock; // none is added while a buffer is being made

	// (SASRT_SOUNDLIST)
	bool TellsAll()
	{
		static const bool s_tellsAll = !strcmp(getenv("SASRT_SOUNDLIST") ? getenv("SASRT_SOUNDLIST") : "", "all");
		return s_tellsAll;
	}

	// ---- the thread

	// Every ten seconds in the log, how it goes.
	class Report
	{
	public:
		void AddBuffer(double seconds)
		{
			m_seconds += seconds;
			++m_buffers;
		}

		bool IsDue() const { return Seconds() > m_due; }

		void Write(const sound::Output& output)
		{
			sound::Engine::Statistics& statistics = g_engine->m_statistics;
			Log("sound: %zu voices, %u started, %u not found, %.2f ms a buffer of 10.7, highest %.2f, %d gaps",
				g_engine->Voices(), statistics.started, statistics.notFound, m_seconds * 1000 / std::max(1, m_buffers),
				statistics.peak, output.Gaps());
			if (getenv("SASRT_SOUNDLIST"))
			{
				std::lock_guard<std::mutex> hold(g_packagesLock);
				for (const std::string& line : g_engine->Describe())
				{
					Log("  %s", line.c_str());
				}
			}
			statistics.peak = 0;
			m_seconds = 0;
			m_buffers = 0;
			m_due = Seconds() + (TellsAll() ? kOftener : kEvery);
		}

	private:
		static constexpr double kEvery = 10, kOftener = .5;

		double m_due = Seconds() + (TellsAll() ? kOftener : kEvery);
		double m_seconds = 0; // spent on the buffers since the last time
		int m_buffers = 0;
	};

	void MakeBuffer(float* out)
	{
		{
			std::lock_guard<std::mutex> hold(g_packagesLock);
			g_engine->Render(out);
			for (int player = 0; player < sound::Engine::kPlayers; ++player)
			{
				const sound::Engine::Strength strength = g_engine->ShakingOf(player);
				HostShake(player, strength.heavy, strength.light, strength.top);
			}
		}
		AddSoundOfMovie(out);
	}

	void* PlaySound(void*)
	{
		NameThread("sound");
		SetThreadNice(ThreadNumber(), -16);
		const char* const setting = getenv("SASRT_SOUND");
		const std::string to = setting ? setting : "";
		FILE* const file = to == "file" ? fopen((g_gameFolder + "/sound.raw").c_str(), "wb") : nullptr;
		sound::Output output;
		output.Start(to.empty() || to == "mute", file, 0.5);
		Report report;
		while (g_isWanted)
		{
			if (!HostInFront())
			{
				output.Close();
				for (int player = 0; player < sound::Engine::kPlayers; ++player)
				{
					HostShake(player, 0, 0, 0);
				}
				usleep(30000);
				continue;
			}
			output.KeepOpen();
			float samples[2 * sound::kBufferFrames];
			const double begin = Seconds();
			MakeBuffer(samples);
			report.AddBuffer(Seconds() - begin);
			if (to == "mute")
			{
				memset(samples, 0, sizeof(samples));
			}
			output.Write(samples);
			if (report.IsDue())
			{
				report.Write(output);
				if (file)
				{
					fflush(file);
				}
			}
		}
		output.Close();
		return nullptr;
	}

	// ---- starting, packages and banks

	u32 h_SndHash(const char* name)
	{
		return name ? sound::Hash(name) : 0;
	}

	int h_SndStart()
	{
		StartSound();
		return 1;
	}

	// Speech in Japanese, as in the PlayStation 3 version. There is none in the PC version; a mod can bring it.
	const char* const kJapaneseSpeech = "sound/streamsjpn.pck";

	std::string PathOfPackage(const char* name)
	{
		std::string lowerCase = name;
		std::transform(lowerCase.begin(), lowerCase.end(), lowerCase.begin(), [](unsigned char c) { return tolower(c); });
		const std::string inMods = PathInMods("sound/" + lowerCase);
		return inMods.empty() ? HostPath((std::string("Data\\sound\\") + name).c_str(), false) : inMods;
	}

	// What a mod has goes before what the game has, and the library keeps what it had first.
	void AddPackagesOfMods(sound::Library& library)
	{
		if (!library.packageMedia.empty() || !library.banks.empty())
		{
			return; // they are there already, or it is too late for them
		}
		for (const std::string& path : SoundPackagesOfMods())
		{
			Log("sound package %s: %s", path.c_str(), library.AddPackage(path) ? "there" : "not a package");
		}
	}

	int h_SndPackage(const char* name)
	{
		if (!g_engine)
		{
			return 0;
		}
		if (!strncmp(name, "Streams", 7) && access(PathOfPackage(name).c_str(), R_OK))
		{
			// Speech in a language whose file the player hasn't copied.
			Log("sound package %s: not there, the English one instead", name);
			name = "StreamsEng.pck";
		}
		std::lock_guard<std::mutex> hold(g_packagesLock);
		sound::Library& library = g_engine->GetLibrary();
		AddPackagesOfMods(library);
		const bool isThere = library.AddPackage(PathOfPackage(name));
		library.Link();
		Log("sound package %s: %s; %zu objects, %zu streams, %d not understood", name, isThere ? "there" : "not there",
			library.nodes.size(), library.packageMedia.size(), library.misreadObjects);
		return isThere;
	}

	void h_SndLanguage(const char* name)
	{
		if (g_engine)
		{
			// (that speech is in the place of the English)
			g_engine->SetLanguage(PathInMods(kJapaneseSpeech).empty() ? name : "English(US)");
		}
	}

	// Gives what Wwise would (AKRESULT).
	int h_SndBank(u32 id, int isLoaded)
	{
		enum Result
		{
			kSuccess = 1,
			kFail = 2,
			kFileNotFound = 66,
			kBankAlreadyLoaded = 69
		};

		if (!g_engine)
		{
			return kFail;
		}
		if (g_engine->GetLibrary().banks.empty())
		{
			return kSuccess; // without the sound files the game runs in silence
		}
		const int timesLoaded = g_engine->TimesLoaded(id);
		if (timesLoaded < 0)
		{
			Log("sound: bank %u is not there", id);
			return kFileNotFound;
		}
		if (isLoaded && timesLoaded)
		{
			return kBankAlreadyLoaded;
		}
		if (getenv("SASRT_SOUNDLIST"))
		{
			Log("sound: bank %u %s", id, isLoaded ? "loaded" : "unloaded");
		}
		return (isLoaded ? g_engine->LoadBank(id) : g_engine->UnloadBank(id)) ? kSuccess : kFail;
	}

	// ---- events

	void h_SndCommit()
	{
		if (g_engine)
		{
			g_engine->Commit();
		}
	}

	int h_SndTake(sound::Callback* callback)
	{
		return g_engine && g_engine->TakeCallback(*callback);
	}

	void h_SndForget(u64 cookie, u32 playing)
	{
		if (g_engine)
		{
			g_engine->ForgetCallbacks(cookie, playing);
		}
	}

	void LogRefused(u32 event, u32 object)
	{
		const int kMost = 200;
		static int s_logged;
		if (s_logged++ > kMost)
		{
			return;
		}
		const auto& events = g_engine->GetLibrary().events;
		const auto found = events.find(event);
		std::string banks;
		if (found != events.end())
		{
			for (const sound::Bank* bank : found->second.banks)
			{
				banks += " " + std::to_string(bank->id) + (bank->timesLoaded ? "+" : "-");
			}
		}
		Log("sound: event %u on %u refused; %s%s", event, object, found == events.end() ? "unknown" : "banks",
			banks.c_str());
	}

	u32 h_SndPost(u32 event, u32 object, u32 callbacks, u64 cookie)
	{
		if (!g_engine)
		{
			return 0;
		}
		const u32 playing = g_engine->Post(event, object, callbacks, cookie);
		if (TellsAll())
		{
			Log("sound: event %u on %u: %u", event, object, playing);
		}
		if (!playing)
		{
			LogRefused(event, object);
		}
		return playing;
	}

	// Writes the playing ids of an object, as many as there is room for; gives how many there are.
	int h_SndPlaying(u32 object, u32* ids, int room)
	{
		if (!g_engine)
		{
			return 0;
		}
		const std::vector<u32> playing = g_engine->PlayingOn(object);
		for (int i = 0; ids && i < room && i < int(playing.size()); ++i)
		{
			ids[i] = playing[i];
		}
		return int(playing.size());
	}

	u32 h_SndEventOf(u32 playing)
	{
		return g_engine ? g_engine->EventOf(playing) : 0;
	}

	void h_SndStop(u32 object)
	{
		if (g_engine)
		{
			g_engine->StopObject(object);
		}
	}

	void h_SndStopPlay(u32 playing, int fadeMilliseconds)
	{
		if (g_engine)
		{
			g_engine->StopPlaying(playing, float(fadeMilliseconds));
		}
	}

	void h_SndSeek(u32 event, u32 object, int milliseconds, float part)
	{
		if (g_engine)
		{
			g_engine->Seek(event, object, milliseconds, part);
		}
	}

	u32 h_SndSequence(u32 object, u32 callbacks, u64 cookie)
	{
		return g_engine ? g_engine->OpenSequence(object, callbacks, cookie) : 0;
	}

	void h_SndSequenceAdd(u32 sequence, u32 node)
	{
		if (g_engine)
		{
			g_engine->AddToSequence(sequence, node);
		}
	}

	void h_SndSequencePlay(u32 sequence)
	{
		if (g_engine)
		{
			g_engine->PlaySequence(sequence);
		}
	}

	void h_SndSequenceClose(u32 sequence)
	{
		if (g_engine)
		{
			g_engine->CloseSequence(sequence);
		}
	}

	u32 h_SndDialogue(u32 event, const u32* arguments, u32 count)
	{
		return g_engine ? g_engine->ChooseDialogue(event, arguments, count) : 0;
	}

	// ---- values

	void h_SndRtpc(u32 rtpc, u32 object, float value, int isReset)
	{
		if (!g_engine)
		{
			return;
		}
		if (TellsAll())
		{
			Log("sound: value %u on %u: %.3f", rtpc, object, value);
		}
		if (isReset)
		{
			g_engine->ResetRtpc(rtpc, object);
		}
		else
		{
			g_engine->SetRtpc(rtpc, object, value);
		}
	}

	void h_SndSwitch(u32 group, u32 value, u32 object)
	{
		if (g_engine)
		{
			g_engine->SetSwitch(group, value, object);
		}
	}

	void h_SndState(u32 group, u32 state)
	{
		if (TellsAll())
		{
			Log("sound: state %u is %u", group, state);
		}
		if (g_engine)
		{
			g_engine->SetState(group, state);
		}
	}

	void h_SndAuxVolume(u32 bus, float volume)
	{
		if (g_engine)
		{
			g_engine->SetBusSpeakerVolume(bus, volume);
		}
	}

	// ---- game objects and listeners

	void h_SndObject(u32 object, int isRegistered)
	{
		if (!g_engine)
		{
			return;
		}
		if (isRegistered)
		{
			g_engine->RegisterObject(object);
		}
		else
		{
			g_engine->UnregisterObject(object);
		}
	}

	// values: its position, and then its front, which matters to no sound of this game.
	void h_SndPosition(u32 object, const float* values)
	{
		if (g_engine)
		{
			g_engine->SetPosition(object, {values[0], values[1], values[2]});
		}
	}

	void h_SndObjectListeners(u32 object, u32 listeners)
	{
		if (g_engine)
		{
			g_engine->SetListenersOf(object, listeners);
		}
	}

	void h_SndObjectScale(u32 object, float scale)
	{
		if (g_engine)
		{
			g_engine->SetDistanceScale(object, scale);
		}
	}

	// (What the game says about the first listener counts for all.)
	void h_SndObjectBlocked(u32 object, u32 listener, float obstruction, float occlusion)
	{
		if (g_engine && !listener)
		{
			g_engine->SetBlocked(object, obstruction, occlusion);
		}
	}

	void h_SndObjectSends(u32 object, const sound::AuxiliarySend* sends, u32 count)
	{
		const u32 kMost = 8;
		if (g_engine)
		{
			g_engine->SetSends(object, sends ? std::vector<sound::AuxiliarySend>(sends, sends + std::min(count, kMost))
											 : std::vector<sound::AuxiliarySend>());
		}
	}

	// values: its front, its top and its position.
	void h_SndListener(u32 listener, const float* values)
	{
		if (g_engine && listener < sound::GameValues::kListeners)
		{
			g_engine->SetListener(int(listener), {values[6], values[7], values[8]}, {values[0], values[1], values[2]},
				{values[3], values[4], values[5]});
		}
	}

	// Below 0: stays as it is.
	void h_SndListenerMode(u32 listener, int isActive, int isSpatial)
	{
		if (!g_engine || listener >= sound::GameValues::kListeners)
		{
			return;
		}
		if (isActive >= 0)
		{
			g_engine->SetListenerActive(int(listener), isActive != 0);
		}
		if (isSpatial >= 0)
		{
			g_engine->SetListenerSpatial(int(listener), isSpatial != 0);
		}
	}

	// Below 0: stays as it is.
	void h_SndShaker(u32 player, int isOn, int listener)
	{
		if (!g_engine || player >= u32(sound::Engine::kPlayers))
		{
			return;
		}
		if (isOn >= 0)
		{
			g_engine->SetShaker(int(player), isOn != 0);
		}
		if (listener >= 0 && listener < sound::GameValues::kListeners)
		{
			g_engine->SetShakerListener(int(player), listener);
		}
	}

#define SOUND(name) {"h_Snd" #name, (void*)&h_Snd##name}
	const Export soundCalls[] = {
		SOUND(Hash),
		SOUND(Start),
		SOUND(Package),
		SOUND(Language),
		SOUND(Commit),
		SOUND(Take),
		SOUND(Bank),
		SOUND(Object),
		SOUND(Post),
		SOUND(Playing),
		SOUND(EventOf),
		SOUND(Stop),
		SOUND(StopPlay),
		SOUND(Forget),
		SOUND(Rtpc),
		SOUND(Switch),
		SOUND(State),
		SOUND(Seek),
		SOUND(Position),
		SOUND(Listener),
		SOUND(ListenerMode),
		SOUND(Shaker),
		SOUND(ObjectListeners),
		SOUND(ObjectScale),
		SOUND(ObjectBlocked),
		SOUND(ObjectSends),
		SOUND(AuxVolume),
		SOUND(Sequence),
		SOUND(SequenceAdd),
		SOUND(SequencePlay),
		SOUND(SequenceClose),
		SOUND(Dialogue),
	};
	EXPORTS(soundCalls);
} // namespace

void StartSound()
{
	if (g_engine)
	{
		return;
	}
	g_engine = new sound::Engine;
	g_codebooks =
		sound::ReadCodebooks({HostPath("Data\\sound\\books.bin", false), HostPath("ASN_App_PcDx9_Final.exe", false)});
	if (g_codebooks.empty())
	{
		Log("sound: no code books found; music will be missing");
	}
	else
	{
		g_engine->GetLibrary().codebooks.Use(g_codebooks.data());
	}
	g_isWanted = true;
	pthread_create(&g_thread, nullptr, PlaySound, nullptr);
}

void StopSound()
{
	if (!g_engine)
	{
		return;
	}
	g_isWanted = false;
	pthread_join(g_thread, nullptr);
	delete g_engine;
	g_engine = nullptr;
}
