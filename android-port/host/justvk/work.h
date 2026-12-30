// The work that is given to the graphics chip: lists of commands, one batch after another, and what has to live until
// such a batch is done. All of this is for whoever holds the device (device9.h), unless it says otherwise.
#pragma once
#include "memory.h"
#include "notes.h"
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace justvk
{
	// A place for data that only the batch of this moment needs.
	struct Space
	{
		VkBuffer buffer;
		u64 at;
		u8* data;
		VkDescriptorSet constants; // for shader constants that lie there (Work::kMostConstants of them)
	};

	class Work
	{
	public:
		static constexpr u32 kMostConstants = 256 * 16; // bytes

		// constants: what a set of a shader's constants looks like (programs.h).
		bool Start(VkDescriptorSetLayout constants);

		// The batch that is being made. It gets a higher number each time.
		u64 Now() const { return m_now; }

		// ---- its commands

		VkCommandBuffer Commands() { return Current().commands; }

		// Those that come before all the others: filling pictures that the batch didn't use yet.
		VkCommandBuffer Before() { return Current().before; }

		// Sends it off. waitFor and ready may be null. A thread of its own hands it to the driver, which takes long for
		// it.
		void Submit(VkSemaphore waitFor = VK_NULL_HANDLE, VkSemaphore ready = VK_NULL_HANDLE);
		// The same for showing one of the window's pictures, as soon as it is drawn.
		void Show(VkSwapchainKHR chain, u32 picture, VkSemaphore isDrawn);
		// What is noted of the batch so far (notes.h), so that the driver gets it while the rest is being made.
		void SendNotes();
		// Until the driver has all of it.
		void WaitUntilSent();
		// Until it has what was to be shown. Gives how that went.
		VkResult WaitUntilShown();

		// ---- whether it is done; for any thread

		bool IsDone(u64 number) const { return m_done.load(std::memory_order_acquire) >= number; }

		// It must have been sent off.
		void Wait(u64 number);

		// How many pictures the window took so far.
		u32 FramesShown() const { return m_framesShown; }

		// Microseconds that the chip had nothing to do, since the beginning.
		u64 IdleTime();

		// ---- what it uses

		Space Take(u32 size, u32 alignment = 16);
		VkDescriptorSet TakeSet(VkDescriptorSetLayout layout);
		// One for the constants of a vertex and a pixel shader (g_ways.eachConstants).
		VkDescriptorSet TakeConstantSet(VkDescriptorSetLayout layout, const Space (&spaces)[2]);

		// These go when all is done that was started until now.
		void Drop(Room room);
		void Drop(VkImage image, Memory memory);
		void Drop(VkImageView view);
		void Drop(VkFramebuffer framebuffer);

	private:
		struct Shelf
		{
			Room room;
			VkDescriptorSet constants;
		};

		struct Picture
		{
			VkImage image;
			Memory memory;
		};

		struct Batch
		{
			u64 number;
			VkCommandPool pool;
			VkCommandBuffer commands, before;
			VkFence fence;
			std::vector<Shelf> shelves;
			size_t shelf;
			u64 shelfAt;
			std::vector<VkDescriptorPool> setPools;
			size_t setPool;
			std::vector<Room> rooms;
			std::vector<Picture> pictures;
			std::vector<VkImageView> views;
			std::vector<VkFramebuffer> framebuffers;
		};

		// For the thread that sends.
		struct Order
		{
			std::unique_ptr<notes::Page> page; // only that, if there is one
			Batch* batch;                      // nullptr: something is to be shown
			VkSemaphore waitFor, ready;
			VkSwapchainKHR chain;
			u32 picture;
		};

		Batch& Current();
		void Give(Order order);
		void Send();
		void Carry(Order& order);
		void SendBatch(const Order& order);
		std::unique_ptr<Batch> MakeBatch();
		void AddShelf(Batch& batch, u32 size);
		void Clean(Batch& batch);
		void Watch();
		void LookForStuckBatch();

		u64 m_now = 1;
		std::unique_ptr<Batch> m_current;
		std::deque<std::unique_ptr<Batch>> m_running; // sent off, the oldest first
		std::vector<std::unique_ptr<Batch>> m_spare;
		VkDescriptorSetLayout m_constants = VK_NULL_HANDLE;
		VkDescriptorPool m_constantSets = VK_NULL_HANDLE;

		std::thread m_sender;
		std::mutex m_sendLock;
		std::condition_variable m_hasOrder, m_isSent;
		std::deque<Order> m_orders; // the first is being sent
		VkResult m_shown = VK_SUCCESS;
		std::atomic<u64> m_sending{0}; // which order the driver is getting now, by its number; 0: none
		u64 m_carried = 0;             // how many there have been
		u64 m_stuck = 0;               // the same at the last look, and how many looks it has been
		int m_stuckLooks = 0;
		std::atomic<u32> m_framesShown{0};

		// A thread waits for each batch, so that asking costs nothing and the time without work is known.
		struct Watched
		{
			u64 number;
			VkFence fence;
		};

		std::thread m_watcher;
		std::mutex m_watchLock;
		std::condition_variable m_hasWork, m_isDone;
		std::deque<Watched> m_watched;
		std::atomic<u64> m_done{0};
		u64 m_idleTime = 0, m_idleSince = 0; // nanoseconds; 0: it is busy
	};

	extern Work& g_work;
} // namespace justvk
