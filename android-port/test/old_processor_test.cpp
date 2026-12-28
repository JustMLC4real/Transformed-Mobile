// Runs the game's instructions for threads next to what replaces them on an older processor
// (host/image/old_processor.cpp) and compares every register, the memory and the flags. old_processor_test.py gives the
// instructions.
//
// Input: a line for each, in hexadecimal.
#include "../host/image/old_processor.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <sys/mman.h>

// (what the replacing uses of the port)
void Log(const char*, ...) {}

void Fatal(const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	vprintf(format, arguments);
	va_end(arguments);
	puts("");
	exit(1);
}

static char* g_code;

void* low::Map(size_t size, int protection)
{
	void* const room = mmap(g_code + (1 << 20), size, protection, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	return room == MAP_FAILED ? nullptr : room;
}

struct State
{
	u64 registers[29];
	u64 flags;
	u64 memory[2]; // what the stack pointer points to while the instruction runs
};

// Loads all registers but 18 and 29 to 31, runs the instruction in the middle, and stores them again.
extern "C" void RunInstruction(State*);
extern "C" u32 g_instruction[], g_runEnd[];
asm(R"(
	.global RunInstruction
	.global g_instruction
	.global g_runEnd
	.balign 4
RunInstruction:
	stp x29, x30, [sp, #-112]!
	stp x19, x20, [sp, #16]
	stp x21, x22, [sp, #32]
	stp x23, x24, [sp, #48]
	stp x25, x26, [sp, #64]
	stp x27, x28, [sp, #80]
	mov x29, x0
	ldr x1, [x29, #232]
	msr nzcv, x1
	ldp x2, x3, [x29, #240]
	stp x2, x3, [sp, #-16]!
	ldp x0, x1, [x29]
	ldp x2, x3, [x29, #16]
	ldp x4, x5, [x29, #32]
	ldp x6, x7, [x29, #48]
	ldp x8, x9, [x29, #64]
	ldp x10, x11, [x29, #80]
	ldp x12, x13, [x29, #96]
	ldp x14, x15, [x29, #112]
	ldp x16, x17, [x29, #128]
	ldp x19, x20, [x29, #152]
	ldp x21, x22, [x29, #168]
	ldp x23, x24, [x29, #184]
	ldp x25, x26, [x29, #200]
	ldp x27, x28, [x29, #216]
g_instruction:
	nop
	stp x0, x1, [x29]
	stp x2, x3, [x29, #16]
	stp x4, x5, [x29, #32]
	stp x6, x7, [x29, #48]
	stp x8, x9, [x29, #64]
	stp x10, x11, [x29, #80]
	stp x12, x13, [x29, #96]
	stp x14, x15, [x29, #112]
	stp x16, x17, [x29, #128]
	stp x19, x20, [x29, #152]
	stp x21, x22, [x29, #168]
	stp x23, x24, [x29, #184]
	stp x25, x26, [x29, #200]
	stp x27, x28, [x29, #216]
	mrs x1, nzcv
	str x1, [x29, #232]
	ldp x2, x3, [sp], #16
	stp x2, x3, [x29, #240]
	ldp x19, x20, [sp, #16]
	ldp x21, x22, [sp, #32]
	ldp x23, x24, [sp, #48]
	ldp x25, x26, [sp, #64]
	ldp x27, x28, [sp, #80]
	ldp x29, x30, [sp], #112
	ret
g_runEnd:
)");

typedef void Run(State*);

// A copy of RunInstruction with this instruction in it, or with what replaces it.
static Run* MakeRun(u32 instruction, bool replace)
{
	const size_t size = size_t(g_runEnd - reinterpret_cast<u32*>(RunInstruction)) * sizeof(u32);
	g_code = static_cast<char*>(mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	memcpy(g_code, reinterpret_cast<void*>(RunInstruction), size);
	u32* const place = reinterpret_cast<u32*>(g_code) + (g_instruction - reinterpret_cast<u32*>(RunInstruction));
	*place = instruction;
	if (replace)
	{
		FitCodeToProcessor(place, sizeof(u32));
	}
	__builtin___clear_cache(g_code, g_code + size);
	mprotect(g_code, 4096, PROT_READ | PROT_EXEC);
	return reinterpret_cast<Run*>(g_code);
}

int main()
{
	setenv("SASRT_OLDPROCESSOR", "1", 1);
	std::mt19937_64 chance(2012);
	int count = 0, wrong = 0;
	unsigned instruction;
	// (mov x0, sp: tells where the memory will be)
	Run* const tellStack = MakeRun(0x910003E0, false);
	while (scanf("%x", &instruction) == 1)
	{
		Run* const own = MakeRun(instruction, false);
		Run* const replaced = MakeRun(instruction, true);
		const unsigned address = instruction >> 5 & 31, operand = instruction >> 16 & 31;
		for (int round = 0; round < 8; ++round)
		{
			State before;
			for (u64& value : before.registers)
			{
				value = chance();
			}
			before.registers[18] = 0;
			before.flags = (chance() & 15) << 28;
			before.memory[0] = chance();
			before.memory[1] = chance();
			if (round % 2 && operand < 29)
			{
				before.registers[operand] = before.memory[0]; // (what a compare and swap waits for)
			}
			const auto after = [&](Run* run)
			{
				State state = {};
				tellStack(&state);
				const u64 stack = state.registers[0];
				state = before;
				if (address < 29)
				{
					state.registers[address] = stack;
				}
				run(&state);
				return state;
			};
			const State first = after(own), second = after(replaced);
			if (memcmp(&first, &second, sizeof first))
			{
				++wrong;
				printf("%08x: not the same\n", instruction);
				break;
			}
		}
		++count;
	}
	printf("%d instructions, %d wrong\n", count, wrong);
	return wrong || !count;
}
