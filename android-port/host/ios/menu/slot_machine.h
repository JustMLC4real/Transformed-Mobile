// The slot machine of the game's loading screen, to pass the time while the player's files are copied: how it turns, stops and
// sounds. Its pictures, sounds, reels and places are the game's own; here it is free, and nothing is won with it.
// slot_machine_view.h draws it. The Android app has the same in SlotMachine.java.
#pragma once
#include <functional>
#include <string>

namespace menu
{
	class SlotMachine
	{
	public:
		static constexpr float kWide = 770, kHigh = 588; // how large it is, in the units of its pictures
		static constexpr int kReels = 3, kReelLength = 20, kKinds = 8;

		explicit SlotMachine(std::function<void(const char*)> makeSound) : m_makeSound(std::move(makeSound)) {}

		void Spin(); // throws a coin in, unless the reels still turn

		// Goes on to this moment, with the sounds of what happens.
		void GoOn();

		// Of the moment that it went on to:
		float Position(int reel) const;           // the picture in the middle of a reel, with how far it is past it
		static int PictureAt(int reel, int place); // 1 to kKinds; place: also outside of the reel, which goes round
		bool IsWinning() const { return IsShown() && m_isWon; }

		std::string Message() const;
		bool HasCoin() const { return m_stage == kOver || m_time < 0; } // beside the slot, or going into it

		float CoinIn() const; // how far it is in, 0 to 1

		// Takes no more coins; whether it is still busy with the last one, or has only just shown what it brought.
		bool CloseAndIsBusy();
		void Leave(); // stops the sound of the reels when the machine goes away

	private:
		// How far the sounds of a spin are; from kReelsTurn on, that is the number of the reel whose stop comes next.
		enum Stage
		{
			kCoinIn,
			kReelsTurn,
			kReelsStopped = kReelsTurn + kReels,
			kOver
		};

		bool IsShown() const { return m_stage == kOver && m_began > 0; } // what the last spin brought

		bool ChooseStops();
		float DistanceLeft(int reel) const;

		const std::function<void(const char*)> m_makeSound;
		double m_began = 0; // 0: there was no spin yet
		float m_time = 0;   // seconds since the coin was in; less than 0 while it still falls
		int m_stage = kOver;
		bool m_isWon = false, m_isClosed = false;
		float m_stopTime[kReels] = {};
		float m_distance[kReels] = {};       // how many pictures go by before it stops
		int m_stopAt[kReels] = {17, 9, 6};   // the picture that it stops at
	};
} // namespace menu
