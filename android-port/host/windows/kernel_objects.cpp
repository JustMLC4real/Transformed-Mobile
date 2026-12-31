// Windows' handles, and what can be waited for: events, semaphores, timers and threads that end.
//
// Waiting works with one lock for all objects, and a condition variable for each thread. A thread that has to wait puts
// itself in the list of every object it waits for; whoever changes an object wakes those in its list, and each looks
// for itself whether its wait is over.
#include "kernel.h"
#include "next_game.h"
#include "threads.h"
#include <algorithm>
#include <unistd.h>

struct Waiter
{
	Waiter() { MakeCondition(condition); }

	~Waiter() { pthread_cond_destroy(&condition); }

	pthread_cond_t condition;
};

thread_local u32 t_lastError;
thread_local ObjectRef t_thisThread;

namespace
{
	const u32 kTimedOut = 258; // WAIT_TIMEOUT
	const u32 kForever = 0xFFFFFFFF;
	const i64 kNever = INT64_MAX;
	const u32 kMostWaitedFor = 64;
	const i64 kNanosecondsPerMillisecond = 1000000;

	pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
	std::vector<ObjectRef> g_handles;
	std::vector<size_t> g_freeHandles; // the places in g_handles that are empty
	bool g_hasGameEnded;               // its threads end where they wait

	// Handles are multiples of 4, as on Windows.
	const Handle kFirstHandle = 0x100, kHandleStep = 4;

	size_t PlaceOf(Handle handle)
	{
		return (handle - kFirstHandle) / kHandleStep;
	}

	bool IsReady(const KernelObject& object, i64 now)
	{
		switch (object.kind)
		{
		case KernelObject::kEvent:
		case KernelObject::kSemaphore:
		case KernelObject::kThread:
			return object.count > 0;
		case KernelObject::kTimer:
			return object.count > 0 || (object.due && now >= object.due);
		default:
			return true;
		}
	}

	void TakeTimer(KernelObject& timer, i64 now)
	{
		if (timer.staysSet)
		{
			timer.count = 1;
			return;
		}
		timer.count = 0;
		if (timer.period && timer.due)
		{
			while (timer.due <= now)
			{
				timer.due += timer.period;
			}
		}
		else
		{
			timer.due = 0;
		}
	}

	// What a wait that succeeded does to the object.
	void Take(KernelObject& object, i64 now)
	{
		if (object.kind == KernelObject::kSemaphore)
		{
			--object.count;
		}
		else if (object.kind == KernelObject::kEvent && !object.staysSet)
		{
			object.count = 0;
		}
		else if (object.kind == KernelObject::kTimer)
		{
			TakeTimer(object, now);
		}
	}

	struct Readiness
	{
		u32 ready = 0;  // how many
		int first = -1; // the first of them
		i64 nextLook;   // when a timer among the others is due, or the time is up
	};

	Readiness LookAt(const ObjectRef* objects, u32 count, i64 now, i64 end)
	{
		Readiness result;
		result.nextLook = end;
		for (u32 i = 0; i < count; ++i)
		{
			const KernelObject& object = *objects[i];
			if (IsReady(object, now))
			{
				++result.ready;
				if (result.first < 0)
				{
					result.first = int(i);
				}
			}
			else if (object.kind == KernelObject::kTimer && object.due)
			{
				result.nextLook = std::min(result.nextLook, object.due);
			}
		}
		return result;
	}

	// Lets go of the lock until this thread is woken or it is that time.
	void SleepUntil(Waiter& waiter, i64 time)
	{
		if (time == kNever)
		{
			pthread_cond_wait(&waiter.condition, &g_lock);
			return;
		}
		WaitForCondition(waiter.condition, g_lock, time);
	}

	void RemoveWaiter(KernelObject& object, const Waiter* waiter)
	{
		std::vector<Waiter*>& waiters = object.waiters;
		const auto place = std::find(waiters.begin(), waiters.end(), waiter);
		if (place != waiters.end())
		{
			waiters.erase(place);
		}
	}

	bool FindAll(const Handle* handles, u32 count, ObjectRef* objects)
	{
		for (u32 i = 0; i < count; ++i)
		{
			objects[i] = FindObjectLocked(handles[i]);
			if (!objects[i])
			{
				t_lastError = kErrorInvalidHandle;
				return false;
			}
		}
		return true;
	}

	// Takes what was waited for if enough of it is ready. Returns the result of the wait, or kTimedOut if it goes on.
	u32 TakeReady(const ObjectRef* objects, u32 count, bool forAll, const Readiness& state, i64 now)
	{
		if (count && forAll && state.ready == count)
		{
			for (u32 i = 0; i < count; ++i)
			{
				Take(*objects[i], now);
			}
			return 0;
		}
		if (count && !forAll && state.ready > 0)
		{
			Take(*objects[state.first], now);
			return u32(state.first);
		}
		return kTimedOut;
	}

	// The end of a thread of the game that still waits when the game has ended. It holds the lock.
	[[noreturn]] void LeaveThread()
	{
		t_thisThread->count = 1;
		t_thisThread.reset();
		pthread_mutex_unlock(&g_lock);
		pthread_exit(nullptr);
	}

	int CountThreads()
	{
		return int(std::count_if(g_handles.begin(), g_handles.end(),
			[](const ObjectRef& object) { return object && object->kind == KernelObject::kThread && !object->count; }));
	}

	// For one of these objects, or all of them at the same time. Returns the number of the one that was ready (0 for
	// all), kTimedOut or kFailed.
	u32 Wait(u32 count, const Handle* handles, bool forAll, u32 milliseconds)
	{
		static thread_local Waiter waiter;
		const i64 end =
			milliseconds == kForever ? kNever : NanosecondsNow() + i64(milliseconds) * kNanosecondsPerMillisecond;
		KernelLock lock;
		ObjectRef objects[kMostWaitedFor]; // (they stay as long as the wait, also when their handles are closed)
		if (count > kMostWaitedFor || !FindAll(handles, count, objects))
		{
			return kFailed;
		}

		bool isListed = false;
		u32 result;
		for (;;)
		{
			const i64 now = NanosecondsNow();
			const Readiness state = LookAt(objects, count, now, end);
			result = TakeReady(objects, count, forAll, state, now);
			if (result != kTimedOut || now >= end)
			{
				break;
			}
			if (!isListed)
			{
				isListed = true;
				for (u32 i = 0; i < count; ++i)
				{
					objects[i]->waiters.push_back(&waiter);
				}
			}
			SleepUntil(waiter, state.nextLook);
			if (g_hasGameEnded && t_thisThread)
			{
				LeaveThread();
			}
		}
		if (isListed)
		{
			for (u32 i = 0; i < count; ++i)
			{
				RemoveWaiter(*objects[i], &waiter);
			}
		}
		return result;
	}

	// ---- events

	Handle K_CreateEvent(void*, u32 staysSet, u32 isSet, void*)
	{
		const ObjectRef event = std::make_shared<KernelObject>(KernelObject::kEvent);
		event->staysSet = staysSet != 0;
		event->count = isSet != 0;
		t_lastError = kNoError;
		return AddHandle(event);
	}

	int K_SetEvent(Handle handle)
	{
		KernelLock lock;
		const ObjectRef event = FindObjectLocked(handle);
		if (!event)
		{
			return 0;
		}
		event->count = 1;
		WakeWaiters(*event);
		return 1;
	}

	int K_ResetEvent(Handle handle)
	{
		KernelLock lock;
		const ObjectRef event = FindObjectLocked(handle);
		if (!event)
		{
			return 0;
		}
		event->count = 0;
		return 1;
	}

	// ---- semaphores

	Handle K_CreateSemaphoreA(void*, i32 count, i32, void*)
	{
		const ObjectRef semaphore = std::make_shared<KernelObject>(KernelObject::kSemaphore);
		semaphore->count = count;
		t_lastError = kNoError;
		return AddHandle(semaphore);
	}

	int K_ReleaseSemaphore(Handle handle, i32 count, i32* countBefore)
	{
		KernelLock lock;
		const ObjectRef semaphore = FindObjectLocked(handle);
		if (!semaphore)
		{
			return 0;
		}
		if (countBefore)
		{
			*countBefore = semaphore->count;
		}
		semaphore->count += count;
		WakeWaiters(*semaphore);
		return 1;
	}

	// ---- timers

	Handle K_CreateWaitableTimerA(void*, u32 staysSet, void*)
	{
		const ObjectRef timer = std::make_shared<KernelObject>(KernelObject::kTimer);
		timer->staysSet = staysSet != 0;
		return AddHandle(timer);
	}

	// due: in steps of 100 ns; below 0 from now on. (A moment by the calendar isn't used: it goes off at once.)
	int K_SetWaitableTimer(Handle handle, const i64* due, i32 periodMilliseconds, void*, void*, u32)
	{
		KernelLock lock;
		const ObjectRef timer = FindObjectLocked(handle);
		if (!timer)
		{
			return 0;
		}
		timer->count = 0;
		timer->due = NanosecondsNow() + (*due < 0 ? -*due * 100 : 0);
		timer->period = i64(periodMilliseconds) * kNanosecondsPerMillisecond;
		WakeWaiters(*timer);
		return 1;
	}

	int K_CancelWaitableTimer(Handle handle)
	{
		KernelLock lock;
		const ObjectRef timer = FindObjectLocked(handle);
		if (!timer)
		{
			return 0;
		}
		timer->due = 0;
		return 1;
	}

	// ---- all of them

	u32 K_WaitForSingleObject(Handle handle, u32 milliseconds)
	{
		return Wait(1, &handle, true, milliseconds);
	}

	u32 K_WaitForMultipleObjects(u32 count, const Handle* handles, u32 forAll, u32 milliseconds)
	{
		return Wait(count, handles, forAll != 0, milliseconds);
	}

	u32 K_GetLastError()
	{
		return t_lastError;
	}

	const Export kernelObjects[] = {
		{"CreateEventA", (void*)&K_CreateEvent},
		{"CreateEventW", (void*)&K_CreateEvent},
		KERNEL_EXPORT(SetEvent),
		KERNEL_EXPORT(ResetEvent),
		KERNEL_EXPORT(CreateSemaphoreA),
		KERNEL_EXPORT(ReleaseSemaphore),
		KERNEL_EXPORT(CreateWaitableTimerA),
		KERNEL_EXPORT(SetWaitableTimer),
		KERNEL_EXPORT(CancelWaitableTimer),
		KERNEL_EXPORT(WaitForSingleObject),
		KERNEL_EXPORT(WaitForMultipleObjects),
		KERNEL_EXPORT(CloseHandle),
		KERNEL_EXPORT(GetLastError),
	};
	EXPORTS(kernelObjects);
} // namespace

KernelObject::~KernelObject()
{
	if (file >= 0)
	{
		close(file);
	}
}

KernelLock::KernelLock()
{
	pthread_mutex_lock(&g_lock);
}

KernelLock::~KernelLock()
{
	pthread_mutex_unlock(&g_lock);
}

Handle AddHandle(const ObjectRef& object)
{
	KernelLock lock;
	size_t place;
	if (!g_freeHandles.empty())
	{
		place = g_freeHandles.back();
		g_freeHandles.pop_back();
		g_handles[place] = object;
	}
	else
	{
		place = g_handles.size();
		g_handles.push_back(object);
	}
	return kFirstHandle + place * kHandleStep;
}

ObjectRef FindObjectLocked(Handle handle)
{
	if (handle == kCurrentThreadHandle)
	{
		return t_thisThread;
	}
	const bool isHandle = handle >= kFirstHandle && handle % kHandleStep == 0 && PlaceOf(handle) < g_handles.size();
	return isHandle ? g_handles[PlaceOf(handle)] : ObjectRef();
}

ObjectRef FindObject(Handle handle)
{
	KernelLock lock;
	return FindObjectLocked(handle);
}

void WakeWaiters(KernelObject& object)
{
	for (Waiter* waiter : object.waiters)
	{
		pthread_cond_signal(&waiter->condition);
	}
}

int K_CloseHandle(Handle handle)
{
	ObjectRef closed; // before the lock, so that the object goes (and its file is closed) after it
	KernelLock lock;
	const size_t place = PlaceOf(handle);
	if (handle < kFirstHandle || place >= g_handles.size() || !g_handles[place])
	{
		return 0;
	}
	closed.swap(g_handles[place]);
	g_freeHandles.push_back(place);
	return 1;
}

bool EndGameThreads()
{
	const int kMostLooks = 200, kBetween = 10000; // microseconds
	KernelLock lock;
	g_hasGameEnded = true;
	for (int look = 0; CountThreads() && look < kMostLooks; ++look)
	{
		for (const ObjectRef& object : g_handles)
		{
			if (object)
			{
				WakeWaiters(*object);
			}
		}
		pthread_mutex_unlock(&g_lock);
		usleep(kBetween);
		pthread_mutex_lock(&g_lock);
	}
	g_hasGameEnded = false;
	if (CountThreads())
	{
		return false;
	}
	for (const ObjectRef& object : g_handles)
	{
		if (object)
		{
			object->waiters.clear(); // (those went with their threads)
		}
	}
	g_handles.clear();
	g_freeHandles.clear();
	return true;
}
