// The mods on the device: each in a folder of its own beside the game's Data (guest/src/Mods.cpp takes them from there), and a list
// of them with which are on. The one that was turned on last is at the end: its files count when two have the same. The Android app
// has the same in ModLibrary.java, down to the list.
#pragma once
#include "mods/mod.h"

namespace mods
{
	class ModLibrary
	{
	public:
		explicit ModLibrary(const std::string& gameFolder);

		std::string FolderOf(const Mod& mod) const;
		std::vector<ModPointer> All() const; // the newest first

		bool Has(const Mod& mod) const { return Find(mod) < m_mods.size(); }

		bool IsOn(const Mod& mod) const;

		void Add(ModPointer mod); // its files are in its folder now
		void Turn(const Mod& mod, bool on);
		void Delete(const Mod& mod);
		ModPointer RivalOf(const Mod& mod) const; // another one that is on and has some of the same files, or nullptr

		// For the game, to go after its other options: the folders of those that are on, in their order.
		std::string Environment() const;

	private:
		struct Kept
		{
			ModPointer mod;
			bool isOn;
		};

		size_t Find(const Mod& mod) const; // past the end when it isn't there
		void Save() const;

		const std::string m_folder;
		std::vector<Kept> m_mods;
	};
} // namespace mods
