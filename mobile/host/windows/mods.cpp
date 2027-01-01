#include "mods.h"
#include "guest.h"
#include <algorithm>
#include <cstdlib>
#include <dirent.h>
#include <unistd.h>

namespace
{
	const std::string kSound = "sound/";
	const std::string kPackage = ".pck";

	// The folders of the mods that are on, the last one first.
	std::vector<std::string> Folders()
	{
		std::vector<std::string> folders;
		const char* const chosen = getenv("SASRT_MODS"); // with a '/' between them
		std::string rest = chosen ? chosen : "";
		while (!rest.empty())
		{
			const size_t end = std::min(rest.find('/'), rest.size());
			if (end)
			{
				folders.insert(folders.begin(), g_gameFolder + "/mods/" + rest.substr(0, end) + "/");
			}
			rest.erase(0, end + 1);
		}
		return folders;
	}

	bool IsPackage(const std::string& name)
	{
		return name.size() > kPackage.size() &&
			   !name.compare(name.size() - kPackage.size(), kPackage.size(), kPackage);
	}
} // namespace

std::string PathInMods(const std::string& name)
{
	for (const std::string& folder : Folders())
	{
		if (!access((folder + name).c_str(), R_OK))
		{
			return folder + name;
		}
	}
	return "";
}

std::vector<std::string> SoundPackagesOfMods()
{
	std::vector<std::string> packages;
	for (const std::string& folder : Folders())
	{
		DIR* const open = opendir((folder + kSound).c_str());
		if (!open)
		{
			continue;
		}
		std::vector<std::string> names;
		while (const dirent* const entry = readdir(open))
		{
			const std::string name = entry->d_name;
			if (IsPackage(name) && access(HostPath(("Data/" + kSound + name).c_str(), false).c_str(), F_OK))
			{
				names.push_back(folder + kSound + name);
			}
		}
		closedir(open);
		std::sort(names.begin(), names.end());
		packages.insert(packages.end(), names.begin(), names.end());
	}
	return packages;
}
