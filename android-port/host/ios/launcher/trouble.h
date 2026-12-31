// What went wrong in the last game: it crashed, or it noticed something itself (app/play_watch.cpp), or iOS ended it.
// Each kind is told once in a version of the app, and nothing is sent.
#pragma once
#include <string>

enum class Trouble
{
	kNone,
	kCrash,
	kNoPicture,
	kMemory
};

class TroubleWatch
{
public:
	TroubleWatch(const std::string& files, const std::string& log) : m_files(files), m_log(log) {}

	std::string Noticed() const { return m_files + "/noticed.txt"; } // where the game writes what it notices

	// While the game is on the screen; when the app ends then, that wasn't the player.
	void SetPlaying(bool isPlaying) const;

	// What there was since the last time that this was asked, unless this version told it before.
	Trouble Take(const std::string& version) const;

private:
	std::string Playing() const { return m_files + "/playing.txt"; }

	Trouble Find() const;

	const std::string m_files, m_log;
};
