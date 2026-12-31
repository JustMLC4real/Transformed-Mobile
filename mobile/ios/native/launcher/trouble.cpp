#include "trouble.h"
#include "save_file.h"
#include <unistd.h>

void TroubleWatch::SetPlaying(bool isPlaying) const
{
	if (isPlaying)
	{
		WriteFile(Playing(), "yes");
	}
	else
	{
		unlink(Playing().c_str());
	}
}

Trouble TroubleWatch::Find() const
{
	const std::string noticed = ReadFile(Noticed());
	if (!noticed.empty())
	{
		return noticed.rfind("nopicture", 0) == 0 ? Trouble::kNoPicture : Trouble::kCrash;
	}
	const std::string log = ReadFile(m_log);
	const auto has = [&](const char* text)
	{
		return log.find(text) != std::string::npos;
	};
	const bool wasPlaying = !access(Playing().c_str(), F_OK);
	if (!wasPlaying || has("the game ended:"))
	{
		return Trouble::kNone;
	}
	return has("CRASH: signal") || has("STOPPED: ") ? Trouble::kCrash : Trouble::kMemory;
}

Trouble TroubleWatch::Take(const std::string& version) const
{
	const Trouble found = Find();
	unlink(Noticed().c_str());
	unlink(Playing().c_str());
	if (found == Trouble::kNone)
	{
		return found;
	}
	const std::string told = m_files + "/told_" + std::to_string(int(found)) + ".txt";
	if (ReadFile(told) == version)
	{
		return Trouble::kNone;
	}
	WriteFile(told, version);
	return found;
}
