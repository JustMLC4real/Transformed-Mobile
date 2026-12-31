#include "files/file_copier.h"
#include "files/disk.h"
#include "files/ios_version.h"
#include "files/made_art.h"
#include "files/packs.h"
#include "files/pc_version.h"
#include "guest.h"
#include "menu/words.h"
#include "player_program.h"
#include "run.h"
#include <algorithm>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <stdexcept>
#include <sys/clonefile.h>
#include <unistd.h>

namespace files
{
	namespace
	{
		constexpr int64_t kSpaceToLeave = 200 << 20;
		// Originals this large go as soon as each is copied, to make room for the next. The others go at the end: the player has to
		// be able to choose them again when the copying was broken off, and by the lists the app knows the game.
		constexpr int64_t kGoesAtOnce = 16 << 20;
		constexpr int64_t kStepShown = 8 << 20; // after how many bytes it tells again how far it is
		const char* const kUnfinished = ".new";

		// What the start screen itself needs comes first: the program, without which nothing can be read, and the files for its
		// pictures and its sound.
		const std::vector<std::string>& First()
		{
			static const std::vector<std::string> s_first = {
				kPlayerProgram, ListOf(kFrontend), PartOf(kFrontend, 0), kBanks, kStreams};
			return s_first;
		}
	} // namespace

	FileCopier::FileCopier(GameFiles& files, const Progress& progress)
		: m_files(files), m_progress(progress), m_folder(files.Folder()), m_appFolder(files.AppFolder())
	{
	}

	std::string FileCopier::Run()
	{
		std::filesystem::create_directories(m_folder);
		ListWhatIsLeft();
		FileList chosen;
		for (const FilesByName* const files : {&m_files.m_pc, &m_files.m_ios})
		{
			for (const auto& [name, file] : *files)
			{
				if (!IsOwn(name, *file))
				{
					chosen.push_back(file);
				}
			}
		}
		if (FreeSpace(m_folder) < RoomNeeded() + kSpaceToLeave)
		{
			throw std::runtime_error(menu::Say("there is not enough free space on the device."));
		}
		const bool iosComesLast = AreBothInOneArchive();
		MakeWhatCan(!iosComesLast);
		while (!m_left.empty())
		{
			const std::string name = m_left.front();
			const std::shared_ptr<SuppliedFile> original = m_files.m_pc.at(name);
			Copy(name, *original);
			m_left.erase(m_left.begin());
			const std::string problem = ProblemOfCopied(name);
			if (!problem.empty())
			{
				return problem;
			}
			if (GoesAtOnce(*original))
			{
				original->document.Delete();
			}
			m_isFrontendNew |= !name.compare(0, strlen(kFrontend), kFrontend);
			MakeWhatCan(!iosComesLast);
		}
		MakeWhatCan(true);
		if (m_files.deletesCopies && MissingIn(m_folder).empty())
		{
			DeleteOriginals(chosen);
		}
		return "";
	}

	// ---- the player's own copies

	// Only a file by itself: of what is packed, each file is needed until the last.
	bool FileCopier::GoesAtOnce(const SuppliedFile& original) const
	{
		return m_files.deletesCopies && !original.isPacked && original.size >= kGoesAtOnce;
	}

	// The player chose the folder that the app has its own files in.
	bool FileCopier::IsOwn(const std::string& name, const SuppliedFile& original) const
	{
		return !original.isPacked && IsSame(original.document.path, m_folder + "/" + name);
	}

	void FileCopier::DeleteOriginals(const FileList& chosen)
	{
		m_files.m_pc.clear(); // (nobody reads them any more)
		m_files.m_ios.clear();
		for (const auto& original : chosen)
		{
			original->document.Delete();
		}
	}

	// The most that the copies take beside what is there now. A copy on the same disk takes nothing: iOS keeps them once.
	int64_t FileCopier::RoomNeeded() const
	{
		int64_t taken = 0;
		for (const std::string& name : m_left)
		{
			const SuppliedFile& original = *m_files.m_pc.at(name);
			taken += !original.isPacked && original.document.IsOnDiskOf(m_folder) ? 0 : original.size;
		}
		return taken;
	}

	// ---- copying

	void FileCopier::ListWhatIsLeft()
	{
		for (const auto& [name, file] : m_files.m_pc)
		{
			unlink((m_folder + "/" + name + kUnfinished).c_str());
			// (another version's program can be as large)
			const bool isWrong = name == kPlayerProgram && !m_files.Problem().empty();
			if (SizeOf(m_folder + "/" + name) != file->size || isWrong)
			{
				m_left.push_back(name);
				m_bytesInAll += file->size;
			}
		}
		std::stable_sort(m_left.begin(), m_left.end(),
			[this](const std::string& a, const std::string& b) { return TurnOf(a) < TurnOf(b); });
	}

	// The files with the lowest go first. An archive has its own order.
	int FileCopier::TurnOf(const std::string& name) const
	{
		const SuppliedFile& file = *m_files.m_pc.at(name);
		if (file.IsInOrder())
		{
			return file.order;
		}
		const auto found = std::find(First().begin(), First().end(), name);
		return found == First().end() ? -1 : int(found - First().begin()) - 100;
	}

	// Then the one has to be read after the other: going back in an archive takes long.
	bool FileCopier::AreBothInOneArchive() const
	{
		return !m_files.m_ios.empty() && !m_left.empty() && m_files.m_ios.begin()->second->IsInOrder() &&
			   m_files.m_pc.at(m_left.front())->IsInOrder();
	}

	void FileCopier::Copy(const std::string& name, const SuppliedFile& from)
	{
		const std::string to = m_folder + "/" + name, unfinished = to + kUnfinished;
		std::filesystem::create_directories(std::filesystem::path(to).parent_path());
		Show(name);
		if (!from.isPacked && !clonefile(from.document.path.c_str(), unfinished.c_str(), 0))
		{
			m_bytesDone += from.size;
		}
		else
		{
			CopyBytes(name, from, unfinished);
		}
		if (SizeOf(unfinished) != from.size || rename(unfinished.c_str(), to.c_str()))
		{
			unlink(unfinished.c_str());
			throw std::runtime_error(name);
		}
		Show(name);
	}

	void FileCopier::CopyBytes(const std::string& name, const SuppliedFile& from, const std::string& to)
	{
		struct Close
		{
			void operator()(FILE* file) const { fclose(file); }
		};

		const std::unique_ptr<FILE, Close> out(fopen(to.c_str(), "wb"));
		const std::unique_ptr<Stream> in = from.Open();
		std::vector<char> block(1 << 20);
		while (const size_t count = in->Read(block.data(), block.size()))
		{
			if (!out || fwrite(block.data(), 1, count, out.get()) != count)
			{
				throw std::runtime_error(menu::Say("there is not enough free space on the device."));
			}
			m_bytesDone += int64_t(count);
			if (m_bytesDone - m_bytesShown >= kStepShown)
			{
				m_bytesShown = m_bytesDone;
				Show(name);
			}
		}
		if (!out || fflush(out.get()) || fsync(fileno(out.get())))
		{
			throw std::runtime_error(name);
		}
	}

	// What is wrong with a file that has just been copied, as far as it can be told by then; or nothing. What is wrong does not stay.
	std::string FileCopier::ProblemOfCopied(const std::string& name)
	{
		const std::string path = m_folder + "/" + name;
		const bool isProgram = name == kPlayerProgram;
		if (isProgram && !FitsGame(Zone::Of(path).Read(0, size_t(SizeOf(path)))))
		{
			unlink(path.c_str());
			return IsOther(name);
		}
		if (PackKey().empty())
		{
			return ""; // (in an archive the program may come later: then all is looked at)
		}
		for (const std::string pack : kPcPacks)
		{
			if ((!isProgram && name.compare(0, pack.size() + 1, pack + ".")) || !IsHere(ListOf(pack)))
			{
				continue;
			}
			const std::string wrong = DeleteWrongPart(pack);
			if (!wrong.empty())
			{
				return IsCutOff(wrong);
			}
			const std::string list = m_folder + "/" + ListOf(pack);
			if (!IsRightList(pack, list))
			{
				unlink(list.c_str());
				return IsOther(ListOf(pack));
			}
		}
		return "";
	}

	// Looks whether the parts of a pack that are here are as long as its list says.
	std::string FileCopier::DeleteWrongPart(const std::string& pack)
	{
		const std::string list = m_folder + "/" + ListOf(pack);
		std::vector<int64_t> sizes;
		try
		{
			sizes = art::PartSizes(ReadPackList(list));
		}
		catch (const std::exception&)
		{
			unlink(list.c_str());
			return ListOf(pack);
		}
		for (size_t i = 0; i < sizes.size(); ++i)
		{
			const std::string name = PartOf(pack, i), part = m_folder + "/" + name;
			const bool isLeft = std::count(m_left.begin(), m_left.end(), name);
			if (sizes[i] > 0 && !isLeft && SizeOf(part) < sizes[i])
			{
				unlink(part.c_str());
				return name;
			}
		}
		return "";
	}

	// ---- making

	bool FileCopier::IsHere(const std::string& name) const
	{
		return !std::count(m_left.begin(), m_left.end(), name) && SizeOf(m_folder + "/" + name) >= 0;
	}

	void FileCopier::MakeWhatCan(bool mayReadIos)
	{
		if (!m_hasSound && IsHere(kPlayerProgram) && IsHere(kBanks) && IsHere(kStreams))
		{
			m_hasSound = true;
			m_progress.hasSound();
		}
		if (PackKey().empty() || !IsHere(ListOf(kFrontend)) || !IsHere(PartOf(kFrontend, 0)))
		{
			return;
		}
		// (the look waits for the sound, when that comes next)
		const auto streams = m_files.m_pc.find(kStreams);
		const bool isSoundNear = streams != m_files.m_pc.end() && !streams->second->IsInOrder();
		if (!m_hasLook && (m_hasSound || !isSoundNear))
		{
			if (m_isFrontendNew || !HasMenuPictures(m_appFolder))
			{
				Show(menu::Say("Unpacking the pictures"));
				const double start = Seconds();
				MakeMenuPictures(m_folder + "/Data", m_appFolder);
				Log("pictures of the start screen: made in %.1f s", Seconds() - start);
			}
			if (m_isFrontendNew)
			{
				ForgetTouchScreens(m_appFolder);
			}
			m_hasLook = true;
			m_progress.hasLook();
		}
		if (m_hasLook)
		{
			MakeTouch(mayReadIos);
		}
	}

	void FileCopier::MakeTouch(bool mayReadIos)
	{
		const double start = Seconds();
		if (mayReadIos && !m_files.m_ios.empty())
		{
			const std::string problem = ProblemOfIosVersion(m_files.m_ios); // (it may not have been looked at yet)
			if (!problem.empty())
			{
				throw std::runtime_error(problem);
			}
			Show(menu::Say("Reading the iOS version"));
			ForgetTouchScreens(m_appFolder);
			KeepIosVersion(m_files.m_ios, m_appFolder);
			m_files.m_ios.clear();
		}
		if (m_files.m_ios.empty() && HasIosVersion(m_appFolder) && !HasTouchScreens(m_appFolder) && !LacksTouchScreens(m_appFolder))
		{
			Show(menu::Say("Making the touch buttons"));
			const double kept = Seconds();
			MakeTouchScreens(m_folder + "/Data", m_appFolder);
			Log("touch screens of the iOS version: read in %.1f s, made in %.1f s", kept - start, Seconds() - kept);
		}
	}
} // namespace files
