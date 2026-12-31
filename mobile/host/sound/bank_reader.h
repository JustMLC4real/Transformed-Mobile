// Reads what a sound bank holds into the library. This is the format of version 72, that of the game's Wwise.
#pragma once
#include "byte_reader.h"
#include "library.h"

namespace sound
{
	class BankReader
	{
	public:
		BankReader(Library& library, const Bank& bank) : m_library(library), m_bank(bank) {}

		void Read();

	private:
		// The parts of a bank.
		void ReadObjects(ByteReader& in);
		void ReadGlobalSettings(ByteReader& in);
		void ReadBlockedCurves(ByteReader& in);
		void AddMedia(const uint8_t* index, size_t indexSize, const uint8_t* data, size_t dataSize);

		// Each of these reads one object to its last byte.
		void ReadObject(ObjectType type, ByteReader& in);
		void ReadAction(Id id, ByteReader& in);
		void ReadEvent(Id id, ByteReader& in);
		void ReadAttenuation(Id id, ByteReader& in);
		void ReadDialogueEvent(Id id, ByteReader& in);
		void ReadEffect(Id id, ByteReader& in);
		void ReadOwnEffect(Id id, ByteReader& in);
		void ReadBus(Id id, ByteReader& in);
		void AddNode(std::unique_ptr<Node> node);

		Library& m_library;
		const Bank& m_bank;
	};
} // namespace sound
