// The player's progress as a file of its own: put somewhere, or taken from there. It is the game's own file, the same
// as the PC version's (in Steam's folder userdata/.../212480/remote). The Android app has the same in SaveFile.java.
#pragma once
#include <string>

class SaveFile
{
public:
	static constexpr const char* kName = "ast_save.bin";

	explicit SaveFile(const std::string& files); // the app's own folder

	const std::string& Path() const { return m_current; }

	bool IsThere() const;
	bool HasPrevious() const; // one that was replaced by another

	// What the game itself looks at before it takes a save.
	static bool IsGood(const std::string& data);

	// Takes this one; the one that was there is kept. False: it could not be written.
	bool ReplaceBy(const std::string& data) const;
	bool RestorePrevious() const;

private:
	const std::string m_current, m_previous;
};

// The whole file; nothing when it can't be read.
std::string ReadFile(const std::string& path);
// Beside the old one first, so that there is never half a file.
bool WriteFile(const std::string& path, const std::string& data);
