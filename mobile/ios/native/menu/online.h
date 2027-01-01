// Whether and how the player races together with others, and under which name. What the game gets of it is told in
// host/online/online_calls.h. The Android app has the same in Online.java.
#pragma once
#include <string>

namespace menu
{
	class Online
	{
	public:
		// folder: where it is kept. server: for the internet; this version of the app may have none.
		Online(const std::string& folder, const std::string& server);

		bool HasServer() const { return !m_server.empty(); }

		bool IsOn() const { return Way() > 0; }

		bool IsByWifi() const;
		std::string Label() const;
		bool CanStep(int way) const;
		void Step(int way);

		const std::string& Name() const { return m_name; }

		void SetName(const std::string& wanted); // an empty one gives a new one of the app's own

		static constexpr int kCodeLength = 5;
		// The code of a friend's lobby, also out of a whole message that ends with it (invitation.h); "" when there is none.
		static std::string CodeIn(const std::string& typed);

		// For the game, each with a space after it.
		std::string Environment() const;
		static std::string EnvironmentFor(const std::string& code); // to go to a friend's lobby at once

	private:
		int Way() const;
		void Save() const;

		const std::string m_file, m_server;
		int m_way;
		std::string m_name;
	};
} // namespace menu
