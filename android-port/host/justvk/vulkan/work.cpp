#include "work.h"
#include "measure.h"
#include "ways.h"
#include <algorithm>
#include <chrono>
#include <utility>

namespace justvk
{
	Work& g_work = *new Work; // (never taken down: its threads go on until the very end)

	namespace
	{
		constexpr u32 kShelf = 1 << 20;
		constexpr std::chrono::seconds kBetweenLooks(5);
		constexpr u32 kSetsInPool = 512, kTexturesInPool = 4096;
		constexpr u32 kShelves = 256; // at most, each with a set for constants

		void Begin(VkCommandBuffer commands)
		{
			VkCommandBufferBeginInfo info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
			info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
			Check(vk.BeginCommandBuffer(commands, &info), "vkBeginCommandBuffer");
		}

		void WriteConstants(VkDescriptorSet set, VkDescriptorType type, const VkDescriptorBufferInfo& vertex,
			const VkDescriptorBufferInfo& pixel)
		{
			VkWriteDescriptorSet writes[2] = {};
			for (u32 i = 0; i < 2; ++i)
			{
				writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
				writes[i].dstSet = set;
				writes[i].dstBinding = i;
				writes[i].descriptorCount = 1;
				writes[i].descriptorType = type;
				writes[i].pBufferInfo = i ? &pixel : &vertex;
			}
			vk.UpdateDescriptorSets(g_chip.device, 2, writes, 0, nullptr);
		}
	} // namespace

	bool Work::Start(VkDescriptorSetLayout constants)
	{
		m_constants = constants;
		const VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 2 * kShelves};
		VkDescriptorPoolCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		info.maxSets = kShelves;
		info.poolSizeCount = 1;
		info.pPoolSizes = &size;
		if (!Check(vk.CreateDescriptorPool(g_chip.device, &info, nullptr, &m_constantSets), "vkCreateDescriptorPool"))
		{
			return false;
		}
		m_idleSince = Nanoseconds();
		m_watcher = std::thread([this] { Watch(); });
		m_sender = std::thread([this] { Send(); });
		if (!g_ways.drawsAtOnce)
		{
			notes::Start();
		}
		m_watcher.detach(); // (they live as long as the game)
		m_sender.detach();
		return true;
	}

	// ---- batches

	std::unique_ptr<Work::Batch> Work::MakeBatch()
	{
		auto batch = std::make_unique<Batch>();
		VkCommandPoolCreateInfo pool = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
		pool.queueFamilyIndex = g_chip.family;
		Check(vk.CreateCommandPool(g_chip.device, &pool, nullptr, &batch->pool), "vkCreateCommandPool");
		VkCommandBufferAllocateInfo info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		info.commandPool = batch->pool;
		info.commandBufferCount = 1;
		Check(vk.AllocateCommandBuffers(g_chip.device, &info, &batch->commands), "vkAllocateCommandBuffers");
		Check(vk.AllocateCommandBuffers(g_chip.device, &info, &batch->before), "vkAllocateCommandBuffers");
		VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		Check(vk.CreateFence(g_chip.device, &fence, nullptr, &batch->fence), "vkCreateFence");
		return batch;
	}

	Work::Batch& Work::Current()
	{
		if (m_current)
		{
			return *m_current;
		}
		while (!m_running.empty() && IsDone(m_running.front()->number))
		{
			Clean(*m_running.front());
			m_spare.push_back(std::move(m_running.front()));
			m_running.pop_front();
		}
		if (m_spare.empty())
		{
			m_current = MakeBatch();
		}
		else
		{
			m_current = std::move(m_spare.back());
			m_spare.pop_back();
		}
		m_current->number = m_now;
		Begin(m_current->commands);
		Begin(m_current->before);
		return *m_current;
	}

	void Work::Clean(Batch& batch)
	{
		Check(vk.ResetFences(g_chip.device, 1, &batch.fence), "vkResetFences");
		Check(vk.ResetCommandPool(g_chip.device, batch.pool, 0), "vkResetCommandPool");
		for (const VkDescriptorPool pool : batch.setPools)
		{
			vk.ResetDescriptorPool(g_chip.device, pool, 0);
		}
		batch.setPool = 0;
		batch.shelf = 0;
		batch.shelfAt = 0;
		for (const VkFramebuffer framebuffer : batch.framebuffers)
		{
			vk.DestroyFramebuffer(g_chip.device, framebuffer, nullptr);
		}
		for (const VkImageView view : batch.views)
		{
			vk.DestroyImageView(g_chip.device, view, nullptr);
		}
		for (Picture& picture : batch.pictures)
		{
			vk.DestroyImage(g_chip.device, picture.image, nullptr);
			GiveMemory(picture.memory);
		}
		for (Room& room : batch.rooms)
		{
			GiveRoom(room);
		}
		batch.framebuffers.clear();
		batch.views.clear();
		batch.pictures.clear();
		batch.rooms.clear();
	}

	void Work::Submit(VkSemaphore waitFor, VkSemaphore ready)
	{
		Batch& batch = Current();
		m_running.push_back(std::move(m_current));
		++m_now;
		SendNotes();
		Give({nullptr, &batch, waitFor, ready, VK_NULL_HANDLE, 0});
	}

	void Work::Show(VkSwapchainKHR chain, u32 picture, VkSemaphore isDrawn)
	{
		Give({nullptr, nullptr, isDrawn, VK_NULL_HANDLE, chain, picture});
	}

	// ---- sending

	void Work::SendNotes()
	{
		if (std::unique_ptr<notes::Page> page = notes::TakePage())
		{
			Give({std::move(page), nullptr, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, 0});
		}
	}

	void Work::Give(Order order)
	{
		if (g_ways.oneThread)
		{
			Carry(order);
			return;
		}
		{
			std::lock_guard<std::mutex> hold(m_sendLock);
			m_orders.push_back(std::move(order));
		}
		m_hasOrder.notify_one();
	}

	void Work::WaitUntilSent()
	{
		std::unique_lock<std::mutex> hold(m_sendLock);
		m_isSent.wait(hold, [this] { return m_orders.empty(); });
	}

	VkResult Work::WaitUntilShown()
	{
		std::unique_lock<std::mutex> hold(m_sendLock);
		m_isSent.wait(hold, [this]
			{ return std::all_of(m_orders.begin(), m_orders.end(), [](const Order& order) { return !order.chain; }); });
		return std::exchange(m_shown, VK_SUCCESS);
	}

	void Work::Send()
	{
		std::unique_lock<std::mutex> hold(m_sendLock);
		while (true)
		{
			m_hasOrder.wait(hold, [this] { return !m_orders.empty(); });
			Order& order = m_orders.front(); // (it stays where it is while others are added)
			hold.unlock();
			Carry(order);
			hold.lock();
			m_orders.pop_front();
			m_isSent.notify_all();
		}
	}

	void Work::Carry(Order& order)
	{
		if (order.page || order.batch)
		{
			m_sending = ++m_carried;
			if (order.page)
			{
				order.page->CarryOut();
				notes::GiveBack(std::move(order.page));
			}
			else
			{
				SendBatch(order);
			}
			m_sending = 0;
			return;
		}
		VkPresentInfoKHR info = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
		info.waitSemaphoreCount = 1;
		info.pWaitSemaphores = &order.waitFor;
		info.swapchainCount = 1;
		info.pSwapchains = &order.chain;
		info.pImageIndices = &order.picture;
		const VkResult shown = vk.QueuePresentKHR(g_chip.queue, &info);
		m_framesShown += shown == VK_SUCCESS || shown == VK_SUBOPTIMAL_KHR;
		std::lock_guard<std::mutex> hold(m_sendLock);
		m_shown = shown;
	}

	void Work::SendBatch(const Order& order)
	{
		const Timed timed(Counter::kBatches);
		const Batch& batch = *order.batch;
		Check(vk.EndCommandBuffer(batch.before), "vkEndCommandBuffer");
		Check(vk.EndCommandBuffer(batch.commands), "vkEndCommandBuffer");
		const VkCommandBuffer lists[] = {batch.before, batch.commands};
		const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
		info.commandBufferCount = 2;
		info.pCommandBuffers = lists;
		info.waitSemaphoreCount = order.waitFor != VK_NULL_HANDLE;
		info.pWaitSemaphores = &order.waitFor;
		info.pWaitDstStageMask = &stage;
		info.signalSemaphoreCount = order.ready != VK_NULL_HANDLE;
		info.pSignalSemaphores = &order.ready;
		const Watched watched = {batch.number, batch.fence};
		const bool isSent = Check(vk.QueueSubmit(g_chip.queue, 1, &info, batch.fence), "vkQueueSubmit");
		{
			std::lock_guard<std::mutex> hold(m_watchLock);
			if (m_idleSince)
			{
				m_idleTime += Nanoseconds() - m_idleSince;
				m_idleSince = 0;
			}
			m_watched.push_back({watched.number, isSent ? watched.fence : VK_NULL_HANDLE});
		}
		m_hasWork.notify_one();
	}

	// ---- waiting

	void Work::Watch()
	{
		std::unique_lock<std::mutex> hold(m_watchLock);
		while (true)
		{
			while (!m_hasWork.wait_for(hold, kBetweenLooks, [this] { return !m_watched.empty(); }))
			{
				LookForStuckBatch();
			}
			const Watched next = m_watched.front();
			hold.unlock();
			if (next.fence)
			{
				Check(vk.WaitForFences(g_chip.device, 1, &next.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
			}
			hold.lock();
			m_watched.pop_front();
			m_done.store(next.number, std::memory_order_release);
			if (m_watched.empty())
			{
				m_idleSince = Nanoseconds();
			}
			m_isDone.notify_all();
		}
	}

	// A driver can get stuck on commands that one thread writes and another sends (the emulator of Android 10 does).
	// The game stands still then, and the next start does it with one.
	void Work::LookForStuckBatch()
	{
		const int kLooks = 3; // (while the app is away nobody looks, so that time doesn't count)
		const u64 sending = m_sending;
		m_stuckLooks = sending && sending == m_stuck ? m_stuckLooks + 1 : 0;
		m_stuck = sending;
		if (m_stuckLooks == kLooks)
		{
			KeepStuck();
		}
	}

	void Work::Wait(u64 number)
	{
		if (IsDone(number))
		{
			return;
		}
		const Timed timed(Counter::kWaits);
		std::unique_lock<std::mutex> hold(m_watchLock);
		m_isDone.wait(hold, [&] { return IsDone(number); });
	}

	u64 Work::IdleTime()
	{
		std::lock_guard<std::mutex> hold(m_watchLock);
		return (m_idleTime + (m_idleSince ? Nanoseconds() - m_idleSince : 0)) / 1000;
	}

	// ---- what a batch uses

	void Work::AddShelf(Batch& batch, u32 size)
	{
		Shelf shelf = {TakeRoom(std::max(size, kShelf), RoomKind::kForChip), VK_NULL_HANDLE};
		VkDescriptorSetAllocateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		info.descriptorPool = m_constantSets;
		info.descriptorSetCount = 1;
		info.pSetLayouts = &m_constants;
		if (shelf.room.buffer && !g_ways.eachConstants &&
			Check(vk.AllocateDescriptorSets(g_chip.device, &info, &shelf.constants), "vkAllocateDescriptorSets"))
		{
			const VkDescriptorBufferInfo buffer = {shelf.room.buffer, 0, kMostConstants};
			WriteConstants(shelf.constants, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, buffer, buffer);
		}
		batch.shelves.push_back(shelf);
	}

	Space Work::Take(u32 size, u32 alignment)
	{
		Batch& batch = Current();
		while (true)
		{
			if (batch.shelf == batch.shelves.size())
			{
				AddShelf(batch, size + kMostConstants);
			}
			const Shelf& shelf = batch.shelves[batch.shelf];
			const u64 at = (shelf.room.at + batch.shelfAt + alignment - 1) / alignment * alignment;
			// (the chip may look at as many constants as there can be, from any place on)
			if (at + size + kMostConstants <= shelf.room.at + shelf.room.size)
			{
				batch.shelfAt = at + size - shelf.room.at;
				return {shelf.room.buffer, at, shelf.room.data + (at - shelf.room.at), shelf.constants};
			}
			if (!shelf.room.data)
			{
				Log("no memory for %u bytes", size);
				abort();
			}
			++batch.shelf;
			batch.shelfAt = 0;
		}
	}

	VkDescriptorSet Work::TakeSet(VkDescriptorSetLayout layout)
	{
		Batch& batch = Current();
		VkDescriptorSetAllocateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		info.descriptorSetCount = 1;
		info.pSetLayouts = &layout;
		VkDescriptorSet set = VK_NULL_HANDLE;
		for (; batch.setPool < batch.setPools.size(); ++batch.setPool)
		{
			info.descriptorPool = batch.setPools[batch.setPool];
			if (vk.AllocateDescriptorSets(g_chip.device, &info, &set) == VK_SUCCESS)
			{
				return set;
			}
		}
		const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kTexturesInPool},
			{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 * kSetsInPool}};
		VkDescriptorPoolCreateInfo pool = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		pool.maxSets = kSetsInPool;
		pool.poolSizeCount = g_ways.eachConstants ? 2 : 1;
		pool.pPoolSizes = sizes;
		VkDescriptorPool made = VK_NULL_HANDLE;
		Check(vk.CreateDescriptorPool(g_chip.device, &pool, nullptr, &made), "vkCreateDescriptorPool");
		batch.setPools.push_back(made);
		info.descriptorPool = made;
		Check(vk.AllocateDescriptorSets(g_chip.device, &info, &set), "vkAllocateDescriptorSets");
		return set;
	}

	VkDescriptorSet Work::TakeConstantSet(VkDescriptorSetLayout layout, const Space (&spaces)[2])
	{
		const VkDescriptorSet set = TakeSet(layout);
		WriteConstants(set, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, {spaces[0].buffer, spaces[0].at, kMostConstants},
			{spaces[1].buffer, spaces[1].at, kMostConstants});
		return set;
	}

	void Work::Drop(Room room)
	{
		Current().rooms.push_back(room);
	}

	void Work::Drop(VkImage image, Memory memory)
	{
		Current().pictures.push_back({image, memory});
	}

	void Work::Drop(VkImageView view)
	{
		Current().views.push_back(view);
	}

	void Work::Drop(VkFramebuffer framebuffer)
	{
		Current().framebuffers.push_back(framebuffer);
	}
} // namespace justvk
