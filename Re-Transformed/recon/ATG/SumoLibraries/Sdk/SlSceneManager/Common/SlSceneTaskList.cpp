#ifdef SASRT_MOBILE
#include "SlSceneOnePass.h"
#endif
#include "SlMemory/Common/SlMemory.h"
#include "SlSceneTaskList.h"
#include "SlRender/Common/SlInterlocked.h"
#include "SlSceneAllocator.h"

// the task leaves the list, which lets its reference go
void SlSceneTaskList::RemoveTask(const SlSceneRef<SlSceneTask>& task)
{
	m_tasks.remove(task.Get());
	SlSceneRef<SlSceneTask>::Release(task.Get());
}

void SlSceneTaskList::ClearTasks()
{
	for (SlSceneTaskPtrs::const_iterator it = m_tasks.begin(); it != m_tasks.end(); ++it)
	{
		SlSceneRef<SlSceneTask>::Release(*it);
	}
	m_tasks.clear();
}

void SlSceneTaskList::Process(SlRenderContext& context, SlSceneManager* manager)
{
	SlSceneTaskPtrs::const_iterator first = m_tasks.begin();
#ifdef SASRT_MOBILE
	if (g_SlScene_pCover != 0 && g_SlScene_pCover->m_enabled != 0)
	{
		while (first != m_tasks.end() && *first != g_SlScene_pCover)
		{
			++first;
		}
		if (first == m_tasks.end()) // it is in another list
		{
			first = m_tasks.begin();
		}
	}
#endif
	for (SlSceneTaskPtrs::const_iterator it = first; it != m_tasks.end(); ++it)
	{
		SlSceneTask* const task = *it;
		if (task->m_enabled != 0)
		{
#ifdef SASRT_MOBILE
			if (SlSceneOnePass_Handle(context, manager, task))
			{
				continue;
			}
#endif
			task->Process(context, manager);
		}
	}
}

// the pool's block of nodes chained into the free list, then the list's head node taken from it
SlSceneTaskPtrList::SlSceneTaskPtrList(unsigned int capacity)
	: m_nodes(capacity), m_allocator(&m_nodes.m_pool), m_tasks(m_allocator)
{
}

// room for the tasks and the head node
SlSceneTaskList::SlSceneTaskList(unsigned int capacity)
	: SlSceneTaskPtrList(capacity + 1)
{
}

SlSceneTaskList::~SlSceneTaskList()
{
	ClearTasks();
}

void SlSceneTaskList::AddTask(const SlSceneRef<SlSceneTask>& task)
{
	m_tasks.push_back(task.Get());
	InterlockedIncrement(&task->m_refCount);
}

void SlSceneTaskList::AddTaskFront(const SlSceneRef<SlSceneTask>& task)
{
	m_tasks.push_front(task.Get());
	InterlockedIncrement(&task->m_refCount);
}

int SlSceneTaskList::InsertBefore(const SlSceneRef<SlSceneTask>& task, const SlSceneRef<SlSceneTask>& before)
{
	const SlSceneTaskPtrs::iterator end = m_tasks.end();
	for (SlSceneTaskPtrs::iterator it = m_tasks.begin(); it != end; ++it)
	{
		if (*it == before.Get())
		{
			m_tasks.insert(it, task.Get());
			InterlockedIncrement(&task->m_refCount);
			return 1;
		}
	}
	return 0;
}

// the task goes in after the one holding the other task; 0 when that one is not listed
int SlSceneTaskList::InsertAfter(const SlSceneRef<SlSceneTask>& task, const SlSceneRef<SlSceneTask>& after)
{
	const SlSceneTaskPtrs::iterator end = m_tasks.end();
	for (SlSceneTaskPtrs::iterator it = m_tasks.begin(); it != end; ++it)
	{
		if (*it == after.Get())
		{
			m_tasks.insert(++it, task.Get());
			InterlockedIncrement(&task->m_refCount);
			return 1;
		}
	}
	return 0;
}
