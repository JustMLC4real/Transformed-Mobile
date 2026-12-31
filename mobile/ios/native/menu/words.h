// The start screen's texts in its six languages. They are those of the Android app: scripts/ios/menu_words.py takes them
// out of Words.java.
#pragma once
#include <string>
#include <vector>

namespace menu
{
	constexpr int kLanguages = 6;
	extern const char* const kLanguageCodes[kLanguages]; // en, nl, fr, de, it, es

	// From here on the texts are in this one.
	void ChooseLanguage(int language);
	// A text, by the English one. Each %s is filled in.
	std::string Say(const std::string& english, const std::vector<std::string>& with = {});
	std::string NameOfLanguage(int language);
	std::string CodeOfLanguage(); // of the one that they are in
} // namespace menu
