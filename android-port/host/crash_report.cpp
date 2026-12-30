// When something goes wrong in a way that would end the program: tells in the log where it was and which calls led
// there, with the names of the game's functions, and ends it.
#include "image/loader.h"
#include "run.h"
#include <atomic>
#include <signal.h>
#include <stdlib.h>
#include <ucontext.h>
#include <unistd.h>

namespace
{
	const int kFrameRegister = 29, kReturnRegister = 30;

	// Whether there is memory with a frame there: the system itself looks, and gives an error instead of a second
	// crash.
	bool IsReadable(uintptr_t address)
	{
		static int ends[2]; // of a pipe
		if (!ends[1])
		{
			pipe(ends);
		}
		char copy[8];
		if (write(ends[1], reinterpret_cast<void*>(address), sizeof copy) != sizeof copy)
		{
			return false;
		}
		read(ends[0], copy, sizeof copy);
		return true;
	}

	struct Name
	{
		explicit Name(u64 address) { FunctionName(reinterpret_cast<const void*>(address), text, sizeof text); }

		char text[600];
	};

	// Every function that is running has a frame on the stack: the address of the frame of its caller, and where it
	// goes back to.
	struct Frame
	{
		uintptr_t next, returnsTo;
	};

	void LogCalls(uintptr_t at)
	{
		const int kMostCalls = 40;
		for (int i = 0; i < kMostCalls && at && !(at & 7) && IsReadable(at); ++i)
		{
			const Frame& frame = *reinterpret_cast<const Frame*>(at);
			Log("  #%d %s", i, Name(frame.returnsTo).text);
			if (frame.next <= at)
			{
				break;
			}
			at = frame.next;
		}
	}

	void Report(int signal, siginfo_t* info, void* context)
	{
		static std::atomic<int> reports;
		if (reports++) // another thread, or this report itself: the first gets the time to finish
		{
			sleep(2);
			_exit(4);
		}
		const mcontext_t& state = static_cast<ucontext_t*>(context)->uc_mcontext;
		Log("CRASH: signal %d at address %p, code at %s", signal, info->si_addr, Name(state.pc).text);
		Log("  called from %s", Name(state.regs[kReturnRegister]).text);
		for (int i = 0; i < 28; i += 7)
		{
			const auto* const x = &state.regs[i];
			Log("  x%-2d %llx %llx %llx %llx %llx %llx %llx", i, x[0], x[1], x[2], x[3], x[4], x[5], x[6]);
		}
		LogCalls(state.regs[kFrameRegister]);
		if (g_constructor)
		{
			Log("  last constructor: %s", Name(u64(g_constructor)).text);
		}
		_exit(5);
	}
} // namespace

void ReportCrashes()
{
	struct sigaction action = {};
	action.sa_sigaction = Report;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	for (int signal : {SIGSEGV, SIGBUS, SIGILL, SIGTRAP, SIGFPE, SIGABRT})
	{
		sigaction(signal, &action, nullptr);
	}
}

void UseOwnStackForCrashes()
{
	stack_t stack = {};
	stack.ss_size = 256 << 10;
	stack.ss_sp = malloc(stack.ss_size);
	sigaltstack(&stack, nullptr);
}
