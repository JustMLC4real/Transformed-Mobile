// The game's code adds to and swaps what several threads use with one instruction (ARMv8.1's LSE: ldadd, swp, cas). The
// Cortex-A53 and A73 in cheaper phones, such as those with a Snapdragon 680 or 685, don't know those, and stop the game
// with signal 4. There each of them becomes a jump to a few older instructions that do the same: read, change, and write
// unless another thread was in between, else again. On all other processors the code stays as it is.
//
// For testing: SASRT_OLDPROCESSOR=1 does this on any processor.
#include "old_processor.h"
#include <asm/hwcap.h>
#include <stdlib.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <vector>

namespace
{
	const u32 kLargest = 15; // instructions for one of them

	// The compiler may keep something in the 128 bytes below the stack pointer.
	const u32 kStackRoom = 128 + 32;

	const u32 kZero = 31;         // as a register: the one that is always 0 ...
	const u32 kStackPointer = 31; // ... or, as an address, the stack pointer

	// ---- what the instructions look like

	struct Instruction
	{
		u32 bits;

		u32 Size() const { return bits >> 30; } // 2: 32 bits, 3: 64 bits
		u32 Operand() const { return bits >> 16 & 31; }
		u32 Address() const { return bits >> 5 & 31; }
		u32 Result() const { return bits & 31; }

		// cas: writes "Result" where "Operand" was, and gives in "Operand" what was there
		bool IsCompareAndSwap() const { return (bits & 0x3FA07C00) == 0x08A07C00; }
		bool IsSwapOrChange() const { return (bits & 0x3F200C00) == 0x38200000; }
		u32 Change() const { return bits >> 12 & 15; }
	};

	enum Change : u32
	{
		kAdd = 0,
		kClearBits = 1,
		kFlipBits = 2,
		kSetBits = 3,
		kSwap = 8,
	};

	class Writer
	{
	public:
		explicit Writer(u32* at) : m_at(at) {}

		u32* At() const { return m_at; }

		void Put(u32 instruction) { *m_at++ = instruction; }

		void MoveStack(bool down) { Put((down ? 0xD1000000 : 0x91000000) | kStackRoom << 10 | kStackPointer << 5 | kStackPointer); }
		void OldStackPointer(u32 to) { Put(0x91000000 | kStackRoom << 10 | kStackPointer << 5 | to); }
		void Save(u32 first, u32 second, u32 pair) { Put(0xA9000000 | pair << 16 | second << 10 | kStackPointer << 5 | first); }
		void Restore(u32 first, u32 second, u32 pair) { Put(0xA9400000 | pair << 16 | second << 10 | kStackPointer << 5 | first); }

		void Read(u32 size, u32 to, u32 address) { Put(size << 30 | 0x085FFC00 | address << 5 | to); }              // ldaxr
		void Write(u32 size, u32 failed, u32 value, u32 address)                                                    // stlxr
		{
			Put(size << 30 | 0x0800FC00 | failed << 16 | address << 5 | value);
		}
		void Calculate(u32 operation, u32 size, u32 to, u32 first, u32 second)
		{
			Put(operation | (size == 3 ? 1u << 31 : 0) | second << 16 | first << 5 | to);
		}
		void Move(u32 size, u32 to, u32 from) { Calculate(0x2A000000, size, to, kZero, from); }

		void JumpUnlessZero(u32 size, u32 value, const u32* to)
		{
			Put(0x34000000 | 1 << 24 | (size == 3 ? 1u << 31 : 0) | (u32(to - m_at) & 0x7FFFF) << 5 | value);
		}
		void Jump(const u32* to) { Put(0x14000000 | (u32(to - m_at) & 0x3FFFFFF)); }

	private:
		u32* m_at;
	};

	u32 Operation(const Instruction& instruction)
	{
		switch (instruction.Change())
		{
		case kAdd:
			return 0x0B000000; // add
		case kClearBits:
			return 0x0A200000; // bic
		case kFlipBits:
			return 0x4A000000; // eor
		case kSetBits:
			return 0x2A000000; // orr
		default:
			Fatal("an instruction for threads that has no replacement: %x", instruction.bits);
			return 0;
		}
	}

	// Four registers that the instruction doesn't use. (18 is Android's own; 29 and up have fixed tasks.)
	void ChooseFree(const Instruction& instruction, u32 (&free)[4])
	{
		u32 count = 0;
		for (u32 i = 0; count < 4; ++i)
		{
			if (i != instruction.Operand() && i != instruction.Address() && i != instruction.Result())
			{
				free[count++] = i;
			}
		}
	}

	// Writes what does the same as the instruction, and then goes on after it. No flags are touched, as it touches none.
	u32* WriteReplacement(const Instruction& instruction, const u32* next, u32* room)
	{
		const u32 size = instruction.Size();
		if (size < 2)
		{
			Fatal("an instruction for threads that has no replacement: %x", instruction.bits);
		}
		u32 free[4];
		ChooseFree(instruction, free);
		const u32 before = free[0], after = free[1], failed = free[2];
		u32 address = instruction.Address();

		Writer writer(room);
		writer.MoveStack(true);
		writer.Save(before, after, 0);
		writer.Save(failed, free[3], 1);
		if (address == kStackPointer)
		{
			address = free[3];
			writer.OldStackPointer(address);
		}
		const u32* const again = writer.At();
		writer.Read(size, before, address);
		if (instruction.IsCompareAndSwap())
		{
			writer.Calculate(0x4A000000, size, after, before, instruction.Operand()); // 0 when they are the same
			writer.JumpUnlessZero(size, after, writer.At() + 3);
			writer.Write(size, failed, instruction.Result(), address);
			writer.JumpUnlessZero(2, failed, again);
			writer.Move(size, instruction.Operand(), before);
		}
		else
		{
			u32 value = instruction.Operand();
			if (instruction.Change() != kSwap)
			{
				writer.Calculate(Operation(instruction), size, after, before, value);
				value = after;
			}
			writer.Write(size, failed, value, address);
			writer.JumpUnlessZero(2, failed, again);
			writer.Move(size, instruction.Result(), before);
		}
		writer.Restore(before, after, 0);
		writer.Restore(failed, free[3], 1);
		writer.MoveStack(false);
		writer.Jump(next);
		return writer.At();
	}

	bool IsNew(const Instruction& instruction)
	{
		return instruction.IsCompareAndSwap() || instruction.IsSwapOrChange();
	}

	bool IsOldProcessor()
	{
		return getenv("SASRT_OLDPROCESSOR") || !(getauxval(AT_HWCAP) & HWCAP_ATOMICS);
	}
} // namespace

void FitCodeToProcessor(u32* code, u32 codeSize)
{
	if (!IsOldProcessor())
	{
		return;
	}
	std::vector<u32*> places;
	for (u32* at = code; at < code + codeSize / sizeof(u32); ++at)
	{
		if (IsNew({*at}))
		{
			places.push_back(at);
		}
	}
	const size_t size = places.size() * kLargest * sizeof(u32);
	u32* const room = static_cast<u32*>(low::Map(size, PROT_READ | PROT_WRITE));
	const i64 kFurthestJump = 1 << 27;
	if (!room || llabs(reinterpret_cast<char*>(room) - reinterpret_cast<char*>(code)) + i64(codeSize + size) > kFurthestJump)
	{
		Fatal("no room near the code for an older processor");
	}
	u32* end = room;
	for (u32* const place : places)
	{
		u32* const start = end;
		end = WriteReplacement({*place}, place + 1, start);
		Writer(place).Jump(start);
	}
	__builtin___clear_cache(reinterpret_cast<char*>(room), reinterpret_cast<char*>(end));
	if (mprotect(room, size, PROT_READ | PROT_EXEC))
	{
		Fatal("the code for an older processor can't be made executable");
	}
	Log("an older processor: %zu instructions replaced, in %zu KB", places.size(), size >> 10);
}
