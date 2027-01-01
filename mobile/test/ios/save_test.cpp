// What becomes of the player's progress when it is replaced, deleted and brought back: save_test.py builds and runs it.
#include "launcher/save_file.h"
#include <cstdio>
#include <filesystem>

namespace
{
	constexpr size_t kSize = 600064; // of a save

	int s_wrong;

	void Check(bool isRight, const char* what)
	{
		printf("%s: %s\n", isRight ? "right" : "WRONG", what);
		s_wrong += !isRight;
	}

	// The app's own folder, with these saves. A letter stands for a whole save of it; nothing for none.
	struct Folder
	{
		const std::string path;
		const std::string own = path + "/save/ast_save.bin", ownBefore = path + "/save_before.bin";
		const std::string unlocked = path + "/save_unlocked/ast_save.bin", unlockedBefore = path + "/save_unlocked_before.bin";

		explicit Folder(const std::string& at) : path(at)
		{
			std::filesystem::remove_all(path);
			std::filesystem::create_directories(path);
		}

		void Put(const std::string& file, char letter) const
		{
			std::filesystem::create_directories(std::filesystem::path(file).parent_path());
			WriteFile(file, std::string(kSize, letter));
		}

		// Of the four, in the order of above; '-' where there is none.
		std::string Have() const
		{
			std::string have;
			for (const std::string& file : {own, ownBefore, unlocked, unlockedBefore})
			{
				const std::string data = ReadFile(file);
				have += data.size() == kSize ? data[0] : data.empty() ? '-' : '?';
			}
			return have;
		}
	};
} // namespace

int main(int, char** words)
{
	const Folder folder(words[1]);
	const SaveFile save(folder.path);
	Check(!save.IsAnyThere() && !save.HasPrevious(), "there is nothing at first");
	Check(save.Delete() && folder.Have() == "----", "nothing can be deleted without harm");

	folder.Put(folder.own, 'a');
	Check(save.IsAnyThere() && save.Delete() && folder.Have() == "-a--", "a deleted save is the previous one");
	Check(!save.IsThere() && save.HasPrevious(), "and the app sees that");
	Check(save.RestorePrevious() && folder.Have()[0] == 'a', "it comes back");

	folder.Put(folder.own, 'b');
	folder.Put(folder.unlocked, 'u');
	Check(save.Delete() && folder.Have() == "-b-u", "the one with everything unlocked goes with it");
	folder.Put(folder.own, 'c');
	Check(save.RestorePrevious() && folder.Have().substr(0, 3) == "bcu", "both come back, and the new one is kept");

	Check(save.ReplaceBy(std::string(kSize, 'd')) && folder.Have().substr(0, 3) == "dbu", "another one takes only the place of the player's own");

	const Folder other(folder.path + "/other");
	const SaveFile onlyUnlocked(other.path);
	other.Put(other.unlocked, 'u');
	Check(onlyUnlocked.IsAnyThere() && !onlyUnlocked.IsThere(), "only the one with everything unlocked is also progress");
	Check(onlyUnlocked.Delete() && other.Have() == "---u" && onlyUnlocked.HasPrevious(), "it can be deleted");
	std::filesystem::remove_all(other.path + "/save_unlocked");
	Check(SaveFile(other.path).RestorePrevious() && other.Have()[2] == 'u', "and comes back, also when its folder is gone");

	WriteFile(other.own, "half a save");
	Check(onlyUnlocked.Delete() && !std::filesystem::exists(other.own) && other.Have()[1] == '-', "half a save goes, and isn't kept");

	printf(s_wrong ? "%d WRONG\n" : "all right\n", s_wrong);
	return s_wrong != 0;
}
