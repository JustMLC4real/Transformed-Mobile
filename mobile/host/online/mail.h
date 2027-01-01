// Messages that have to arrive, and in order, over a network that loses packets: what is about lobbies, and the game's own
// reliable ones. Each side has one for the other. A packet has the number of its first message, the number of the next
// one that is expected from the other side, and the messages, each with its size. What isn't acknowledged goes again.
#pragma once
#include "packet.h"
#include <deque>

namespace online
{
	class Mail
	{
	public:
		// false when the other side has taken nothing for so long that no more fits
		bool Put(std::vector<uint8_t> message);

		// Writes a packet after what is in it (kind and token); false when there is nothing to send now. An empty one
		// goes out every second, so the other side knows that this one is there.
		bool Write(Writer& packet, int64_t now);

		// Takes a packet, and gives the new messages in it.
		std::vector<std::vector<uint8_t>> Read(Reader& packet);

		// Sends what there is at once, rather than when its time has come.
		void Hurry() { m_nextTime = 0; }

		// How long until Write has something, in ms.
		int64_t Wait(int64_t now) const { return m_nextTime > now ? m_nextTime - now : 0; }

	private:
		std::deque<std::vector<uint8_t>> m_waiting; // not acknowledged yet
		uint16_t m_first = 0;						// the number of the first of those
		uint16_t m_expected = 0;					// the number of the other side's next message
		int64_t m_nextTime = 0;
		int64_t m_again = kFirstAgain;

		static constexpr int64_t kFirstAgain = 150, kMostAgain = 1000, kIdle = 1000; // ms
		static constexpr size_t kMostWaiting = 200;
	};
} // namespace online
