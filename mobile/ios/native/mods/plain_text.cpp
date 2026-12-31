#include "mods/plain_text.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <regex>
#include <set>

namespace mods
{
	namespace
	{
		// (each begins and ends a line)
		const std::set<std::string> kBlocks = {"p", "div", "ul", "li", "h1", "h2", "h3", "h4", "h5", "h6", "blockquote"};
		const std::set<std::string> kNotShown = {"script", "style"};

		const std::map<std::string, char32_t> kSigns = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''},
			{"nbsp", ' '}, {"copy", 0xA9}, {"reg", 0xAE}, {"deg", 0xB0}, {"middot", 0xB7}, {"times", 0xD7}, {"ndash", 0x2013},
			{"mdash", 0x2014}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bull", 0x2022},
			{"hellip", 0x2026}, {"trade", 0x2122}};

		std::string Utf8Of(char32_t letter)
		{
			std::string text;
			const int more = letter < 0x80 ? 0 : letter < 0x800 ? 1 : letter < 0x10000 ? 2 : 3;
			constexpr int kFirst[] = {0, 0xC0, 0xE0, 0xF0};
			text += char(kFirst[more] | letter >> (6 * more));
			for (int i = more - 1; i >= 0; --i)
			{
				text += char(0x80 | (letter >> (6 * i) & 63));
			}
			return text;
		}

		class Reader
		{
		public:
			explicit Reader(const std::string& page) : m_page(page) {}

			std::string Read()
			{
				while (m_at < m_page.size())
				{
					const char letter = m_page[m_at];
					const char after = m_at + 1 < m_page.size() ? m_page[m_at + 1] : ' ';
					if (letter == '<' && (isalpha(uint8_t(after)) || after == '/' || after == '!'))
					{
						ReadTag();
					}
					else if (letter == '&')
					{
						ReadSign();
					}
					else
					{
						++m_at;
						Add(letter);
					}
				}
				return m_text;
			}

		private:
			void Add(char letter)
			{
				const bool isSpace = letter == ' ' || letter == '\n' || letter == '\r';
				if (!isSpace)
				{
					m_text += letter;
				}
				else if (!m_text.empty() && m_text.back() != ' ' && m_text.back() != '\n')
				{
					m_text += ' ';
				}
			}

			void BeginLine()
			{
				if (!m_text.empty() && m_text.back() != '\n')
				{
					m_text += '\n';
				}
			}

			void ReadTag()
			{
				if (!m_page.compare(m_at, 4, "<!--"))
				{
					GoBehind("-->");
					return;
				}
				const bool isEnd = m_page[m_at + 1] == '/';
				std::string name;
				for (size_t at = m_at + 1 + isEnd; at < m_page.size() && isalnum(uint8_t(m_page[at])); ++at)
				{
					name += char(tolower(uint8_t(m_page[at])));
				}
				GoBehind(">");
				if (kNotShown.count(name) && !isEnd)
				{
					GoBehind("</" + name + ">");
				}
				else if (name == "br" && !isEnd)
				{
					m_text += '\n';
				}
				else if (name == "img")
				{
					m_text += ' ';
				}
				else if (kBlocks.count(name))
				{
					BeginLine();
				}
			}

			void GoBehind(const std::string& end)
			{
				const size_t found = m_page.find(end, m_at);
				m_at = found == std::string::npos ? m_page.size() : found + end.size();
			}

			// Such as &amp; or &#39; or &#x27;.
			void ReadSign()
			{
				constexpr size_t kLongest = 10;
				const size_t end = m_page.find(';', m_at);
				if (end == std::string::npos || end - m_at > kLongest)
				{
					m_text += m_page[m_at++];
					return;
				}
				const std::string name = m_page.substr(m_at + 1, end - m_at - 1);
				char32_t letter = 0;
				if (name[0] == '#')
				{
					const bool isHex = name.size() > 1 && tolower(name[1]) == 'x';
					letter = char32_t(strtoul(name.c_str() + 1 + isHex, nullptr, isHex ? 16 : 10));
				}
				else if (const auto found = kSigns.find(name); found != kSigns.end())
				{
					letter = found->second;
				}
				if (!letter || letter > 0x10FFFF)
				{
					m_text += m_page[m_at++];
					return;
				}
				m_text += Utf8Of(letter == 0xA0 ? ' ' : letter);
				m_at = end + 1;
			}

			const std::string& m_page;
			size_t m_at = 0;
			std::string m_text;
		};

		std::string Replaced(std::string text, const std::string& what, const std::string& by)
		{
			for (size_t at = 0; (at = text.find(what, at)) != std::string::npos; at += by.size())
			{
				text.replace(at, what.size(), by);
			}
			return text;
		}

		std::string Trimmed(const std::string& text)
		{
			const auto isShown = [](char letter) { return uint8_t(letter) > ' '; };
			const auto first = std::find_if(text.begin(), text.end(), isShown);
			const auto last = std::find_if(text.rbegin(), text.rend(), isShown).base();
			return first < last ? std::string(first, last) : "";
		}
	} // namespace

	std::string PlainText(const std::string& page)
	{
		const std::string text = Replaced(Reader(page).Read(), "\u00A0", " ");
		return Trimmed(std::regex_replace(text, std::regex("\n{3,}"), "\n\n"));
	}

	std::string FirstSentence(const std::string& page)
	{
		constexpr size_t kLeast = 14; // (one that is shorter is a cry: "Hello!" says nothing)
		const std::string text = std::regex_replace(PlainText(page), std::regex("\\s+"), " ");
		for (size_t at = kLeast; at + 1 < text.size(); ++at)
		{
			const bool isEnd = strchr(".!?", text[at]) && text[at + 1] == ' ';
			const bool isInitial = isupper(uint8_t(text[at - 1])) && !isalnum(uint8_t(text[at - 2])) && text[at - 2] != '_';
			if (isEnd && !isInitial)
			{
				return text.substr(0, at + 1);
			}
		}
		return text;
	}
} // namespace mods
