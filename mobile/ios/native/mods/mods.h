// The start screen's mods: what GameBanana has (mod_shop.h), what is on the device (mod_library.h), and the one that is being fetched.
// All of it is asked and changed on the main thread; the slow work goes on behind it, also when the start screen is gone. The Android
// app has the same in Mods.java.
#pragma once
#include "menu/canvas.h"
#include "mods/mod_library.h"
#include <atomic>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <set>

namespace mods
{
	class Mods : public std::enable_shared_from_this<Mods>
	{
	public:
		Mods(const std::string& gameFolder, const std::string& ownFiles); // ownFiles: the app's own folder
		~Mods();

		const std::string gameFolder;
		ModLibrary library;
		bool showsOwn = false; // only those on the device
		std::string problem;   // what went wrong

		// changed: there is something new to show; added: a mod came on the device, and is on.
		void Tell(std::function<void()> changed, std::function<void(ModPointer)> added);

		// ---- the list

		void Look(); // has it fetched, unless it is there or could not be had

		bool IsLooking() const { return m_isLooking; }

		const std::string& Search() const { return m_search; }

		void SetSearch(const std::string& text);
		std::vector<ModPointer> Shown() const;

		// ---- one of them

		const Details* FindDetails(const ModPointer& mod); // nullptr as long as they are not here; they are asked for then
		void TryAgain();                                   // has what could not be had asked for once more
		const menu::Picture* FindPicture(const std::string& address); // nullptr as long as it is not here
		void ForgetPictures();

		// ---- fetching one

		const Mod* Fetching() const { return m_fetching.get(); }

		float Fetched() const { return m_fetched; } // how far that is, from 0 to 1

		void Stop();
		void Fetch(ModPointer mod, const Choice& chosen);

	private:
		struct KeptPicture
		{
			std::string address;
			std::shared_ptr<const menu::Picture> picture;
		};

		struct Work;

		bool Matches(const Mod& mod) const;
		void Change();
		void Keep(const std::string& address, std::shared_ptr<const menu::Picture> picture);
		void ShowFetched(float part);
		void Finish(const ModPointer& mod, bool isThere, const std::string& wrong);

		const std::unique_ptr<Work> m_work;
		std::function<void()> m_changed = [] {};
		std::function<void(ModPointer)> m_added = [](ModPointer) {};

		std::optional<std::vector<ModPointer>> m_found; // nothing: not looked yet
		bool m_isLooking = false;
		std::string m_search;

		std::map<int, std::optional<Details>> m_details; // nothing: asked for, or could not be had
		std::list<KeptPicture> m_pictures;               // the one that was used last is first
		std::set<std::string> m_asked;                   // pictures that were asked for, or could not be had

		ModPointer m_fetching;
		float m_fetched = 0;
		std::shared_ptr<std::atomic<bool>> m_isStopped;
	};
} // namespace mods
