// What phones and the service send each other to play together: the kinds of packets, and how numbers and texts lie in
// them. Everything that comes in may be from anybody, so a Reader never goes past the end: it gives zeroes from then on,
// and IsGood says whether all was there.
//
// Nothing here or in service, mail and socket needs the game or the app: server/main.cpp is made of the same files.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace online
{
	const uint32_t kMagic = 0x4F4D5453; // "STMO"
	const uint8_t kVersion = 1;			// phones with another one can't play together
	const uint16_t kPort = 27462;		// of the service, also of the one in a phone
	const int kPortsOfPhones = 4;		// (the next ones are for a second game on the same device)

	const size_t kMostPacket = 1240;	 // in bytes: goes through any network in one piece, with what the system adds
	const size_t kMostGamePacket = 1200; // the game's own limit
	const size_t kMostMessage = 1100;	 // of a message that has to arrive (mail.h)
	const size_t kMostName = 31;
	const size_t kLeastHello = 64; // a hello or a find is never smaller than its answer, so nobody can use the service
								   // to send a lot to somebody else
	const int kMostMembers = 10;
	const int64_t kLobbyWaitsFor = 180000; // ms, for a player who was alone in it and went to send a friend the code
	const char kCode[] = "code"; // the name of a lobby's code among its data

	// The first byte of a packet. What follows, in this order:
	enum PacketKind : uint8_t
	{
		kHello = 'H',	  // magic, version, nonce u64, cookie u64, player u64, content u64, name; filled up to kLeastHello
		kChallenge = 'C', // nonce, cookie: to be sent back in a hello, which shows that the sender's address is real
		kWelcome = 'W',	  // nonce, token u64: from then on each packet, both ways, begins with that token
		kRefuse = 'X',	  // nonce, reason u8
		kGame = 'D',	  // token, member u8 (to whom; from whom when it arrives), channel u16, the game's packet
		kMail = 'R',	  // token, and what mail.h says: messages that have to arrive
		kBye = 'Q',		  // token: the player is gone; or the service doesn't know that token
		kFind = 'F',	  // magic, version, question u32, content u64; filled up. Only a phone answers it
		kFound = 'L'	  // question u32, lobbies as in kList
	};

	enum Refusal : uint8_t
	{
		kOtherVersion = 1,
		kIsFull = 2,
		kPlayerIsThere = 3
	};

	// The first byte of a message in the mail. To the service:
	enum Request : uint8_t
	{
		kCreateLobby = 1, // question u32, type u8, most members u8
		kJoinLobby,		  // question, lobby u64
		kLeaveLobby,
		kSetData,		// key, value: only the owner may, as with the next two
		kSetLimit,		// most members u8
		kSetGameServer, // server u64
		kGetList,		// question, number of filters u8, and for each: key, value
		kTell,			// to u64, from the server of the race? u8, channel u16, the game's packet
		kGoAway			// is it so? u8: the app is in the background, where the system may take the network from it
	};

	// From the service:
	enum Answer : uint8_t
	{
		kEntered = 100, // question, is it so? u8: the player is in the lobby of the kState that came before
		kState,			// a lobby: see Lobby::Write
		kList,			// question, is it the last part? u8, number u8, and for each: lobby u64, members u8, data. The data
						// has the lobby's code too, as "code": a friend asks for the lobby with that
		kTold			// from u64, to u64, channel u16, the game's packet
	};

	// The server of a race is the host's phone as well: it has the host's number with this bit.
	const uint64_t kIsGameServer = 1ull << 63;

	class Writer
	{
	public:
		template <class T>
		Writer& Number(T value)
		{
			for (size_t i = 0; i < sizeof value; ++i)
			{
				m_bytes.push_back(static_cast<uint8_t>(static_cast<uint64_t>(value) >> (8 * i)));
			}
			return *this;
		}

		Writer& Bytes(const void* data, size_t size)
		{
			const uint8_t* const first = static_cast<const uint8_t*>(data);
			m_bytes.insert(m_bytes.end(), first, first + size);
			return *this;
		}

		Writer& Text(const std::string& text) // at most 65535 bytes
		{
			return Number<uint16_t>(static_cast<uint16_t>(text.size())).Bytes(text.data(), text.size());
		}

		void FillTo(size_t size)
		{
			if (m_bytes.size() < size)
			{
				m_bytes.resize(size);
			}
		}

		std::vector<uint8_t> m_bytes;
	};

	class Reader
	{
	public:
		Reader(const void* data, size_t size) : m_next(static_cast<const uint8_t*>(data)), m_left(size) {}

		template <class T>
		T Number()
		{
			uint64_t value = 0;
			if (Has(sizeof(T)))
			{
				for (size_t i = 0; i < sizeof(T); ++i)
				{
					value |= static_cast<uint64_t>(m_next[i]) << (8 * i);
				}
				Skip(sizeof(T));
			}
			return static_cast<T>(value);
		}

		std::string Text(size_t most)
		{
			const size_t size = Number<uint16_t>();
			if (size > most)
			{
				m_isGood = false;
			}
			if (!Has(size))
			{
				return "";
			}
			const std::string text(reinterpret_cast<const char*>(m_next), size);
			Skip(size);
			return text;
		}

		const uint8_t* Rest() const { return m_next; }

		size_t Left() const { return m_left; }

		void Skip(size_t size)
		{
			m_next += size;
			m_left -= size;
		}

		bool Has(size_t size)
		{
			m_isGood = m_isGood && size <= m_left;
			return m_isGood;
		}

		bool IsGood() const { return m_isGood; }

	private:
		const uint8_t* m_next;
		size_t m_left;
		bool m_isGood = true;
	};

	typedef std::vector<std::pair<std::string, std::string>> Texts; // by name

	inline const std::string* Find(const Texts& texts, const std::string& key)
	{
		for (const auto& text : texts)
		{
			if (text.first == key)
			{
				return &text.second;
			}
		}
		return nullptr;
	}

	inline void Write(Writer& to, const Texts& texts)
	{
		to.Number(static_cast<uint8_t>(texts.size()));
		for (const auto& text : texts)
		{
			to.Text(text.first).Text(text.second);
		}
	}

	inline Texts ReadTexts(Reader& from)
	{
		Texts texts;
		for (int left = from.Number<uint8_t>(); left > 0 && from.IsGood(); --left)
		{
			const std::string key = from.Text(kMostMessage);
			texts.emplace_back(key, from.Text(kMostMessage));
		}
		return texts;
	}

	// (a player's or a lobby's name as it may be shown: no line ends and the like)
	inline std::string CleanName(std::string name)
	{
		for (char& letter : name)
		{
			if (static_cast<unsigned char>(letter) < ' ' || letter == 0x7F)
			{
				letter = ' ';
			}
		}
		return name.empty() ? "Player" : name;
	}
} // namespace online
