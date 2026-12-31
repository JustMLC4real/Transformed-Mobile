#include "files/game_files.h"
#include "files/disk.h"
#include "files/file_copier.h"
#include "files/ios_version.h"
#include "files/made_art.h"
#include "files/pc_version.h"
#include "files/supply.h"
#include "guest.h"
#include "menu/words.h"
#include "player_program.h"
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <strings.h>
#include <sys/stat.h>

namespace files
{
	namespace
	{
		std::vector<std::string> NamesIn(const std::string& folder)
		{
			std::vector<std::string> names;
			DIR* const open = opendir(folder.c_str());
			while (const dirent* const entry = open ? readdir(open) : nullptr)
			{
				if (entry->d_name[0] != '.')
				{
					names.push_back(entry->d_name);
				}
			}
			if (open)
			{
				closedir(open);
			}
			return names;
		}

		std::string ReadWhole(const std::string& path)
		{
			std::ifstream file(path, std::ios::binary);
			return {std::istreambuf_iterator<char>(file), {}};
		}

		// An .ipa that was no good, by its size: another one is tried.
		std::string MarkOfRefused(const std::string& appFolder, const std::string& ipa)
		{
			return appFolder + "/refused." + std::to_string(SizeOf(ipa));
		}
	} // namespace

	GameFiles::GameFiles(const std::string& documents, const std::string& appFolder) : m_documents(documents), m_appFolder(appFolder)
	{
		FindFolder();
	}

	// ---- what is there

	void GameFiles::FindFolder()
	{
		m_folder = m_documents + "/SASRT-PC";
		std::vector<std::string> places = {m_folder, m_documents};
		for (const std::string& name : NamesIn(m_documents))
		{
			places.push_back(m_documents + "/" + name);
		}
		for (const std::string& place : places)
		{
			if (MissingIn(place).empty())
			{
				m_folder = place;
				m_isComplete = true;
				break;
			}
		}
		m_problem.clear();
		const std::string program = m_folder + "/" + kPlayerProgram;
		if (IsThere(program) && !FitsGame(ReadWhole(program)))
		{
			m_problem = IsOther(kPlayerProgram);
		}
		else if (m_isComplete)
		{
			const std::string cutOff = CutOffIn(m_folder);
			m_problem = cutOff.empty() ? "" : IsCutOff(cutOff);
		}
		m_isComplete = m_isComplete && m_problem.empty();
	}

	bool GameFiles::IsReady() const
	{
		return m_isComplete && HasMenuPictures(m_appFolder) &&
			   (HasTouchScreens(m_appFolder) || LacksTouchScreens(m_appFolder) || !HasIosVersion(m_appFolder));
	}

	bool GameFiles::HasSpeech(int language) const
	{
		static const char* const kSpeech[] = {"Eng", "Fra", "Ger", "Ita", "Spa"};
		return IsThere(m_folder + "/Data/sound/Streams" + kSpeech[language] + ".pck");
	}

	// ---- what the player chose

	std::string GameFiles::Look(const std::string& path, bool isFolder, std::shared_ptr<void> access)
	{
		try
		{
			const FileList files = isFolder ? FilesInFolder(path) : FilesInPacked(path);
			FilesByName pc = FindPcVersion(files), ios = FindIosVersion(files);
			if (pc.empty() || ios.empty())
			{
				FileList inner;
				try
				{
					inner = FilesInInner(files);
				}
				catch (const std::exception&) // (that matters only when nothing else was found)
				{
					if (pc.empty() && ios.empty())
					{
						throw;
					}
				}
				pc = pc.empty() ? FindPcVersion(inner) : pc;
				ios = ios.empty() ? FindIosVersion(inner) : ios;
			}
			if (pc.empty() && ios.empty())
			{
				return menu::Say("This is not the PC version or the iOS version of Sonic & All-Stars Racing Transformed.");
			}
			m_access.push_back(std::move(access));
			return Choose(pc, ios);
		}
		catch (const std::exception& error)
		{
			return menu::Say("That did not work: %s", {error.what()});
		}
	}

	// Takes over what is good of the two; says what is wrong with the other, or nothing.
	std::string GameFiles::Choose(const FilesByName& pc, const FilesByName& ios)
	{
		const std::string pcProblem = pc.empty() ? "" : ProblemOfPcVersion(pc, m_folder);
		if (!pc.empty() && pcProblem.empty())
		{
			m_pc = pc;
		}
		const std::string iosProblem = ios.empty() ? "" : ProblemOfIosVersion(ios);
		if (!ios.empty() && iosProblem.empty())
		{
			m_ios = ios;
			m_putThere.clear();
		}
		return pcProblem.empty() ? iosProblem : pcProblem;
	}

	void GameFiles::LookForPutThere()
	{
		if (!m_isComplete || HasIosVersion(m_appFolder) || !m_ios.empty())
		{
			return;
		}
		for (const std::string& name : NamesIn(m_documents))
		{
			const std::string path = m_documents + "/" + name;
			if (name.size() < 4 || strcasecmp(&name[name.size() - 4], ".ipa") || IsThere(MarkOfRefused(m_appFolder, path)))
			{
				continue;
			}
			const std::string problem = Look(path, false, nullptr);
			if (m_ios.empty())
			{
				Log("%s: %s", name.c_str(), problem.c_str());
				std::ofstream mark(MarkOfRefused(m_appFolder, path));
				continue;
			}
			m_putThere = path;
			return;
		}
	}

	bool GameFiles::CanCopy() const
	{
		return !m_pc.empty() || (!m_ios.empty() && m_isComplete);
	}

	void GameFiles::CloseChosen()
	{
		m_pc.clear();
		m_ios.clear();
		m_access.clear();
	}

	// ---- taking it

	std::string GameFiles::Take(const Progress& progress)
	{
		std::string problem;
		try
		{
			problem = FileCopier(*this, progress).Run();
		}
		catch (const std::exception& error)
		{
			problem = menu::Say("Copying failed: %s", {error.what()});
		}
		if (!problem.empty() && !m_putThere.empty() && !HasIosVersion(m_appFolder)) // (else it would be tried at each start)
		{
			std::ofstream mark(MarkOfRefused(m_appFolder, m_putThere));
		}
		m_putThere.clear();
		CloseChosen();
		deletesCopies = false;
		m_isComplete = false;
		FindFolder();
		const std::string missing = MissingIn(m_folder);
		return !problem.empty() ? problem : missing.empty() ? m_problem : IsCutOff(missing);
	}
} // namespace files
