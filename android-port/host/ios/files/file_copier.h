// Copies the files that the player chose, and makes out of them, as soon as the files for it are there, the start screen's look and
// sound, and then the look of the race screen. The Android app has the same in FileCopier.java.
#pragma once
#include "files/game_files.h"
#include <set>

namespace files
{
	class FileCopier
	{
	public:
		FileCopier(GameFiles& files, const Progress& progress);

		// Does all of it. Gives what is wrong with the player's files, or nothing; other problems come as a std::exception.
		std::string Run();

	private:
		void ListWhatIsLeft();
		int TurnOf(const std::string& name) const;
		bool GoesAtOnce(const SuppliedFile& original) const;
		bool IsOwn(const std::string& name, const SuppliedFile& original) const;
		int64_t RoomNeeded() const;
		bool AreBothInOneArchive() const;

		void Copy(const std::string& name, const SuppliedFile& from);
		void CopyBytes(const std::string& name, const SuppliedFile& from, const std::string& to);
		std::string ProblemOfCopied(const std::string& name);
		std::string DeleteWrongPart(const std::string& pack);
		void DeleteOriginals(const FileList& chosen);

		bool IsHere(const std::string& name) const;
		void MakeWhatCan(bool mayReadIos);
		void MakeTouch(bool mayReadIos);
		void Show(const std::string& what) const { m_progress.at(what, m_bytesDone, m_bytesInAll); }

		GameFiles& m_files;
		const Progress& m_progress;
		const std::string m_folder, m_appFolder;
		std::vector<std::string> m_left;
		int64_t m_bytesDone = 0, m_bytesInAll = 0, m_bytesShown = 0;
		bool m_isFrontendNew = false, m_hasLook = false, m_hasSound = false;
	};
} // namespace files
