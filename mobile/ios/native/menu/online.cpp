#include "online.h"
#include "words.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>

namespace menu
{
	namespace
	{
		const char* const kWays[] = {"", "wifi", "internet"};
		constexpr int kWifi = 1, kInternet = 2;
		constexpr size_t kLongestName = 15;

		bool IsLetterOrDigit(char letter)
		{
			return isascii(letter) && isalnum(letter);
		}

		// Only what the game's letters have, and no two spaces after each other.
		std::string Cleaned(const std::string& name)
		{
			std::string clean;
			for (const char letter : name)
			{
				const bool isSpace = letter == ' ' && !clean.empty() && clean.back() != ' ';
				if (isSpace || IsLetterOrDigit(letter) || letter == '.' || letter == '_' || letter == '-')
				{
					clean += letter;
				}
			}
			clean = clean.substr(0, kLongestName);
			return clean.substr(0, clean.find_last_not_of(' ') + 1);
		}

		// One that nobody else is likely to have.
		std::string NewName()
		{
			std::random_device device;
			return "Player" + std::to_string(std::uniform_int_distribution(1000, 9999)(device));
		}

		std::string InOptions(std::string text)
		{
			for (size_t at; (at = text.find(' ')) != std::string::npos;)
			{
				text.replace(at, 1, "%20");
			}
			return text;
		}
	} // namespace

	Online::Online(const std::string& folder, const std::string& server)
		: m_file(folder + "/online.txt"), m_server(server), m_way(kInternet)
	{
		std::ifstream kept(m_file);
		kept >> m_way >> std::ws;
		std::getline(kept, m_name);
		if (m_name.empty())
		{
			SetName("");
		}
	}

	void Online::Save() const
	{
		std::ofstream(m_file) << m_way << '\n' << m_name << '\n';
	}

	// ---- with whom

	int Online::Way() const
	{
		return m_way == kInternet && !HasServer() ? kWifi : std::clamp(m_way, 0, kInternet);
	}

	bool Online::IsByWifi() const
	{
		return Way() == kWifi;
	}

	std::string Online::Label() const
	{
		const std::string labels[] = {Say("Off"), Say("Wi-Fi"), Say("Internet")};
		return labels[Way()];
	}

	bool Online::CanStep(int way) const
	{
		const int wanted = Way() + way;
		return wanted >= 0 && wanted <= (HasServer() ? kInternet : kWifi);
	}

	void Online::Step(int way)
	{
		if (CanStep(way))
		{
			m_way = Way() + way;
			Save();
		}
	}

	void Online::SetName(const std::string& wanted)
	{
		const std::string name = Cleaned(wanted);
		m_name = name.empty() ? NewName() : name;
		Save();
	}

	// ---- a friend's code

	std::string Online::CodeIn(const std::string& typed)
	{
		const auto isCode = [](const std::string& text)
		{
			return text.size() == size_t(kCodeLength) && std::all_of(text.begin(), text.end(), IsLetterOrDigit);
		};
		std::string all, code;
		for (const char letter : typed.substr(0, typed.find_last_not_of(" \n") + 1))
		{
			all += char(toupper(letter));
		}
		std::copy_if(all.begin(), all.end(), std::back_inserter(code), IsLetterOrDigit);
		if (!isCode(code))
		{
			code = all.substr(all.find_last_of(" \n") + 1);
		}
		return isCode(code) ? code : "";
	}

	// ---- for the game

	std::string Online::Environment() const
	{
		if (!IsOn())
		{
			return "";
		}
		const std::string text = std::string("SASRT_ONLINE=") + kWays[Way()] + " SASRT_ONLINE_NAME=" + InOptions(m_name) +
								 " SASRT_ONLINE_INVITE=" + InOptions(Say("The code for your friend: %s", {"#"})) + " ";
		return Way() == kInternet ? text + "SASRT_ONLINE_SERVER=" + m_server + " " : text;
	}

	std::string Online::EnvironmentFor(const std::string& code)
	{
		return "SASRT_ONLINE_CODE=" + code + " ";
	}
} // namespace menu
