#include "slot_machine.h"
#include "words.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

namespace menu
{
	namespace
	{
		// The pictures on the game's three reels, from top to bottom.
		constexpr int kPictures[SlotMachine::kReels][SlotMachine::kReelLength] = {
			{8, 7, 6, 2, 7, 3, 6, 5, 4, 3, 2, 1, 8, 4, 3, 8, 7, 6, 5, 4}, {1, 2, 3, 4, 5, 6, 2, 7, 8, 6, 4, 3, 1, 2, 3, 4, 8, 7, 6, 5},
			{5, 6, 7, 8, 8, 2, 6, 2, 3, 4, 5, 7, 8, 4, 2, 1, 1, 2, 3, 4}};
		constexpr int kLastReel = SlotMachine::kReels - 1;

		// Seconds.
		constexpr float kCoinFalls = .3f, kBounceStep = .1f, kSettles = .4f;
		constexpr float kShows = 1.4f; // it stays busy after that, for the player to see what it brought
		constexpr float kResultStays = 2.6f;

		// How a reel comes to rest: the game's five steps of 6 frames, in pictures past its stop.
		constexpr float kBounce[] = {.067f, -.067f, .042f, -.017f, 0};

		const char* const kStops[] = {"Play_HUD_Fruitmachine_stop01", "Play_HUD_Fruitmachine_stop02", "Play_HUD_Fruitmachine_stop03"};
		const char* const kReelsOff = "Stop_HUD_Fruitmachine_Spin";

		double Now()
		{
			return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		int Random(int count)
		{
			static std::mt19937 s_random{std::random_device{}()};
			return std::uniform_int_distribution(0, count - 1)(s_random);
		}

		int Around(int place)
		{
			return (place % SlotMachine::kReelLength + SlotMachine::kReelLength) % SlotMachine::kReelLength;
		}
	} // namespace

	int SlotMachine::PictureAt(int reel, int place)
	{
		return kPictures[reel][Around(place)];
	}

	void SlotMachine::Spin()
	{
		if (m_stage < kOver || m_isClosed)
		{
			return;
		}
		m_began = Now();
		m_time = -kCoinFalls;
		m_stage = kCoinIn;
		const bool areFirstSame = ChooseStops();
		m_stopTime[0] = 1.1f;
		m_stopTime[1] = 1.7f;
		m_stopTime[2] = areFirstSame ? 3.4f : 2.4f; // (the last one takes longer when it matters)
		for (int reel = 0; reel < kReels; ++reel)
		{
			const float picturesPerSecond = reel == kLastReel ? 9 : 12;
			while (m_distance[reel] < m_stopTime[reel] * picturesPerSecond)
			{
				m_distance[reel] += kReelLength;
			}
		}
		m_makeSound("Play_HUD_Coin");
	}

	// Where each reel stops: one in four times three the same, else by chance. Tells whether the first two are the same.
	bool SlotMachine::ChooseStops()
	{
		const int same = Random(4) ? 0 : 1 + Random(kKinds);
		int shown[kReels];
		for (int reel = 0; reel < kReels; ++reel)
		{
			int stop;
			do
			{
				stop = Random(kReelLength);
			} while (same && PictureAt(reel, stop) != same);
			m_distance[reel] = float(Around(m_stopAt[reel] - stop));
			m_stopAt[reel] = stop;
			shown[reel] = PictureAt(reel, stop);
		}
		m_isWon = shown[0] == shown[1] && shown[1] == shown[2];
		return shown[0] == shown[1];
	}

	void SlotMachine::GoOn()
	{
		if (m_began <= 0)
		{
			return;
		}
		m_time = float(Now() - m_began) - kCoinFalls;
		if (m_stage == kCoinIn && m_time >= 0)
		{
			m_makeSound("Play_HUD_Fruitmachine_Spin");
			m_stage = kReelsTurn;
		}
		while (m_stage >= kReelsTurn && m_stage < kReelsStopped && m_time >= m_stopTime[m_stage - kReelsTurn])
		{
			const int reel = m_stage - kReelsTurn;
			if (reel == kLastReel)
			{
				m_makeSound(kReelsOff);
			}
			m_makeSound(kStops[reel]);
			++m_stage;
		}
		if (m_stage == kReelsStopped && m_time >= m_stopTime[kLastReel] + kSettles)
		{
			m_makeSound(m_isWon ? "Play_HUD_Fruitmachine_Win" : "Play_HUD_Fruitmachine_Lose");
			m_stage = kOver;
		}
	}

	// How many pictures a reel still has to go.
	float SlotMachine::DistanceLeft(int reel) const
	{
		if (m_began <= 0)
		{
			return 0;
		}
		if (m_time <= 0)
		{
			return m_distance[reel];
		}
		if (m_time < m_stopTime[reel])
		{
			const float part = 1 - m_time / m_stopTime[reel];
			return m_distance[reel] * (reel == kLastReel ? std::pow(part, 1.7f) : part);
		}
		const float steps = (m_time - m_stopTime[reel]) / kBounceStep;
		if (steps >= std::size(kBounce))
		{
			return 0;
		}
		const int step = int(steps);
		const float before = step ? kBounce[step - 1] : 0;
		return -(before + (kBounce[step] - before) * (steps - float(step)));
	}

	float SlotMachine::Position(int reel) const
	{
		return float(m_stopAt[reel]) + DistanceLeft(reel);
	}

	std::string SlotMachine::Message() const
	{
		if (IsShown() && m_time < m_stopTime[kLastReel] + kSettles + kResultStays)
		{
			return m_isWon ? Say("WINNER!") : Say("NO WINNER THIS TIME!");
		}
		return IsShown() || m_began <= 0 ? Say("SPIN FOR FREE") : "";
	}

	float SlotMachine::CoinIn() const
	{
		return m_stage == kOver ? 0 : std::max(0.f, 1 + m_time / kCoinFalls);
	}

	bool SlotMachine::CloseAndIsBusy()
	{
		m_isClosed = true;
		return m_began > 0 && Now() - m_began - kCoinFalls < m_stopTime[kLastReel] + kSettles + kShows;
	}

	void SlotMachine::Leave()
	{
		if (m_stage >= kReelsTurn && m_stage < kReelsStopped)
		{
			m_makeSound(kReelsOff);
		}
		m_stage = kOver;
		m_isClosed = false;
	}
} // namespace menu
