// All that the game's packages and sound banks hold. The files stay mapped in memory: sounds are played from there.
#pragma once
#include "objects.h"
#include "package_file.h"
#include "vorbis_codebook.h"
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sound
{
	struct Bank
	{
		Id id = 0;
		Id language = 0; // 0: the same in every language
		std::shared_ptr<const FilePart> part; // where the next is
		const uint8_t* data = nullptr;
		size_t size = 0;
		int timesLoaded = 0; // by the game; 0: what is in it can't be played
	};

	struct Event
	{
		std::vector<Id> actions;
		std::vector<const Bank*> banks; // it can be posted when one of these is loaded
	};

	// The bytes of a sound.
	struct Media
	{
		const Bank* bank; // null: in a package, there without any bank
		Id language;
		size_t size;
		const uint8_t* data;                        // in the bank
		std::shared_ptr<const PackageFile> package; // or where it is in a package
		size_t offset;
	};

	// How long it takes to go from one state to another, in milliseconds.
	struct StateChange
	{
		int standard = 0;
		std::map<std::pair<Id, Id>, int> betweenTwo;
	};

	// How a sound gets softer and duller when something is in the way.
	struct BlockedCurves
	{
		Curve volume, lowPass; // by 0 (not) to 100 (wholly)
	};

	struct Wave;

	// Null when it is damaged.
	std::shared_ptr<const Wave> OpenWave(const Media& media, const CodebookSet& books);

	class Library
	{
	public:
		std::unordered_map<Id, std::unique_ptr<Node>> nodes;
		std::unordered_map<Id, std::unique_ptr<Bus>> buses;
		std::unordered_map<Id, Event> events;
		std::unordered_map<Id, Action> actions;
		std::unordered_map<Id, DialogueEvent> dialogues;
		std::unordered_map<Id, Properties> stateProperties;
		std::unordered_map<Id, StateChange> stateChanges; // by group
		std::unordered_map<Id, float> rtpcDefaults;
		std::unordered_map<Id, Attenuation> attenuations;
		std::unordered_map<Id, Effect> effects;
		std::unordered_map<Id, Shake> shakes;
		BlockedCurves obstruction; // something is between the sound and the listener, in the same room
		BlockedCurves occlusion;   // they are in different rooms
		float threshold = -48;     // decibels: what is softer isn't heard
		CodebookSet codebooks;     // to be given before anything is played

		std::unordered_map<Id, std::unique_ptr<Bank>> banks;
		std::unordered_multimap<Id, Media> bankMedia, packageMedia; // an id can be there in several languages and banks
		std::map<std::string, Id> languages;

		int misreadObjects = 0;
		std::vector<Id> firstMisread; // the first twenty

		// Adds a package. What its banks hold is known from then on, but counts only once the game loads them.
		// false: it isn't there, or isn't a package.
		bool AddPackage(const std::string& path);

		// To be called once all packages are there: finds the parents.
		void Link();

		Node* FindNode(Id id) const; // or null
		Bus* FindBus(Id id) const;   // or null

		// The bus that a node plays on, or null.
		Bus* BusOf(const Node* node) const;

		// The sound of a source: in this language, in none, or else in any. Null when no loaded bank has it.
		const Media* FindMedia(const Source& source, Id language) const;

	private:
		struct Head;
		struct PackageTable;

		void AddLanguages(const PackageTable& table);
		void AddBank(const PackageTable& table, uint32_t number);
		void AddMedia(const PackageTable& table, uint32_t number);
	};
} // namespace sound
