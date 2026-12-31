// What the game wrote down of its starts, for a report. Each start of the game begins a new run.log; the one before it
// is kept, and so is that of the last device test, as a player who tells about a crash has often started the game again
// since. What the start screen does goes to a log of its own.
#pragma once
#include <string>

class RunLogs
{
public:
	explicit RunLogs(const std::string& folder) : m_folder(folder) {}

	void BeginMenu() const; // from here on all that is logged goes to that of the start screen
	void BeginGame() const; // and from here on to run.log

	bool AreThere() const;
	// All of them in one, the last start at the end, with what the game can't write down itself: on what it runs.
	std::string Together(const std::string& version) const;

private:
	std::string PathOf(const char* name) const { return m_folder + "/" + name; }

	void LogTo(const char* name) const;
	std::string WithTitle(const char* title, const char* name) const;

	const std::string m_folder;
};

std::string NameOfDevice(); // as Apple numbers it, such as iPhone9,4
std::string NameOfChip();   // such as Apple A10 GPU
