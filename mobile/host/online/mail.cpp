#include "mail.h"
#include <algorithm>

namespace online
{
	bool Mail::Put(std::vector<uint8_t> message)
	{
		if (m_waiting.size() >= kMostWaiting || message.size() > kMostMessage)
		{
			return false;
		}
		m_waiting.push_back(std::move(message));
		m_again = kFirstAgain;
		Hurry();
		return true;
	}

	bool Mail::Write(Writer& packet, int64_t now)
	{
		if (now < m_nextTime)
		{
			return false;
		}
		packet.Number(m_first).Number(m_expected);
		for (const std::vector<uint8_t>& message : m_waiting)
		{
			if (packet.m_bytes.size() + 2 + message.size() > kMostPacket)
			{
				break;
			}
			packet.Number(static_cast<uint16_t>(message.size())).Bytes(message.data(), message.size());
		}
		m_nextTime = now + (m_waiting.empty() ? kIdle : m_again);
		m_again = std::min(m_again * 2, kMostAgain);
		return true;
	}

	std::vector<std::vector<uint8_t>> Mail::Read(Reader& packet)
	{
		std::vector<std::vector<uint8_t>> messages;
		uint16_t number = packet.Number<uint16_t>();
		const uint16_t taken = static_cast<uint16_t>(packet.Number<uint16_t>() - m_first);
		if (!packet.IsGood())
		{
			return messages;
		}
		if (taken && taken <= m_waiting.size()) // (an older packet that comes late says something else)
		{
			m_waiting.erase(m_waiting.begin(), m_waiting.begin() + taken);
			m_first = static_cast<uint16_t>(m_first + taken);
			m_again = kFirstAgain;
			if (!m_waiting.empty())
			{
				Hurry();
			}
		}
		for (; packet.Left(); ++number)
		{
			const size_t size = packet.Number<uint16_t>();
			if (!packet.Has(size))
			{
				break;
			}
			if (number == m_expected)
			{
				++m_expected;
				messages.emplace_back(packet.Rest(), packet.Rest() + size);
			}
			packet.Skip(size);
			Hurry(); // to acknowledge it, also when it came before: then the acknowledgement was lost
		}
		return messages;
	}
} // namespace online
