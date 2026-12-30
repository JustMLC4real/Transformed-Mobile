// What Android and iOS each do in their own way with threads.
#pragma once
#include "guest.h"
#include <pthread.h>

int ThreadNumber();               // the system's number of the thread that calls it
void NameThread(const char* name); // the thread that calls it, for whoever looks on with a tool

// nice: as Android counts, from -20 (goes first) to 19. thread: its number.
void SetThreadNice(int thread, int nice);

// Sleeps as long as the number is this value, until woken; it may also wake by itself.
void SleepOnNumber(int* at, int value);
void WakeOnNumber(int* at, int mostThreads);

// A condition of a thread's own, with a wait that ends at a moment of NanosecondsNow (windows/kernel.h).
void MakeCondition(pthread_cond_t& condition);
void WaitForCondition(pthread_cond_t& condition, pthread_mutex_t& lock, i64 until);
