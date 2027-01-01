// The functions by which the game shows its movies (h_Movie...). The clock of a movie is the sound: how much of it has
// been made since the first picture was ready.
#include "guest.h"
#include "next_game.h"
#include "movie/movie.h"
#include "windows/mods.h"
#include "run.h"
#include "game_sound.h"
#include "sound.h"
#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>

namespace
{
	enum MovieState
	{
		kNone,
		kNotReady,
		kPlaying,
		kOver
	};

	// The movie that plays; all under g_lock.
	std::mutex g_lock;
	std::unique_ptr<movie::Movie> g_movie;
	bool g_isRunning, g_isHeard;
	double g_soundMade, g_madeAt; // in seconds; the moment at which the last of it was made

	// Which moment of the movie it is; below 0 when it hasn't begun.
	double MovieTime()
	{
		const double kHeardLater = 0.05;  // what is made at this moment comes out of the speaker about so much later
		const double kMostBetween = 0.03; // so far the clock goes on by itself between two buffers
		if (!g_isRunning)
		{
			return -1;
		}
		return std::max(0.0, g_soundMade + std::min(kMostBetween, Seconds() - g_madeAt) - kHeardLater);
	}

	// movie: null for none.
	void ChangeMovie(std::unique_ptr<movie::Movie> movie, bool isHeard)
	{
		{
			std::lock_guard<std::mutex> hold(g_lock);
			std::swap(g_movie, movie);
			g_soundMade = 0;
			g_isRunning = false;
			g_isHeard = isHeard;
		}
		// The one before ends here, outside of the lock: it waits for its thread, and the sound mustn't.
	}

	// Gives 0 when it isn't there.
	int h_MovieOpen(const char* name, int isLoop, int isHeard)
	{
		StartSound();
		std::unique_ptr<movie::Movie> movie(new movie::Movie);
		std::string lowerCase = std::string(name) + ".usm";
		std::transform(lowerCase.begin(), lowerCase.end(), lowerCase.begin(), [](unsigned char c) { return tolower(c); });
		std::string path = PathInMods("movies/" + lowerCase);
		const bool isOfMod = !path.empty();
		if (!isOfMod)
		{
			path = HostPath(("Data\\Movies\\" + lowerCase).c_str(), false);
		}
		const bool isThere = movie->Open(path.c_str(), isLoop != 0);
		Log("movie %s: %s%s", name, isThere ? "opened" : "not there", isOfMod ? ", of a mod" : "");
		if (!isThere)
		{
			movie = nullptr;
		}
		ChangeMovie(std::move(movie), isHeard != 0);
		return isThere;
	}

	void h_MovieStop()
	{
		ChangeMovie(nullptr, false);
	}

	int h_MovieState(int* width, int* height)
	{
		std::lock_guard<std::mutex> hold(g_lock);
		if (!g_movie)
		{
			return kNone;
		}
		if (!g_isRunning)
		{
			return kNotReady;
		}
		*width = g_movie->m_width;
		*height = g_movie->m_height;
		return !*width || g_movie->Over(MovieTime()) ? kOver : kPlaying;
	}

	// Whether there is a new picture to be shown.
	int h_MovieDue()
	{
		std::lock_guard<std::mutex> hold(g_lock);
		return g_movie && g_isRunning && g_movie->Due(MovieTime());
	}

	int h_MoviePicture(u8* to, int pitch)
	{
		std::lock_guard<std::mutex> hold(g_lock);
		return g_movie && g_movie->Take(MovieTime(), to, pitch);
	}

#define MOVIE(name) {"h_Movie" #name, (void*)&h_Movie##name}
	const Export movieCalls[] = {MOVIE(Open), MOVIE(Stop), MOVIE(State), MOVIE(Due), MOVIE(Picture)};
	EXPORTS(movieCalls);
} // namespace

void AddSoundOfMovie(float* out)
{
	std::lock_guard<std::mutex> hold(g_lock);
	if (!g_movie || !g_movie->m_ready)
	{
		return;
	}
	g_isRunning = true;
	float unheard[2 * sound::kBufferFrames] = {}; // it goes by all the same
	g_movie->Sound(g_isHeard ? out : unheard, sound::kBufferFrames);
	g_soundMade += double(sound::kBufferFrames) / sound::kSampleRate;
	g_madeAt = Seconds();
}

void StopMovie()
{
	ChangeMovie(nullptr, false);
}
