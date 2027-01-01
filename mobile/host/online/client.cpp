#include "client.h"
#include <algorithm>

namespace online
{
	namespace
	{
		const int64_t kQuestionTakes = 6000;	 // ms, at most
		const int64_t kFindTakes = 1500;		 // for the phones nearby to answer
		const int64_t kFindAgain = 500;
		const int64_t kHelloAgain = 400;
		const int64_t kTryAddressFor = 2500;	 // before the next one
		const int64_t kServiceIsGoneAfter = 8000;
		const int64_t kPlayerIsGoneAfter = 6000;  // in the background, when others wait for this one
		const int64_t kAwayFrom = 500;
		const int64_t kTellsOfLoss = 2000;
		const int64_t kWantedFor = 60000;	// the service, after the last that was asked of it outside a lobby
		const int64_t kVainFor = 20000;		// how long the game hears that there is none, after it was looked for in vain
		const int kMostPacketsInBox = 1024;
		const int kFindAtOnce = 24; // packets; more would be lost while the system looks for the devices
		const int kSweptBits = 24;	// of a large network only the part with these first bits is asked phone by phone

		uint64_t NewNumber()
		{
			return (RandomNumber() >> 1) | 1;
		}
	} // namespace

	Client::Client(const Options& options) : m_options(options), m_number(NewNumber())
	{
		m_isReady = !IsNear();
		m_thread = std::thread([this] { Run(); });
	}

	Client::~Client()
	{
		m_goesOn = false;
		m_thread.join();
		if (m_resolver.joinable())
		{
			m_resolver.join();
		}
		Lose(nullptr);
		StopService();
	}

	void Client::Say(const std::string& text) const
	{
		if (m_options.m_say)
		{
			m_options.m_say(text);
		}
	}

	// Steam would tell the game that it isn't logged on any more, and then the game leaves the lobby and says why. It asks
	// each frame, but not while the app is in the background.
	bool Client::IsReady()
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (m_lostLobby)
		{
			const int64_t now = Milliseconds();
			m_toldOfLoss = m_toldOfLoss ? m_toldOfLoss : now;
			m_lostLobby = now - m_toldOfLoss < kTellsOfLoss;
			m_toldOfLoss = m_lostLobby ? m_toldOfLoss : 0;
		}
		return m_isReady && !m_lostLobby;
	}

	void Client::SetAway(bool isAway)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		m_awaySince = isAway ? Milliseconds() : 0;
	}

	// ---- the thread

	void Client::Run()
	{
		while (m_goesOn)
		{
			{
				const std::lock_guard<std::mutex> guard(m_lock);
				Update(Milliseconds());
			}
			if (!m_socket.IsOpen())
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(200));
				continue;
			}
			uint8_t data[2048];
			Address from;
			int size = m_socket.Receive(data, sizeof data, &from, 10);
			while (size >= 0) // all that is there
			{
				if (size > 0)
				{
					const std::lock_guard<std::mutex> guard(m_lock);
					Take(from, data, static_cast<size_t>(size), Milliseconds());
				}
				size = m_socket.Receive(data, sizeof data, &from, 0);
			}
			if (m_socket.IsBroken()) // (Update opens another one; the service knows this player by more than the address)
			{
				const std::lock_guard<std::mutex> guard(m_lock);
				m_socket.Close();
			}
		}
	}

	void Client::Update(int64_t now)
	{
		if (!m_socket.IsOpen())
		{
			if (!m_socket.Open(0, IsNear()) && !m_socket.Open(0, true))
			{
				return;
			}
		}
		TellAway(now);
		if (m_isAway && now - m_awaySince > m_mayBeAway)
		{
			if (m_state == kIsIn)
			{
				Lose("the app is in the background");
			}
			return;
		}
		if (IsNear())
		{
			if (now >= m_nextLook)
			{
				m_isReady = !NearbyNetworks().empty();
				m_nextLook = now + 2000;
			}
		}
		else
		{
			if (m_current.m_number)
			{
				m_wantedUntil = now + kWantedFor;
			}
			if (now < m_wantedUntil)
			{
				LookForService(now);
			}
			else if (m_state != kAway)
			{
				Lose(nullptr);
			}
			m_isReady = m_state == kIsIn || !m_lookedInVain || now - m_lookedInVain > kVainFor;
		}
		if (m_state == kKnocks)
		{
			SayHello(now);
		}
		if (m_state == kIsIn)
		{
			if (now - m_heard > kServiceIsGoneAfter && !m_isAway)
			{
				Lose("the service doesn't answer any more");
			}
			else
			{
				Writer packet;
				packet.Number(kMail).Number(m_token);
				if (m_mail->Write(packet, now))
				{
					m_socket.Send(m_service, packet.m_bytes.data(), packet.m_bytes.size());
				}
			}
		}
		UpdateFinding(now);
		UpdateAnswers(now);
	}

	// The game waits for the app before each frame, and mostly goes on at once: that isn't being away.
	void Client::TellAway(int64_t now)
	{
		const bool isAway = m_awaySince && (m_isAway || now - m_awaySince > kAwayFrom);
		if (isAway == m_isAway)
		{
			return;
		}
		m_isAway = isAway;
		m_heard = now; // (the service has time to answer when the network was gone)
		m_mayBeAway = m_current.m_members.size() == 1 ? kLobbyWaitsFor : kPlayerIsGoneAfter;
		if (m_state == kIsIn && m_current.m_number)
		{
			Put(Writer().Number(kGoAway).Number<uint8_t>(isAway));
		}
	}

	// ---- the service

	void Client::Connect(const Address& to)
	{
		m_service = to;
		m_state = kKnocks;
		m_nonce = RandomNumber();
		m_cookie = m_token = 0;
		m_nextHello = 0;
		m_mail.reset(new Mail);
	}

	void Client::Lose(const char* why)
	{
		if (m_state == kIsIn)
		{
			Writer bye;
			bye.Number(kBye).Number(m_token);
			m_socket.Send(m_service, bye.m_bytes.data(), bye.m_bytes.size());
		}
		if (why)
		{
			Say(std::string("online: ") + why);
		}
		m_state = kAway;
		m_service = Address();
		m_lostLobby = m_lostLobby || (why && m_current.m_number);
		m_current = Current();
		m_before.clear();
		m_boxes.clear();
		m_nextLook = 0;
	}

	void Client::Want()
	{
		if (!IsNear())
		{
			m_wantedUntil = Milliseconds() + kWantedFor;
		}
	}

	// Over the internet there is one service. Who plays alone never talks to it.
	void Client::LookForService(int64_t now)
	{
		if (m_addressesAreNew)
		{
			m_addressesAreNew = false;
			m_address = 0;
			m_resolver.join();
		}
		if (m_state != kAway || now < m_nextLook)
		{
			return;
		}
		if (m_address < m_addresses.size())
		{
			Connect(m_addresses[m_address++]);
			m_nextLook = now + kTryAddressFor;
			return;
		}
		if (!m_resolver.joinable())
		{
			m_nextLook = now + 3000;
			m_addresses.clear();
			m_resolver = std::thread(
				[this]
				{
					std::vector<Address> found = Resolve(m_options.m_server, m_options.m_port);
					const std::lock_guard<std::mutex> guard(m_lock);
					m_addresses = std::move(found);
					m_addressesAreNew = true;
					m_nextLook = m_addresses.empty() ? Milliseconds() + 3000 : 0;
				});
		}
	}

	void Client::SayHello(int64_t now)
	{
		if (!IsNear() && now >= m_nextLook)
		{
			m_state = kAway; // (the next address)
			return;
		}
		if (now < m_nextHello)
		{
			return;
		}
		Writer hello;
		hello.Number(kHello).Number(kMagic).Number(kVersion).Number(m_nonce).Number(m_cookie).Number(m_number);
		hello.Number(m_options.m_content).Text(m_options.m_name.substr(0, kMostName)).FillTo(kLeastHello);
		m_socket.Send(m_service, hello.m_bytes.data(), hello.m_bytes.size());
		m_nextHello = now + kHelloAgain;
	}

	// The same service, in this phone, for the lobby that its player makes.
	void Client::RunService()
	{
		StopService();
		m_ownSocket.reset(new Socket);
		uint16_t port = kPort;
		while (!m_ownSocket->Open(port, true))
		{
			if (++port == kPort + kPortsOfPhones)
			{
				m_ownSocket.reset();
				return;
			}
		}
		m_serviceGoesOn = true;
		m_ownService = std::thread(
			[this, port]
			{
				Socket& socket = *m_ownSocket;
				Service::Options options;
				options.m_answersFind = true;
				options.m_mostPlayers = kMostMembers;
				Service service([&](const Address& to, const void* data, size_t size) { socket.Send(to, data, size); }, options);
				while (m_serviceGoesOn)
				{
					uint8_t data[2048];
					Address from;
					const int size = socket.Receive(data, sizeof data, &from, 10);
					if (socket.IsBroken() && !socket.Open(port, true))
					{
						std::this_thread::sleep_for(std::chrono::milliseconds(200));
					}
					if (size > 0)
					{
						service.Take(from, data, static_cast<size_t>(size), Milliseconds());
					}
					service.Update(Milliseconds());
				}
			});
		Connect(Address::V4(0x7F000001, port));
	}

	void Client::StopService()
	{
		if (m_ownService.joinable())
		{
			m_serviceGoesOn = false;
			m_ownService.join();
			m_ownSocket.reset();
		}
	}

	// ---- what comes in

	void Client::Take(const Address& from, uint8_t* data, size_t size, int64_t now)
	{
		Reader packet(data, size);
		const uint8_t kind = packet.Number<uint8_t>();
		if (kind == kFound && IsNear())
		{
			TakeList(packet, from);
			return;
		}
		if (m_state == kAway || from != m_service)
		{
			return;
		}
		const uint64_t which = packet.Number<uint64_t>();
		if (!packet.IsGood())
		{
			return;
		}
		if (m_state == kKnocks && which == m_nonce)
		{
			if (kind == kChallenge)
			{
				m_cookie = packet.Number<uint64_t>();
				m_nextHello = 0;
				SayHello(now);
			}
			else if (kind == kWelcome)
			{
				m_token = packet.Number<uint64_t>();
				m_state = kIsIn;
				m_heard = now;
				m_lookedInVain = 0;
				for (Writer& message : m_before)
				{
					m_mail->Put(std::move(message.m_bytes));
				}
				m_before.clear();
			}
			else if (kind == kRefuse)
			{
				const uint8_t reason = packet.Number<uint8_t>();
				Lose(reason == kOtherVersion ? "this version of the app can't play with the others any more"
					 : reason == kIsFull	 ? "the service is full"
											 : "this player is there already");
				m_nextLook = now + 5000;
			}
			return;
		}
		if (m_state != kIsIn || which != m_token)
		{
			return;
		}
		m_heard = now;
		if (kind == kBye)
		{
			Lose("the service doesn't know this player any more");
		}
		else if (kind == kMail)
		{
			for (const std::vector<uint8_t>& message : m_mail->Read(packet))
			{
				Reader reader(message.data(), message.size());
				TakeMessage(reader);
			}
		}
		else if (kind == kGame)
		{
			const int place = packet.Number<uint8_t>();
			const uint16_t channel = packet.Number<uint16_t>();
			for (const Member& member : m_current.m_members)
			{
				if (member.m_place == place && packet.IsGood())
				{
					PutIn(member.m_number, false, channel, packet.Rest(), packet.Left());
				}
			}
		}
	}

	// The game would wait for ever for a packet that is larger than it can read, so those don't get to it.
	void Client::PutIn(uint64_t from, bool isForGameServer, uint16_t channel, const void* data, size_t size)
	{
		const size_t kMostOnFirst = 256; // on channel 0, where a race's server and its players meet
		if (!size || size > (channel ? kMostGamePacket : kMostOnFirst))
		{
			return;
		}
		Box* box = nullptr;
		for (Box& one : m_boxes)
		{
			if (one.m_isForGameServer == isForGameServer && one.m_channel == channel)
			{
				box = &one;
			}
		}
		if (!box)
		{
			if (m_boxes.size() >= 16)
			{
				return;
			}
			m_boxes.push_back({isForGameServer, channel, {}});
			box = &m_boxes.back();
		}
		if (box->m_packets.size() >= kMostPacketsInBox)
		{
			box->m_packets.pop_front();
		}
		const uint8_t* const first = static_cast<const uint8_t*>(data);
		box->m_packets.push_back({from, std::vector<uint8_t>(first, first + size)});
	}

	void Client::TakeMessage(Reader& message)
	{
		switch (message.Number<uint8_t>())
		{
		case kEntered:
		{
			const uint32_t question = message.Number<uint32_t>();
			const bool isIn = message.Number<uint8_t>() != 0;
			Answer(question, isIn, isIn ? m_current.m_number : 0, 0);
			break;
		}
		case kState:
			TakeState(message);
			break;
		case kList:
			TakeList(message, Address());
			break;
		case kTold:
		{
			const uint64_t from = message.Number<uint64_t>(), to = message.Number<uint64_t>();
			const uint16_t channel = message.Number<uint16_t>();
			if (message.IsGood())
			{
				PutIn(from, (to & kIsGameServer) != 0, channel, message.Rest(), message.Left());
			}
			break;
		}
		}
	}

	void Client::TakeState(Reader& message)
	{
		Current next;
		next.m_number = message.Number<uint64_t>();
		next.m_owner = message.Number<uint8_t>();
		next.m_gameServer = message.Number<uint64_t>();
		message.Number<uint8_t>(); // how many may be in it
		for (int left = message.Number<uint8_t>(); left > 0 && message.IsGood(); --left)
		{
			Member member;
			member.m_place = message.Number<uint8_t>();
			member.m_number = message.Number<uint64_t>();
			member.m_name = CleanName(message.Text(kMostName));
			next.m_members.push_back(member);
		}
		next.m_texts = ReadTexts(message);
		if (!message.IsGood())
		{
			return;
		}
		const bool isSame = next.m_number == m_current.m_number;
		m_current = std::move(next);
		if (isSame)
		{
			m_events.push_back({Event::kTextsChanged, true, 0, m_current.m_number, 0});
		}
	}

	// From the service, or from a phone nearby: then `from` is where the lobby is.
	void Client::TakeList(Reader& message, const Address& from)
	{
		const uint32_t question = message.Number<uint32_t>();
		const bool isLast = from.IsNone() && message.Number<uint8_t>();
		const uint32_t asked = m_finding;
		if (!from.IsNone() && (!asked || question != asked))
		{
			return;
		}
		for (int left = message.Number<uint8_t>(); left > 0; --left)
		{
			Seen seen;
			seen.m_number = message.Number<uint64_t>();
			seen.m_members = message.Number<uint8_t>();
			seen.m_texts = ReadTexts(message);
			seen.m_at = from;
			if (!message.IsGood())
			{
				break;
			}
			const auto fits = [&](const auto& filter)
			{
				const std::string* const text = Find(seen.m_texts, filter.first);
				return text && *text == filter.second;
			};
			const bool isKnown = std::any_of(m_listToBe.begin(), m_listToBe.end(),
				[&](const Seen& other) { return other.m_number == seen.m_number; });
			if (!isKnown && (from.IsNone() || std::all_of(m_filters.begin(), m_filters.end(), fits)))
			{
				m_listToBe.push_back(std::move(seen));
			}
		}
		if (isLast)
		{
			m_list = std::move(m_listToBe);
			m_listToBe.clear();
			Answer(question, true, 0, static_cast<int>(m_list.size()));
		}
	}

	// ---- questions and answers

	void Client::Put(const Writer& message)
	{
		if (m_state == kIsIn)
		{
			m_mail->Put(message.m_bytes);
		}
		else if (m_state == kKnocks || !IsNear())
		{
			m_before.push_back(message);
		}
	}

	uint32_t Client::Ask(Event::Kind kind, Writer message, int64_t patience)
	{
		// (the question's number goes after the kind of message)
		const uint32_t question = ++m_lastQuestion;
		Want();
		if (!message.m_bytes.empty())
		{
			Writer number;
			number.Number(question);
			message.m_bytes.insert(message.m_bytes.begin() + 1, number.m_bytes.begin(), number.m_bytes.end());
			Put(message);
		}
		m_questions.push_back({question, kind, Milliseconds() + patience});
		return question;
	}

	void Client::Answer(uint32_t question, bool isGood, uint64_t lobby, int count)
	{
		for (size_t i = 0; i < m_questions.size(); ++i)
		{
			if (m_questions[i].m_number == question)
			{
				m_events.push_back({m_questions[i].m_kind, isGood, question, lobby, count});
				m_questions.erase(m_questions.begin() + i);
				return;
			}
		}
	}

	void Client::UpdateAnswers(int64_t now)
	{
		for (size_t i = m_questions.size(); i-- > 0;)
		{
			if (now > m_questions[i].m_until)
			{
				if (!IsNear() && m_state != kIsIn)
				{
					m_lookedInVain = now;
					m_isReady = false;
					m_before.clear();
					Say("online: the service can't be reached");
				}
				Answer(m_questions[i].m_number, false, 0, 0);
			}
		}
	}

	uint32_t Client::AskForList(const Texts& filters)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		m_listToBe.clear();
		if (!IsNear())
		{
			Writer message;
			message.Number(kGetList);
			online::Write(message, filters);
			return Ask(Event::kListIsThere, message, kQuestionTakes);
		}
		m_filters = filters;
		m_finding = Ask(Event::kListIsThere, {}, kQuestionTakes);
		m_findUntil = Milliseconds() + kFindTakes;
		m_nextFind = 0;
		return m_finding;
	}

	// All phones in the network are asked, twice: together, and one by one, since many networks and phones don't pass
	// on what is for everybody.
	void Client::UpdateFinding(int64_t now)
	{
		if (!m_finding)
		{
			return;
		}
		if (now > m_findUntil)
		{
			m_list = std::move(m_listToBe);
			m_listToBe.clear();
			m_toFind.clear();
			Answer(m_finding, true, 0, static_cast<int>(m_list.size()));
			m_finding = 0;
			return;
		}
		if (now >= m_nextFind)
		{
			m_nextFind = now + kFindAgain;
			m_toFind.clear();
			std::vector<uint32_t> places = {0x7F000001, 0xFFFFFFFF};
			for (const Network& network : NearbyNetworks())
			{
				const int bits = std::min(std::max(network.m_bits, 1), 31);
				places.push_back(network.m_address | (0xFFFFFFFFu >> bits));
				const uint32_t rest = 0xFFFFFFFFu >> std::max(bits, kSweptBits);
				for (uint32_t i = 1; i < rest; ++i)
				{
					const uint32_t other = (network.m_address & ~rest) + i;
					if (other != network.m_address)
					{
						m_toFind.push_back(Address::V4(other, kPort));
					}
				}
			}
			for (const uint32_t place : places)
			{
				for (int i = 0; i < kPortsOfPhones; ++i)
				{
					m_toFind.push_back(Address::V4(place, static_cast<uint16_t>(kPort + i)));
				}
			}
		}
		Writer find; // (from the end: those for everybody first)
		find.Number(kFind).Number(kMagic).Number(kVersion).Number(m_finding).Number(m_options.m_content).FillTo(kLeastHello);
		for (int i = 0; i < kFindAtOnce && !m_toFind.empty(); ++i)
		{
			m_socket.Send(m_toFind.back(), find.m_bytes.data(), find.m_bytes.size());
			m_toFind.pop_back();
		}
	}

	uint32_t Client::CreateLobby(uint8_t type, uint8_t most)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (IsNear())
		{
			Lose(nullptr);
			RunService();
		}
		Writer message;
		message.Number(kCreateLobby).Number(type).Number(most);
		return Ask(Event::kIsInLobby, message, kQuestionTakes);
	}

	uint32_t Client::JoinLobby(uint64_t lobby)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (IsNear() && lobby != m_current.m_number)
		{
			Lose(nullptr);
			StopService();
			for (const Seen& seen : m_list)
			{
				if (seen.m_number == lobby)
				{
					Connect(seen.m_at);
				}
			}
		}
		Writer message;
		message.Number(kJoinLobby).Number(lobby);
		return Ask(Event::kIsInLobby, message, kQuestionTakes);
	}

	bool Client::NextEvent(Event* event)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (m_events.empty())
		{
			return false;
		}
		*event = m_events.front();
		m_events.pop_front();
		return true;
	}

	// ---- lobbies

	uint64_t Client::LobbyInList(int place) const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		return place >= 0 && place < static_cast<int>(m_list.size()) ? m_list[place].m_number : 0;
	}

	const Texts* Client::TextsOf(uint64_t lobby) const
	{
		if (lobby && lobby == m_current.m_number)
		{
			return &m_current.m_texts;
		}
		for (const Seen& seen : m_list)
		{
			if (seen.m_number == lobby)
			{
				return &seen.m_texts;
			}
		}
		return nullptr;
	}

	std::string Client::LobbyText(uint64_t lobby, const std::string& key) const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		const Texts* const texts = TextsOf(lobby);
		const std::string* const text = texts ? Find(*texts, key) : nullptr;
		return text ? *text : "";
	}

	void Client::Leave(uint64_t lobby)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (!lobby || lobby != m_current.m_number)
		{
			return;
		}
		if (IsNear())
		{
			Lose(nullptr);
			StopService();
			return;
		}
		Put(Writer().Number(kLeaveLobby));
		m_current = Current();
		m_boxes.clear();
	}

	void Client::SetText(uint64_t lobby, const std::string& key, const std::string& value)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (lobby && lobby == m_current.m_number)
		{
			Put(Writer().Number(kSetData).Text(key).Text(value));
		}
	}

	void Client::SetLimit(uint64_t lobby, uint8_t most)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (lobby && lobby == m_current.m_number)
		{
			Put(Writer().Number(kSetLimit).Number(most));
		}
	}

	void Client::SetGameServer(uint64_t lobby, uint64_t server)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (lobby && lobby == m_current.m_number)
		{
			m_current.m_gameServer = server; // (the game asks for it at once)
			Put(Writer().Number(kSetGameServer).Number(server));
		}
	}

	uint64_t Client::GameServer(uint64_t lobby) const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		return lobby && lobby == m_current.m_number ? m_current.m_gameServer : 0;
	}

	uint64_t Client::Owner(uint64_t lobby) const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		if (lobby && lobby == m_current.m_number)
		{
			for (const Member& member : m_current.m_members)
			{
				if (member.m_place == m_current.m_owner)
				{
					return member.m_number;
				}
			}
		}
		return 0;
	}

	std::vector<uint64_t> Client::Members(uint64_t lobby) const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		std::vector<uint64_t> members;
		if (lobby && lobby == m_current.m_number)
		{
			for (const Member& member : m_current.m_members)
			{
				members.push_back(member.m_number);
			}
		}
		return members;
	}

	std::string Client::NameOf(uint64_t player) const
	{
		if (player == m_number)
		{
			return m_options.m_name;
		}
		const std::lock_guard<std::mutex> guard(m_lock);
		for (const Member& member : m_current.m_members)
		{
			if (member.m_number == player)
			{
				return member.m_name;
			}
		}
		return "";
	}

	uint64_t Client::CurrentLobby() const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		return m_current.m_number;
	}

	// ---- the game's packets

	bool Client::Send(
		uint64_t to, bool isFromGameServer, uint16_t channel, const void* data, size_t size, bool hasToArrive)
	{
		const bool isToGameServer = (to & kIsGameServer) != 0;
		const uint64_t player = to & ~kIsGameServer;
		const std::lock_guard<std::mutex> guard(m_lock);
		if (!size || size > kMostGamePacket)
		{
			return false;
		}
		if (player == m_number) // the host is a player in its own race too
		{
			PutIn(m_number | (isFromGameServer ? kIsGameServer : 0), isToGameServer, channel, data, size);
			return true;
		}
		const auto member = std::find_if(m_current.m_members.begin(), m_current.m_members.end(),
			[&](const Member& one) { return one.m_number == player; });
		if (m_state != kIsIn || member == m_current.m_members.end())
		{
			return false;
		}
		if (hasToArrive || isToGameServer || isFromGameServer)
		{
			Put(Writer().Number(kTell).Number(to).Number<uint8_t>(isFromGameServer).Number(channel).Bytes(data, size));
			return true;
		}
		Writer packet;
		packet.m_bytes.reserve(size + 16);
		packet.Number(kGame).Number(m_token).Number(static_cast<uint8_t>(member->m_place)).Number(channel).Bytes(data, size);
		m_socket.Send(m_service, packet.m_bytes.data(), packet.m_bytes.size());
		return true;
	}

	size_t Client::NextSize(bool isForGameServer, uint16_t channel) const
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		for (const Box& box : m_boxes)
		{
			if (box.m_isForGameServer == isForGameServer && box.m_channel == channel && !box.m_packets.empty())
			{
				return box.m_packets.front().m_data.size();
			}
		}
		return 0;
	}

	bool Client::Next(bool isForGameServer, uint16_t channel, GamePacket* packet)
	{
		const std::lock_guard<std::mutex> guard(m_lock);
		for (Box& box : m_boxes)
		{
			if (box.m_isForGameServer == isForGameServer && box.m_channel == channel && !box.m_packets.empty())
			{
				*packet = std::move(box.m_packets.front());
				box.m_packets.pop_front();
				return true;
			}
		}
		return false;
	}
} // namespace online
