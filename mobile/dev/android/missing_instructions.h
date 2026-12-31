// What the emulator lacks of ARM's instructions, and the makers' drivers use without asking. The first time that the
// processor meets one, it is replaced: those for SHA-1 and SHA-256 (Samsung's driver) and for sums of products (Arm's)
// by a jump to a few words of code that call ComputeMissing here, and those that read what another thread wrote (Arm's)
// by an older one. A phone has them, so there nothing happens.
#pragma once
#include <csignal>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <sys/mman.h>
#include <ucontext.h>

namespace missing
{
	struct Four
	{
		uint32_t part[4];
	};

	inline uint32_t Left(uint32_t value, int bits)
	{
		return value << bits | value >> (32 - bits);
	}

	inline uint32_t Right(uint32_t value, int bits)
	{
		return Left(value, 32 - bits);
	}

	inline uint32_t Choose(uint32_t a, uint32_t b, uint32_t c)
	{
		return ((b ^ c) & a) ^ c;
	}

	inline uint32_t Most(uint32_t a, uint32_t b, uint32_t c)
	{
		return (a & b) | ((a | b) & c);
	}

	// ---- as ARM's manual describes them

	enum
	{
		kChoose = 0,
		kParity = 1,
		kMajority = 2,
		kSchedule = 3,
		kHash = 4,
		kHash2 = 5,
		kSchedule256 = 6
	};

	inline Four Hash1(Four x, uint32_t y, const Four& words, unsigned kind)
	{
		for (const uint32_t word : words.part)
		{
			auto& [a, b, c, d] = x.part;
			const uint32_t mixed = kind == kChoose ? Choose(b, c, d) : kind == kParity ? b ^ c ^ d : Most(b, c, d);
			const uint32_t next = y + Left(a, 5) + mixed + word;
			y = d;
			x = {next, a, Left(b, 30), c};
		}
		return x;
	}

	inline Four Hash256(Four x, Four y, const Four& words, bool isFirst)
	{
		for (const uint32_t word : words.part)
		{
			const auto& [a, b, c, d] = x.part;
			const auto& [e, f, g, h] = y.part;
			const uint32_t sum = h + (Right(e, 6) ^ Right(e, 11) ^ Right(e, 25)) + Choose(e, f, g) + word;
			const uint32_t first = sum + (Right(a, 2) ^ Right(a, 13) ^ Right(a, 22)) + Most(a, b, c);
			const Four nextX = {first, a, b, c}, nextY = {sum + d, e, f, g};
			x = nextX;
			y = nextY;
		}
		return isFirst ? x : y;
	}

	inline uint32_t Small0(uint32_t value)
	{
		return Right(value, 7) ^ Right(value, 18) ^ value >> 3;
	}

	inline uint32_t Small1(uint32_t value)
	{
		return Right(value, 17) ^ Right(value, 19) ^ value >> 10;
	}

	// Of three registers, by bits 12 to 14 of the instruction
	inline Four OfThree(unsigned kind, const Four& d, const Four& n, const Four& m)
	{
		switch (kind)
		{
		case kSchedule:
			return {d.part[2] ^ d.part[0] ^ m.part[0], d.part[3] ^ d.part[1] ^ m.part[1],
				n.part[0] ^ d.part[2] ^ m.part[2], n.part[1] ^ d.part[3] ^ m.part[3]};
		case kHash:
			return Hash256(d, n, m, true);
		case kHash2:
			return Hash256(n, d, m, false);
		case kSchedule256:
		{
			Four r;
			r.part[0] = Small1(m.part[2]) + d.part[0] + n.part[1];
			r.part[1] = Small1(m.part[3]) + d.part[1] + n.part[2];
			r.part[2] = Small1(r.part[0]) + d.part[2] + n.part[3];
			r.part[3] = Small1(r.part[1]) + d.part[3] + m.part[0];
			return r;
		}
		default:
			return Hash1(d, n.part[0], m, kind);
		}
	}

	// Of two registers, by the same bits
	inline Four OfTwo(unsigned kind, const Four& d, const Four& n)
	{
		if (kind == 0)
		{
			return {Left(n.part[0], 30), 0, 0, 0};
		}
		if (kind == 1)
		{
			const uint32_t first = d.part[0] ^ n.part[1];
			return {Left(first, 1), Left(d.part[1] ^ n.part[2], 1), Left(d.part[2] ^ n.part[3], 1),
				Left(d.part[3], 1) ^ Left(first, 2)};
		}
		return {Small0(d.part[1]) + d.part[0], Small0(d.part[2]) + d.part[1], Small0(d.part[3]) + d.part[2],
			Small0(n.part[0]) + d.part[3]};
	}

	inline bool IsOfThree(uint32_t code)
	{
		return (code & 0xffe08c00) == 0x5e000000 && (code >> 12 & 7) <= kSchedule256;
	}

	inline bool IsOfTwo(uint32_t code)
	{
		return (code & 0xffffcc00) == 0x5e280800 && (code >> 12 & 3) <= 2;
	}

	// The sum of four products of bytes, for each of the four parts: of two registers, or with the same four bytes of
	// the second for each part
	inline bool IsDotOfRegisters(uint32_t code)
	{
		return (code & 0x9fe0fc00) == 0x0e809400;
	}

	inline bool IsDotWithPart(uint32_t code)
	{
		return (code & 0x9fc0f400) == 0x0f80e000;
	}

	inline Four Dot(uint32_t code, Four d, const Four& n, const Four& m)
	{
		const bool isWhole = code >> 30 & 1, isUnsigned = code >> 29 & 1;
		const uint32_t which = (code >> 11 & 1) << 1 | (code >> 21 & 1);
		for (int i = 0; i < 4; ++i)
		{
			const uint32_t a = n.part[i], b = IsDotWithPart(code) ? m.part[which] : m.part[i];
			for (int bits = 0; bits < 32; bits += 8)
			{
				d.part[i] += isUnsigned ? uint32_t(uint8_t(a >> bits)) * uint8_t(b >> bits)
										: uint32_t(int8_t(a >> bits) * int8_t(b >> bits));
			}
			d.part[i] = isWhole || i < 2 ? d.part[i] : 0;
		}
		return d;
	}

	inline bool CanCompute(uint32_t code)
	{
		return IsOfThree(code) || IsOfTwo(code) || IsDotOfRegisters(code) || IsDotWithPart(code);
	}

	// ---- in the place of the instruction

	extern "C" __attribute__((used, visibility("hidden"))) inline void ComputeMissing(Four* registers, uint32_t code)
	{
		Four& d = registers[code & 31];
		const Four n = registers[code >> 5 & 31], m = registers[code >> 16 & 31];
		d = IsOfThree(code) ? OfThree(code >> 12 & 7, d, n, m)
			: IsOfTwo(code) ? OfTwo(code >> 12 & 3, d, n)
							: Dot(code, d, n, m);
	}

	extern "C" void CallCompute();
	// Keeps all that the function may change; the instruction comes in w17.
	__asm__(R"(
		.text
		.hidden CallCompute
		.global CallCompute
		CallCompute:
			sub sp, sp, #704
			.irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
				str q\n, [sp, #(\n * 16)]
			.endr
			add x16, sp, #512
			stp x0, x1, [x16, #0]
			stp x2, x3, [x16, #16]
			stp x4, x5, [x16, #32]
			stp x6, x7, [x16, #48]
			stp x8, x9, [x16, #64]
			stp x10, x11, [x16, #80]
			stp x12, x13, [x16, #96]
			stp x14, x15, [x16, #112]
			stp x18, x30, [x16, #128]
			mrs x0, nzcv
			str x0, [x16, #144]
			mov x0, sp
			mov w1, w17
			bl ComputeMissing
			.irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
				ldr q\n, [sp, #(\n * 16)]
			.endr
			add x16, sp, #512
			ldr x0, [x16, #144]
			msr nzcv, x0
			ldp x0, x1, [x16, #0]
			ldp x2, x3, [x16, #16]
			ldp x4, x5, [x16, #32]
			ldp x6, x7, [x16, #48]
			ldp x8, x9, [x16, #64]
			ldp x10, x11, [x16, #80]
			ldp x12, x13, [x16, #96]
			ldp x14, x15, [x16, #112]
			ldp x18, x30, [x16, #128]
			add sp, sp, #704
			ret
	)");

	inline uint32_t Jump(const uint32_t* from, const uint32_t* to)
	{
		return 0x14000000 | (uint32_t(to - from) & 0x3ffffff);
	}

	inline bool WriteOver(uint32_t* place, uint32_t word)
	{
		// Android lets no program write in the code of a library, so its page makes way for a copy with this word in
		// it.
		const size_t kPage = 4096;
		char* const page = reinterpret_cast<char*>(uintptr_t(place) & ~(kPage - 1));
		void* const copy = mmap(nullptr, kPage, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (copy == MAP_FAILED)
		{
			return false;
		}
		memcpy(copy, page, kPage);
		memcpy(static_cast<char*>(copy) + (reinterpret_cast<char*>(place) - page), &word, sizeof word);
		if (mremap(copy, kPage, kPage, MREMAP_MAYMOVE | MREMAP_FIXED, page) == MAP_FAILED)
		{
			return false;
		}
		__builtin___clear_cache(page, page + kPage);
		return true;
	}

	// The first is to read what another thread wrote, with a little less certainty about the order than the second,
	// which every processor has.
	const uint32_t kReadLoose = 0x38bfc000, kReadStrict = 0x08dffc00, kButSizeAndRegisters = 0x3ffffc00;

	// False when it is another instruction, or when it can't be replaced.
	inline bool Replace(uint32_t* place)
	{
		const size_t kRoom = 1 << 16, kWords = 12;
		const intptr_t kFarthest = 120 << 20, kStep = 1 << 20;
		const int kOnlyWhenFree = 0x100000; // MAP_FIXED_NOREPLACE
		static std::mutex s_lock;
		static uint32_t* s_free;
		static size_t s_left;
		std::lock_guard<std::mutex> hold(s_lock);
		const uint32_t code = *place;
		if ((code & kButSizeAndRegisters) == kReadLoose)
		{
			return WriteOver(place, (code & ~kButSizeAndRegisters) | kReadStrict);
		}
		if (!CanCompute(code))
		{
			// (another thread was first: it is replaced already)
			return code >> 26 == 5 || (code & kButSizeAndRegisters) == kReadStrict;
		}
		if (s_left < kWords)
		{
			// (a jump reaches no further than 128 MB)
			for (intptr_t away = 0; s_left < kWords && away < kFarthest; away += kStep)
			{
				for (const intptr_t where : {intptr_t(place) + away, intptr_t(place) - away})
				{
					void* const wanted = reinterpret_cast<void*>(where & ~intptr_t(kRoom - 1));
					void* const room = s_left ? MAP_FAILED
											  : mmap(wanted, kRoom, PROT_READ | PROT_WRITE | PROT_EXEC,
													MAP_PRIVATE | MAP_ANONYMOUS | kOnlyWhenFree, -1, 0);
					if (room == wanted)
					{
						s_free = static_cast<uint32_t*>(room);
						s_left = kRoom / sizeof *s_free;
					}
					else if (room != MAP_FAILED)
					{
						munmap(room, kRoom);
					}
				}
			}
			if (s_left < kWords)
			{
				return false;
			}
		}
		uint32_t* const own = s_free;
		s_free += kWords;
		s_left -= kWords;
		own[0] = 0xa9be47f0; // stp x16, x17, [sp, #-32]!
		own[1] = 0xf9000bfe; // str x30, [sp, #16]
		own[2] = 0x580000d0; // ldr x16, own[8]
		own[3] = 0x180000f1; // ldr w17, own[10]
		own[4] = 0xd63f0200; // blr x16
		own[5] = 0xf9400bfe; // ldr x30, [sp, #16]
		own[6] = 0xa8c247f0; // ldp x16, x17, [sp], #32
		own[7] = Jump(own + 7, place + 1);
		const auto function = reinterpret_cast<uint64_t>(&CallCompute);
		memcpy(own + 8, &function, sizeof function);
		own[10] = code;
		__builtin___clear_cache(reinterpret_cast<char*>(own), reinterpret_cast<char*>(own + kWords));

		return WriteOver(place, Jump(place, own));
	}
} // namespace missing
