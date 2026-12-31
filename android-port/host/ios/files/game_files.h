// The game's files, out of the player's own copies: the PC version, which is copied, and the iOS version, of which only the touch
// buttons and the race screen are taken. Tells what is there, looks at what the player chooses (pc_version.h, ios_version.h), and has
// it copied (file_copier.h). The Android app has the same in GameFiles.java.
//
// The player can also put the PC version's folder and an .ipa in the app's documents, with Finder or iTunes. The game is used there
// as it is, and the .ipa is taken by itself.
#pragma once
#include "files/supplied_file.h"
#include <functional>

namespace files
{
	// How far the copying is; told on its own thread.
	struct Progress
	{
		std::function<void(const std::string& what, int64_t bytes, int64_t of)> at; // the file that is copied now, or what is made
		std::function<void()> hasLook;  // the start screen's pictures are there
		std::function<void()> hasSound; // and its sound
	};

	class GameFiles
	{
	public:
		// appFolder: where the app keeps what it makes.
		GameFiles(const std::string& documents, const std::string& appFolder);

		// ---- what is there

		const std::string& Folder() const { return m_folder; } // where the PC version is, or comes

		std::string Data() const { return m_folder + "/Data"; }

		const std::string& AppFolder() const { return m_appFolder; }

		bool IsComplete() const { return m_isComplete; } // the player's files, though the app may want to make something of them again

		bool IsReady() const;                    // the game can start
		std::string Problem() const;             // of a PC version that the player put there: what is wrong with it, or nothing
		bool HasSpeech(int language) const;      // by the game's number of it; the game can do with the English

		// ---- what the player chose

		// Looks for either version, or both, in a folder or a file; says what is wrong, or nothing. access: held as long as it is read.
		std::string Look(const std::string& path, bool isFolder, std::shared_ptr<void> access);
		void LookForPutThere(); // an .ipa in the documents that wasn't taken yet
		bool CanCopy() const;

		bool IsPcChosen() const { return !m_pc.empty(); }

		bool IsIosChosen() const { return !m_ios.empty(); }

		bool deletesCopies = false; // the player's own copies go once all of them is here

		// Copies what was chosen, and makes all that the app makes of it; says what went wrong, or nothing. Also when nothing was chosen,
		// as the app may want to make something anew.
		std::string Take(const Progress& progress);

	private:
		friend class FileCopier;

		void FindFolder();
		void CloseChosen(); // what was chosen is not read any more
		std::string Choose(const FilesByName& pc, const FilesByName& ios);

		const std::string m_documents, m_appFolder;
		std::string m_folder;
		bool m_isComplete = false, m_isRightProgram = false;
		FilesByName m_pc, m_ios; // what still has to be taken
		std::vector<std::shared_ptr<void>> m_access;
		std::string m_putThere; // the .ipa in the documents that is among the chosen now
	};
} // namespace files
