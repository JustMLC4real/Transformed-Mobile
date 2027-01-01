// The player's progress as a file of its own: put somewhere, or taken from there. It is the game's own file, the same
// as the PC version's (in Steam's folder userdata/.../212480/remote). The Android app has the same in SaveFile.java.
#pragma once
#include <string>

class SaveFile
{
public:
	static constexpr const char* kName = "ast_save.bin";

	explicit SaveFile(const std::string& files); // the app's own folder

	// Where the one is that the game goes on with while everything is unlocked (game_screen.mm).
	static std::string UnlockedFolder(const std::string& files) { return files + "/save_unlocked"; }

	const std::string& Path() const { return m_own.now; }

	bool IsThere() const;
	bool IsAnyThere() const;  // also when it is only the one with everything unlocked
	bool HasPrevious() const; // one that was replaced by another, or deleted

	// What the game itself looks at before it takes a save.
	static bool IsGood(const std::string& data);

	// Takes this one; the one that was there is kept. False: it could not be written.
	bool ReplaceBy(const std::string& data) const;
	// The previous ones back, and the others kept in their place.
	bool RestorePrevious() const;
	// Both away, so that the game starts from the beginning; they are kept as the previous ones.
	bool Delete() const;

private:
	struct Kept
	{
		std::string now, before;
	};

	static bool Swap(const Kept& kept);
	static bool PutAway(const Kept& kept);

	const Kept m_own, m_unlocked;
};

// The whole file; nothing when it can't be read.
std::string ReadFile(const std::string& path);
// Beside the old one first, so that there is never half a file.
bool WriteFile(const std::string& path, const std::string& data);
