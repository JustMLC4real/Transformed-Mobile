// A movie file (.usm): pieces of pictures and sound by turns, so that both can be read while it plays.
#pragma once
#include <cstddef>
#include <cstdint>

namespace movie
{
	const size_t kSmallestUsm = 64;

	bool IsUsm(const uint8_t* file, size_t size);

	// Goes through the pieces of one kind.
	class UsmStream
	{
	public:
		enum Kind : char
		{
			kPictures = 'V',
			kSound = 'A'
		};

		struct Piece
		{
			const uint8_t* data; // in the file
			size_t size;
			uint32_t rate; // pictures in 100 seconds; 0: not said
		};

		UsmStream(const uint8_t* file, size_t size, Kind kind) : m_file(file), m_size(size), m_kind(kind) {}

		// False: there are no more.
		bool Next(Piece& piece);

		bool IsAtEnd() const { return m_at >= m_size; }

	private:
		const uint8_t* m_file;
		size_t m_size;
		Kind m_kind;
		size_t m_at = 0;
	};
} // namespace movie
