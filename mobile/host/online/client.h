// A phone's side of playing together: it finds lobbies, is in one, and sends and gets the game's packets. Over the
// internet by the service on a server; or within one network, where whoever makes a lobby runs the same service in its own phone.
//
// The game asks and goes on; a thread here does the work, and the answers come as events. All functions may be called
// from any thread.
#pragma once
#include "service.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace online
{
	struct Event
	{
		enum Kind
		{
			kListIsThere, // m_count lobbies, to be asked with LobbyInList; isGood tells whether the question was answered
			kIsInLobby,	  // or not, when isGood is false
			kTextsChanged // of the lobby that the player is in
		};

		Kind m_kind;
		bool m_isGood;
		uint32_t m_question;
		uint64_t m_lobby;
		int m_count;
	};

	struct GamePacket
	{
		uint64_t m_from;
		std::vector<uint8_t> m_data;
	};

	class Client
	{
	public:
		struct Options
		{
			std::string m_server; // its name; empty: play within one network
			uint16_t m_port = kPort;
			std::string m_name = "Player";
			uint64_t m_content = 0;						  // tells what has to be the same with all who race together
			void (*m_say)(const std::string&) = nullptr; // for the log
		};

		explicit Client(const Options& options);
		~Client();

		// Is there a way to play now: a network; or a service, as long as it wasn't looked for in vain? It is only looked
		// for when the player wants something of it.
		bool IsReady();

		uint64_t Number() const { return m_number; } // the player's; the same as long as the game runs

		const std::string& Name() const { return m_options.m_name; }

		// The game stands still, as the app is in the background: who stays there for some seconds is gone for the
		// others.
		void SetAway(bool isAway);

		// Each gives the number of the question, which comes back with the event.
		uint32_t AskForList(const Texts& filters);
		uint32_t CreateLobby(uint8_t type, uint8_t most);
		uint32_t JoinLobby(uint64_t lobby);

		uint64_t LobbyInList(int place) const;

		// Of a lobby that is in the list, or that the player is in.
		std::string LobbyText(uint64_t lobby, const std::string& key) const;

		// Of the one that the player is in: other numbers give nothing.
		void Leave(uint64_t lobby);
		void SetText(uint64_t lobby, const std::string& key, const std::string& value);
		void SetLimit(uint64_t lobby, uint8_t most);
		void SetGameServer(uint64_t lobby, uint64_t server);
		uint64_t GameServer(uint64_t lobby) const;
		uint64_t Owner(uint64_t lobby) const;
		std::vector<uint64_t> Members(uint64_t lobby) const;
		std::string NameOf(uint64_t player) const;
		uint64_t CurrentLobby() const;

		// The game's packets. Those for the server of the race, and from it, are apart from the others.
		bool Send(uint64_t to, bool isFromGameServer, uint16_t channel, const void* data, size_t size, bool hasToArrive);
		size_t NextSize(bool isForGameServer, uint16_t channel) const; // 0 when there is none
		bool Next(bool isForGameServer, uint16_t channel, GamePacket* packet);

		bool NextEvent(Event* event);

	private:
		struct Seen // a lobby in the list
		{
			uint64_t m_number;
			int m_members;
			Texts m_texts;
			Address m_at; // within one network
		};

		struct Member
		{
			int m_place;
			uint64_t m_number;
			std::string m_name;
		};

		struct Current // the lobby that the player is in
		{
			uint64_t m_number = 0, m_gameServer = 0;
			int m_owner = 0;
			std::vector<Member> m_members;
			Texts m_texts;
		};

		struct Question // that waits for its answer
		{
			uint32_t m_number;
			Event::Kind m_kind;
			int64_t m_until;
		};

		enum State
		{
			kAway,	// no service to talk to
			kKnocks, // says hello
			kIsIn
		};

		struct Box
		{
			bool m_isForGameServer;
			uint16_t m_channel;
			std::deque<GamePacket> m_packets;
		};

		void Run();
		void Connect(const Address& to);
		void Lose(const char* why);
		void Take(const Address& from, uint8_t* data, size_t size, int64_t now);
		void TakeMessage(Reader& message);
		void TakeState(Reader& message);
		void TakeList(Reader& message, const Address& from);
		void Update(int64_t now);
		void TellAway(int64_t now);
		void UpdateAnswers(int64_t now);
		void UpdateFinding(int64_t now);
		void Want();
		void LookForService(int64_t now);
		void SayHello(int64_t now);
		void RunService();
		void StopService();

		uint32_t Ask(Event::Kind kind, Writer message, int64_t patience);
		void Answer(uint32_t question, bool isGood, uint64_t lobby, int count);
		void PutIn(uint64_t from, bool isForGameServer, uint16_t channel, const void* data, size_t size);
		void Put(const Writer& message);
		const Texts* TextsOf(uint64_t lobby) const;
		void Say(const std::string& text) const;
		bool IsNear() const { return m_options.m_server.empty(); }

		const Options m_options;
		const uint64_t m_number;
		std::atomic<bool> m_isReady{false}, m_goesOn{true};

		mutable std::mutex m_lock; // for all that follows
		Socket m_socket;
		State m_state = kAway;
		Address m_service;
		uint64_t m_nonce = 0, m_cookie = 0, m_token = 0;
		int64_t m_heard = 0, m_awaySince = 0, m_mayBeAway = 0, m_nextHello = 0, m_nextLook = 0;
		bool m_isAway = false; // and the service knows
		bool m_lostLobby = false; // and the game doesn't know yet
		int64_t m_toldOfLoss = 0;
		std::vector<Address> m_addresses; // of the service, to try one after the other
		size_t m_address = 0;
		bool m_addressesAreNew = false;
		std::unique_ptr<Mail> m_mail;
		std::vector<Writer> m_before; // messages for when the service knows this player
		int64_t m_wantedUntil = 0;	  // the service, over the internet
		int64_t m_lookedInVain = 0;	  // when that was

		uint32_t m_lastQuestion = 0;
		std::vector<Question> m_questions;
		std::deque<Event> m_events;
		std::vector<Seen> m_list, m_listToBe;
		Current m_current;
		std::vector<Box> m_boxes;

		// looking for lobbies within one network
		uint32_t m_finding = 0; // the question, 0 when there is none
		Texts m_filters;
		int64_t m_findUntil = 0, m_nextFind = 0;
		std::vector<Address> m_toFind; // still to be asked

		std::unique_ptr<Socket> m_ownSocket; // of the service in this phone
		std::thread m_ownService;
		std::atomic<bool> m_serviceGoesOn{false};

		std::thread m_resolver;
		std::thread m_thread;
	};
} // namespace online
