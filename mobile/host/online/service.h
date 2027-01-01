// The service that players meet at: it keeps the lobbies, and passes the game's packets on between those in one lobby.
// For play over the internet it runs on a server (server/main.cpp); for play in one network, in the phone of whoever
// made the lobby (client.cpp). Nobody gets to see another's address.
//
// It only thinks: packets come in by Take, and go out by the function that it was made with. One thread at a time.
#pragma once
#include "mail.h"
#include "socket.h"
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>

namespace online
{
	class Service
	{
	public:
		typedef std::function<void(const Address&, const void*, size_t)> SendFunction;

		struct Options
		{
			bool m_answersFind = false; // tells anybody who asks which lobbies there are, as a phone does
			size_t m_mostPlayers = 2000;
			int m_mostPerAddress = 40; // (a mobile network has many players behind one address)
		};

		struct Numbers
		{
			size_t m_players, m_lobbies;
			uint64_t m_packets, m_bytes; // passed on since the start
		};

		Service(SendFunction send, const Options& options);
		~Service();

		// A packet that came in. What is in it may be changed.
		void Take(const Address& from, uint8_t* data, size_t size, int64_t now);

		// To be called every few milliseconds: sends the mail, and drops who hasn't been heard of.
		void Update(int64_t now);

		Numbers GetNumbers() const;

	private:
		struct Lobby;
		struct Player;
		typedef std::shared_ptr<Lobby> LobbyPointer;

		void TakeHello(const Address& from, Reader& packet, int64_t now);
		void TakeFind(const Address& from, Reader& packet);
		void TakeGame(Player& player, uint8_t* data, size_t size, int64_t now);
		void TakeMail(Player& player, Reader& packet, int64_t now);
		void TakeMessage(Player& player, Reader& message, int64_t now);
		void Tell(Player& player, Reader& message);
		void GiveList(Player& player, Reader& message);

		uint64_t CookieFor(const Address& address, int64_t slot) const;
		void Refuse(const Address& to, uint64_t nonce, Refusal reason);
		void Put(Player& player, const Writer& message);
		void Enter(Player& player, uint32_t question, const LobbyPointer& lobby);
		void Leave(Player& player);
		void TellState(const Lobby& lobby);
		void Remove(uint64_t token);

		const SendFunction m_send;
		const Options m_options;
		const uint64_t m_secret[2];
		std::unordered_map<uint64_t, std::unique_ptr<Player>> m_players; // by token
		std::unordered_map<uint64_t, uint64_t> m_tokens;				 // by the player's number
		std::map<std::string, int> m_perAddress;
		std::unordered_map<uint64_t, LobbyPointer> m_lobbies;
		std::map<std::string, uint64_t> m_codes; // the lobby's number
		uint64_t m_packets = 0, m_bytes = 0;
	};
} // namespace online
