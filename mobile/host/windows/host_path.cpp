// The paths the game uses, turned into files here. It asks for them as on Windows: with backslashes, seen from its own
// folder, and in upper and lower case as it pleases, while the player's files have theirs as they were copied.
#include "guest.h"
#include "kernel.h"
#include <algorithm>
#include <dirent.h>
#include <map>
#include <mutex>
#include <unistd.h>

namespace
{
	typedef std::map<std::string, std::string> Names; // what is in a folder: by its name in lower case, as it is there

	std::mutex g_foldersLock;
	std::map<std::string, Names> g_folders; // those looked in so far

	std::string Lower(std::string text)
	{
		for (char& letter : text)
		{
			if (letter >= 'A' && letter <= 'Z')
			{
				letter += 'a' - 'A';
			}
		}
		return text;
	}

	const Names& NamesIn(const std::string& folder)
	{
		const auto known = g_folders.find(folder);
		if (known != g_folders.end())
		{
			return known->second;
		}
		Names& names = g_folders[folder];
		if (DIR* const open = opendir(folder.c_str()))
		{
			while (const dirent* const entry = readdir(open))
			{
				names[Lower(entry->d_name)] = entry->d_name;
			}
			closedir(open);
		}
		return names;
	}

	bool IsThere(const std::string& path)
	{
		return !access(path.c_str(), F_OK);
	}

	// Without the drive, and with other slashes.
	std::string WithoutWindows(std::string path)
	{
		std::replace(path.begin(), path.end(), '\\', '/');
		if (path.size() > 1 && path[1] == ':')
		{
			path = path.substr(2);
		}
		while (path.size() > 1 && path[0] == '/' && path[1] == '/')
		{
			path = path.substr(1);
		}
		return path;
	}

	// The files that the app made for the port: hud_ios.bin and the like.
	bool IsPortsOwn(const std::string& path)
	{
		const std::string mark = "_ios";
		const size_t kMarkAndEnding = 8;
		return path.size() > kMarkAndEnding && !path.compare(path.size() - kMarkAndEnding, mark.size(), mark) &&
			   path.find('/') == std::string::npos;
	}

	// The path with every folder and the file spelled as they are there; what isn't there stays as it was asked.
	std::string Respelled(const std::string& path)
	{
		const bool isInGame = !path.compare(0, g_gameFolder.size(), g_gameFolder);
		std::string result = isInGame ? g_gameFolder : "";
		std::lock_guard<std::mutex> hold(g_foldersLock);
		size_t at = result.size();
		while (at < path.size())
		{
			while (at < path.size() && path[at] == '/')
			{
				++at;
			}
			const size_t end = std::min(path.find('/', at), path.size());
			const std::string part = path.substr(at, end - at);
			at = end;
			if (part.empty() || part == ".")
			{
				continue;
			}
			if (part == "..")
			{
				result = result.substr(0, result.rfind('/'));
				continue;
			}
			const Names& names = NamesIn(result.empty() ? "/" : result);
			const auto found = names.find(Lower(part));
			result += "/" + (found == names.end() ? part : found->second);
		}
		return result;
	}
} // namespace

void ForgetFolderOf(const std::string& path)
{
	std::lock_guard<std::mutex> hold(g_foldersLock);
	g_folders.erase(path.substr(0, path.rfind('/')));
}

std::string HostPath(const char* windowsPath, bool /* create */)
{
	std::string path = WithoutWindows(windowsPath);
	if (IsPortsOwn(path))
	{
		const std::string own = g_saveFolder + "/../" + path;
		if (IsThere(own))
		{
			return own;
		}
	}
	if (path.empty() || path[0] != '/')
	{
		path = g_gameFolder + "/" + path;
	}
	return IsThere(path) ? path : Respelled(path);
}
