#include "words.h"
#include <cstring>
#include <map>

namespace menu
{
	const char* const kLanguageCodes[kLanguages] = {"en", "nl", "fr", "de", "it", "es"};

	namespace
	{
#include "menu_words.inl" // kNames and kTexts

		int s_language;
	} // namespace

	void ChooseLanguage(int language)
	{
		s_language = language;
	}

	std::string Say(const std::string& english, const std::vector<std::string>& with)
	{
		static const std::map<std::string, const char* const*> s_byEnglish = []
		{
			std::map<std::string, const char* const*> byEnglish;
			for (const auto& row : kTexts)
			{
				byEnglish[row[0]] = row;
			}
			return byEnglish;
		}();
		const auto found = s_byEnglish.find(english);
		std::string text = found == s_byEnglish.end() ? english : found->second[s_language];
		size_t at = 0;
		for (const std::string& each : with)
		{
			at = text.find("%s", at);
			if (at == std::string::npos)
			{
				break;
			}
			text.replace(at, strlen("%s"), each);
			at += each.size();
		}
		return text;
	}

	std::string NameOfLanguage(int language)
	{
		return kNames[s_language][language];
	}

	std::string CodeOfLanguage()
	{
		return kLanguageCodes[s_language];
	}
} // namespace menu
