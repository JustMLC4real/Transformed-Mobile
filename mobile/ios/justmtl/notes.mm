#include "notes.h"
#include "ways.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <pthread.h>
#include <thread>
#include <vector>

namespace justmtl::notes
{
	bool g_isNoting = false;

	namespace
	{
		constexpr size_t kPage = 32 << 10; // (a frame has some of them: the other thread starts early in it)

		// A piece of memory with notes, the one after the other. It never moves.
		struct Page
		{
			std::unique_ptr<u64[]> data{new u64[kPage / sizeof(u64)]};
			size_t used = 0;

			void CarryOut()
			{
				u8* const start = reinterpret_cast<u8*>(data.get());
				for (size_t at = 0; at < used;)
				{
					Note& note = *reinterpret_cast<Note*>(start + at);
					at += note.size;
					note.carryOut(note);
				}
				used = 0;
			}
		};

		typedef std::unique_ptr<Page> PageOwner;

		PageOwner s_page; // that is being written

		std::mutex& s_lock = *new std::mutex; // (never taken down: the thread goes on until the very end)
		std::condition_variable& s_hasPage = *new std::condition_variable;
		std::deque<PageOwner>& s_sent = *new std::deque<PageOwner>;
		std::vector<PageOwner>& s_spare = *new std::vector<PageOwner>;

		void CarryOutAll()
		{
			pthread_setname_np("JustMTL sends");
			std::unique_lock<std::mutex> hold(s_lock);
			while (true)
			{
				s_hasPage.wait(hold, [] { return !s_sent.empty(); });
				PageOwner page = std::move(s_sent.front());
				s_sent.pop_front();
				hold.unlock();
				@autoreleasepool
				{
					page->CarryOut();
				}
				hold.lock();
				s_spare.push_back(std::move(page));
			}
		}

		PageOwner FindPage()
		{
			std::lock_guard<std::mutex> hold(s_lock);
			if (s_spare.empty())
			{
				return std::make_unique<Page>();
			}
			PageOwner page = std::move(s_spare.back());
			s_spare.pop_back();
			return page;
		}
	} // namespace

	void* Take(size_t size)
	{
		if (s_page && s_page->used + size > kPage)
		{
			Send();
		}
		if (!s_page)
		{
			s_page = FindPage();
		}
		void* const place = reinterpret_cast<u8*>(s_page->data.get()) + s_page->used;
		s_page->used += size;
		return place;
	}

	void Start()
	{
		if (!g_ways.drawsAtOnce && !g_isNoting)
		{
			g_isNoting = true;
			std::thread(CarryOutAll).detach();
		}
	}

	void Send()
	{
		if (s_page)
		{
			{
				std::lock_guard<std::mutex> hold(s_lock);
				s_sent.push_back(std::move(s_page));
			}
			s_hasPage.notify_one();
		}
	}
} // namespace justmtl::notes
