#include "service.h"
#include <algorithm>

namespace online
{
	namespace
	{
		const int64_t kGoneAfter = 10000;	// ms without a word from a player
		const int64_t kCookieTime = 20000;	// ms; a cookie is good for one to two of these
		const int kMostPackets = 1200;		// that a player may send, each second; a race of ten takes 540
		const int kMostBytes = 160 * 1024;	// the same; the game keeps itself under 32 kB
		const size_t kMostInList = 20;		// lobbies that one question gives
		const size_t kMostTexts = 12;		// that a lobby has
		const size_t kMostTextBytes = 700;	// all of a lobby's together
		const char kCodeLetters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // without those that look like another
		const int kCodeLength = 5;

		uint64_t Turn(uint64_t value, int bits)
		{
			return value << bits | value >> (64 - bits);
		}

		// SipHash-2-4, by Aumasson and Bernstein: nobody without the key can tell what it makes of something
		uint64_t Hash(const uint64_t key[2], const std::vector<uint8_t>& data)
		{
			uint64_t v0 = key[0] ^ 0x736f6d6570736575ull, v1 = key[1] ^ 0x646f72616e646f6dull;
			uint64_t v2 = key[0] ^ 0x6c7967656e657261ull, v3 = key[1] ^ 0x7465646279746573ull;
			const auto round = [&]
			{
				v0 += v1, v1 = Turn(v1, 13) ^ v0, v0 = Turn(v0, 32);
				v2 += v3, v3 = Turn(v3, 16) ^ v2;
				v0 += v3, v3 = Turn(v3, 21) ^ v0;
				v2 += v1, v1 = Turn(v1, 17) ^ v2, v2 = Turn(v2, 32);
			};
			for (size_t at = 0; at <= data.size(); at += 8)
			{
				uint64_t word = 0;
				const size_t left = std::min<size_t>(8, data.size() - at);
				for (size_t i = 0; i < left; ++i)
				{
					word |= static_cast<uint64_t>(data[at + i]) << (8 * i);
				}
				if (left < 8)
				{
					word |= static_cast<uint64_t>(data.size()) << 56;
				}
				v3 ^= word;
				round(), round();
				v0 ^= word;
			}
			v2 ^= 0xFF;
			round(), round(), round(), round();
			return v0 ^ v1 ^ v2 ^ v3;
		}

		std::string HostOf(const Address& address)
		{
			// (who has IPv6 has a whole network of 64 bits)
			const bool isV4 = !memcmp(address.m_bytes, Address::V4(0, 0).m_bytes, 12);
			return std::string(reinterpret_cast<const char*>(address.m_bytes), isV4 ? 16 : 8);
		}
	} // namespace

	struct Service::Player
	{
		uint64_t m_token, m_number, m_nonce, m_content;
		std::string m_name;
		Address m_address;
		int64_t m_heard;
		int64_t m_awayUntil = 0; // (kGoAway)
		Mail m_mail;
		LobbyPointer m_lobby;
		int m_place = 0; // in the lobby
		int64_t m_second = 0;
		int m_packets = 0, m_bytes = 0; // in that second
		int m_lists = 0;
		std::string m_host; // of the address that it came from first
	};

	struct Service::Lobby
	{
		uint64_t m_number, m_content, m_gameServer = 0;
		uint8_t m_type, m_most;
		std::string m_code;
		Player* m_members[kMostMembers] = {};
		unsigned m_cameAs[kMostMembers] = {}; // the how manieth each was
		unsigned m_came = 0;
		int m_owner = 0;
		Texts m_texts;

		int Count() const { return static_cast<int>(std::count_if(m_members, m_members + kMostMembers, [](Player* one) { return one; })); }

		// What its members know of it.
		void WriteState(Writer& to) const
		{
			to.Number(kState).Number(m_number).Number(static_cast<uint8_t>(m_owner)).Number(m_gameServer);
			to.Number(m_most).Number(static_cast<uint8_t>(Count()));
			for (int i = 0; i < kMostMembers; ++i)
			{
				if (m_members[i])
				{
					to.Number(static_cast<uint8_t>(i)).Number(m_members[i]->m_number).Text(m_members[i]->m_name);
				}
			}
			Write(to, m_texts);
		}

		// What those know who look for one.
		void WriteForList(Writer& to) const
		{
			to.Number(m_number).Number(static_cast<uint8_t>(Count()));
			Write(to, m_texts);
		}

		bool IsOpenFor(uint64_t content) const { return m_content == content && m_gameServer && Count() < m_most; }
	};

	Service::Service(SendFunction send, const Options& options)
		: m_send(std::move(send)), m_options(options), m_secret{RandomNumber(), RandomNumber()}
	{
	}

	Service::~Service() {}

	Service::Numbers Service::GetNumbers() const
	{
		return {m_players.size(), m_lobbies.size(), m_packets, m_bytes};
	}

	void Service::Take(const Address& from, uint8_t* data, size_t size, int64_t now)
	{
		if (!size || size > kMostPacket)
		{
			return;
		}
		Reader packet(data, size);
		const uint8_t kind = packet.Number<uint8_t>();
		if (kind == kHello)
		{
			TakeHello(from, packet, now);
			return;
		}
		if (kind == kFind)
		{
			TakeFind(from, packet);
			return;
		}
		if (kind != kGame && kind != kMail && kind != kBye)
		{
			return;
		}
		const uint64_t token = packet.Number<uint64_t>();
		const auto found = m_players.find(token);
		if (!packet.IsGood())
		{
			return;
		}
		if (found == m_players.end())
		{
			if (kind == kMail) // (one answer a second at most, and smaller than what came)
			{
				Writer bye;
				bye.Number(kBye).Number(token);
				m_send(from, bye.m_bytes.data(), bye.m_bytes.size());
			}
			return;
		}
		if (kind == kBye)
		{
			Remove(token);
			return;
		}
		Player& player = *found->second;
		if (now - player.m_second >= 1000)
		{
			player.m_second = now;
			player.m_packets = player.m_bytes = player.m_lists = 0;
		}
		player.m_bytes += static_cast<int>(size);
		if (++player.m_packets > kMostPackets || player.m_bytes > kMostBytes)
		{
			return;
		}
		player.m_heard = now;
		player.m_address = from; // (another one when the phone goes from wifi to the mobile network)
		if (kind == kGame)
		{
			TakeGame(player, data, size, now);
		}
		else
		{
			TakeMail(player, packet, now);
		}
	}

	// ---- getting known

	// It changes with the time, and nobody else can make it.
	uint64_t Service::CookieFor(const Address& address, int64_t slot) const
	{
		Writer text;
		text.Bytes(address.m_bytes, sizeof address.m_bytes).Number(address.m_port).Number(slot);
		return Hash(m_secret, text.m_bytes);
	}

	void Service::Refuse(const Address& to, uint64_t nonce, Refusal reason)
	{
		Writer answer;
		answer.Number(kRefuse).Number(nonce).Number(reason);
		m_send(to, answer.m_bytes.data(), answer.m_bytes.size());
	}

	void Service::TakeHello(const Address& from, Reader& packet, int64_t now)
	{
		if (packet.Left() + 1 < kLeastHello || packet.Number<uint32_t>() != kMagic)
		{
			return;
		}
		const uint8_t version = packet.Number<uint8_t>();
		const uint64_t nonce = packet.Number<uint64_t>(), cookie = packet.Number<uint64_t>();
		if (version != kVersion)
		{
			Refuse(from, nonce, kOtherVersion);
			return;
		}
		const int64_t slot = now / kCookieTime;
		if (cookie != CookieFor(from, slot) && cookie != CookieFor(from, slot - 1))
		{
			Writer answer;
			answer.Number(kChallenge).Number(nonce).Number(CookieFor(from, slot));
			m_send(from, answer.m_bytes.data(), answer.m_bytes.size());
			return;
		}
		const uint64_t number = packet.Number<uint64_t>(), content = packet.Number<uint64_t>();
		const std::string name = CleanName(packet.Text(kMostName));
		if (!packet.IsGood() || !number || (number & kIsGameServer))
		{
			return;
		}
		uint64_t token = 0;
		const auto known = m_tokens.find(number);
		if (known != m_tokens.end())
		{
			const Player& before = *m_players[known->second];
			if (before.m_nonce == nonce) // the welcome was lost
			{
				token = before.m_token;
			}
			else if (HostOf(before.m_address) == HostOf(from)) // the same phone, whose connection broke
			{
				Remove(known->second);
			}
			else
			{
				Refuse(from, nonce, kPlayerIsThere);
				return;
			}
		}
		if (!token)
		{
			int& sameHost = m_perAddress[HostOf(from)];
			if (m_players.size() >= m_options.m_mostPlayers || sameHost >= m_options.m_mostPerAddress)
			{
				Refuse(from, nonce, kIsFull);
				return;
			}
			++sameHost;
			do
			{
				token = RandomNumber();
			} while (!token || m_players.count(token));
			std::unique_ptr<Player> player(new Player);
			player->m_token = token;
			player->m_number = number;
			player->m_nonce = nonce;
			player->m_content = content;
			player->m_name = name;
			player->m_address = from;
			player->m_heard = now;
			player->m_host = HostOf(from);
			m_tokens[number] = token;
			m_players[token] = std::move(player);
		}
		Writer answer;
		answer.Number(kWelcome).Number(nonce).Number(token);
		m_send(from, answer.m_bytes.data(), answer.m_bytes.size());
	}

	void Service::Remove(uint64_t token)
	{
		const auto found = m_players.find(token);
		Player& player = *found->second;
		Leave(player);
		const auto sameHost = m_perAddress.find(player.m_host);
		if (!--sameHost->second)
		{
			m_perAddress.erase(sameHost);
		}
		m_tokens.erase(player.m_number);
		m_players.erase(found);
	}

	void Service::Update(int64_t now)
	{
		std::vector<uint64_t> gone;
		for (const auto& one : m_players)
		{
			Player& player = *one.second;
			if (now - player.m_heard > kGoneAfter && now > player.m_awayUntil)
			{
				gone.push_back(one.first);
				continue;
			}
			if (player.m_mail.Wait(now))
			{
				continue;
			}
			Writer packet;
			packet.Number(kMail).Number(player.m_token);
			if (player.m_mail.Write(packet, now))
			{
				m_send(player.m_address, packet.m_bytes.data(), packet.m_bytes.size());
			}
		}
		for (const uint64_t token : gone)
		{
			Remove(token);
		}
	}

	// ---- the race

	// On to the other one, in the same packet, with that one's token and from whom it is. The game sends these all the
	// time and can do without some of them, so they aren't kept.
	void Service::TakeGame(Player& player, uint8_t* data, size_t size, int64_t)
	{
		const size_t kTokenAt = 1, kMemberAt = 9, kHead = 12;
		if (size <= kHead || size > kHead + kMostGamePacket || !player.m_lobby || data[kMemberAt] >= kMostMembers)
		{
			return;
		}
		const Player* const to = player.m_lobby->m_members[data[kMemberAt]];
		if (!to || to == &player)
		{
			return;
		}
		for (int i = 0; i < 8; ++i)
		{
			data[kTokenAt + i] = static_cast<uint8_t>(to->m_token >> (8 * i));
		}
		data[kMemberAt] = static_cast<uint8_t>(player.m_place);
		m_send(to->m_address, data, size);
		++m_packets;
		m_bytes += size;
	}

	// The few packets of the game that have to arrive.
	void Service::Tell(Player& player, Reader& message)
	{
		const uint64_t to = message.Number<uint64_t>();
		const bool isFromGameServer = message.Number<uint8_t>() != 0;
		const uint16_t channel = message.Number<uint16_t>();
		if (!message.IsGood() || !player.m_lobby || !message.Left())
		{
			return;
		}
		for (Player* const member : player.m_lobby->m_members)
		{
			if (member && member != &player && member->m_number == (to & ~kIsGameServer))
			{
				Writer told;
				told.Number(kTold).Number(player.m_number | (isFromGameServer ? kIsGameServer : 0)).Number(to);
				told.Number(channel).Bytes(message.Rest(), message.Left());
				Put(*member, told);
			}
		}
	}

	// ---- lobbies

	void Service::Put(Player& player, const Writer& message)
	{
		player.m_mail.Put(message.m_bytes); // (who takes nothing any more is dropped soon)
	}

	void Service::TakeMail(Player& player, Reader& packet, int64_t now)
	{
		const uint64_t token = player.m_token;
		for (const std::vector<uint8_t>& message : player.m_mail.Read(packet))
		{
			if (!m_players.count(token))
			{
				return;
			}
			Reader reader(message.data(), message.size());
			TakeMessage(player, reader, now);
		}
	}

	void Service::TakeMessage(Player& player, Reader& message, int64_t now)
	{
		Lobby* const lobby = player.m_lobby.get();
		const bool isOwner = lobby && lobby->m_owner == player.m_place;
		switch (message.Number<uint8_t>())
		{
		case kCreateLobby:
		{
			const uint32_t question = message.Number<uint32_t>();
			const LobbyPointer made = std::make_shared<Lobby>();
			made->m_type = message.Number<uint8_t>();
			made->m_most = std::min<uint8_t>(std::max<uint8_t>(message.Number<uint8_t>(), 1), kMostMembers);
			made->m_content = player.m_content;
			do
			{
				made->m_number = RandomNumber() >> 1;
			} while (!made->m_number || m_lobbies.count(made->m_number));
			do
			{
				made->m_code.clear();
				uint64_t random = RandomNumber();
				for (int i = 0; i < kCodeLength; ++i, random >>= 5)
				{
					made->m_code += kCodeLetters[random & 31];
				}
			} while (m_codes.count(made->m_code));
			m_lobbies[made->m_number] = made;
			m_codes[made->m_code] = made->m_number;
			made->m_texts.emplace_back(kCode, made->m_code);
			Enter(player, question, made);
			break;
		}
		case kJoinLobby:
		{
			const uint32_t question = message.Number<uint32_t>();
			const auto found = m_lobbies.find(message.Number<uint64_t>());
			Enter(player, question, found == m_lobbies.end() ? nullptr : found->second);
			break;
		}
		case kLeaveLobby:
			Leave(player);
			break;
		case kGoAway:
			player.m_awayUntil = message.Number<uint8_t>() && lobby && lobby->Count() == 1 ? now + kLobbyWaitsFor : 0;
			break;
		case kSetData:
		{
			const std::string key = message.Text(kMostTextBytes), value = message.Text(kMostTextBytes);
			if (!isOwner || !message.IsGood() || key == kCode)
			{
				break;
			}
			Texts texts = lobby->m_texts;
			texts.erase(std::remove_if(texts.begin(), texts.end(), [&](const auto& text) { return text.first == key; }),
				texts.end());
			texts.emplace_back(key, value);
			size_t size = 0;
			for (const auto& text : texts)
			{
				size += text.first.size() + text.second.size();
			}
			const std::string* const before = Find(lobby->m_texts, key);
			if (texts.size() <= kMostTexts && size <= kMostTextBytes && !(before && *before == value))
			{
				lobby->m_texts = std::move(texts);
				TellState(*lobby);
			}
			break;
		}
		case kSetLimit:
			if (isOwner)
			{
				lobby->m_most = std::min<uint8_t>(std::max<uint8_t>(message.Number<uint8_t>(), 1), kMostMembers);
				TellState(*lobby);
			}
			break;
		case kSetGameServer:
			if (isOwner)
			{
				lobby->m_gameServer = message.Number<uint64_t>();
				TellState(*lobby);
			}
			break;
		case kGetList:
			GiveList(player, message);
			break;
		case kTell:
			Tell(player, message);
			break;
		}
	}

	void Service::Enter(Player& player, uint32_t question, const LobbyPointer& lobby)
	{
		const bool isIn = lobby && player.m_lobby == lobby;
		const bool mayEnter = lobby && lobby->m_content == player.m_content && lobby->Count() < lobby->m_most;
		if (!isIn && mayEnter)
		{
			Leave(player);
			int place = 0;
			while (lobby->m_members[place])
			{
				++place;
			}
			lobby->m_members[place] = &player;
			lobby->m_cameAs[place] = lobby->m_came++;
			player.m_lobby = lobby;
			player.m_place = place;
			TellState(*lobby);
		}
		Writer answer;
		answer.Number(kEntered).Number(question).Number<uint8_t>(isIn || mayEnter);
		Put(player, answer);
	}

	// When the owner goes, the lobby is that of who has been there longest.
	void Service::Leave(Player& player)
	{
		const LobbyPointer lobby = std::move(player.m_lobby);
		player.m_lobby = nullptr;
		if (!lobby)
		{
			return;
		}
		lobby->m_members[player.m_place] = nullptr;
		if (!lobby->Count())
		{
			m_codes.erase(lobby->m_code);
			m_lobbies.erase(lobby->m_number);
			return;
		}
		if (lobby->m_owner == player.m_place)
		{
			unsigned first = ~0u;
			for (int i = 0; i < kMostMembers; ++i)
			{
				if (lobby->m_members[i] && lobby->m_cameAs[i] < first)
				{
					first = lobby->m_cameAs[i];
					lobby->m_owner = i;
				}
			}
		}
		TellState(*lobby);
	}

	void Service::TellState(const Lobby& lobby)
	{
		Writer state;
		lobby.WriteState(state);
		for (Player* const member : lobby.m_members)
		{
			if (member)
			{
				Put(*member, state);
			}
		}
	}

	// The fullest lobbies come first: there the race starts soonest.
	void Service::GiveList(Player& player, Reader& message)
	{
		const uint32_t question = message.Number<uint32_t>();
		const Texts filters = ReadTexts(message);
		if (!message.IsGood() || ++player.m_lists > 4)
		{
			return;
		}
		std::vector<const Lobby*> fitting;
		for (const auto& one : m_lobbies)
		{
			const Lobby& lobby = *one.second;
			const auto fits = [&](const auto& filter)
			{
				const std::string* const text = Find(lobby.m_texts, filter.first);
				return text && *text == filter.second;
			};
			if (lobby.IsOpenFor(player.m_content) && std::all_of(filters.begin(), filters.end(), fits))
			{
				fitting.push_back(&lobby);
			}
		}
		const auto isFuller = [](const Lobby* a, const Lobby* b) { return a->Count() > b->Count(); };
		std::sort(fitting.begin(), fitting.end(), isFuller);
		fitting.resize(std::min(fitting.size(), kMostInList));

		size_t at = 0;
		do
		{
			Writer lobbies;
			uint8_t number = 0;
			for (; at < fitting.size(); ++at, ++number)
			{
				Writer one;
				fitting[at]->WriteForList(one);
				if (lobbies.m_bytes.size() + one.m_bytes.size() > kMostMessage - 16)
				{
					break;
				}
				lobbies.Bytes(one.m_bytes.data(), one.m_bytes.size());
			}
			Writer part;
			part.Number(kList).Number(question).Number<uint8_t>(at == fitting.size()).Number(number);
			part.Bytes(lobbies.m_bytes.data(), lobbies.m_bytes.size());
			Put(player, part);
		} while (at < fitting.size());
	}

	// (a phone has one lobby)
	void Service::TakeFind(const Address& from, Reader& packet)
	{
		if (!m_options.m_answersFind || packet.Left() + 1 < kLeastHello || packet.Number<uint32_t>() != kMagic ||
			packet.Number<uint8_t>() != kVersion)
		{
			return;
		}
		Writer answer;
		answer.Number(kFound).Number(packet.Number<uint32_t>());
		const uint64_t content = packet.Number<uint64_t>();
		for (const auto& one : m_lobbies)
		{
			if (one.second->IsOpenFor(content))
			{
				answer.Number<uint8_t>(1);
				one.second->WriteForList(answer);
				m_send(from, answer.m_bytes.data(), answer.m_bytes.size());
				return;
			}
		}
	}
} // namespace online
