// The driver's compiled programs, in <XDG_CACHE_HOME>/dxvk/pipelines.bin: a head (FileHead) and what the driver gave.
//
// A program for the video chip is compiled at its first use, while the frame waits. The file is read when the device is
// made and written by a thread of its own, once no program has been made for a while: the system may end the game at
// any moment without a word, so there is no waiting for the end.
#include "vk_pipeline_cache.h"
#include "../../third_party/dxvk/src/util/log/log.h"
#include "../../third_party/dxvk/src/util/util_string.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace dxvk::vkcompat
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		constexpr auto kQuiet = std::chrono::seconds(4);    // without a new program, before the file is written
		constexpr auto kLongest = std::chrono::seconds(40); // a new program is not kept waiting longer than this
		constexpr int kWriterNice = 10;                     // the writing thread gives way to the game's
		constexpr uint32_t kMagic = 0x31435056;             // "VPC1"

		struct FileHead
		{
			uint32_t magic;
			uint32_t size;
			uint64_t sum;
		};

		PFN_vkCreateGraphicsPipelines s_createGraphics;
		PFN_vkCreateComputePipelines s_createCompute;
		PFN_vkCreatePipelineCache s_createCache;
		PFN_vkGetPipelineCacheData s_getData;
		VkDevice s_device;
		VkPipelineCache s_cache;
		std::once_flag s_isStarted;

		std::mutex s_mutex;
		std::condition_variable s_madeOne;
		uint32_t s_made;           // programs since the start
		Clock::duration s_time;    // that making them took
		Clock::duration s_slowest; // the longest of them

		std::string Path()
		{
			return CacheFolder() + "/pipelines.bin";
		}

		// A file that was cut off or damaged must not reach the driver.
		uint64_t SumOf(const std::vector<char>& data)
		{
			uint64_t sum = 14695981039346656037u;
			for (size_t i = 0; i < data.size(); i += sizeof(uint64_t))
			{
				uint64_t word = 0;
				std::memcpy(&word, data.data() + i, std::min(sizeof(word), data.size() - i));
				sum = (sum ^ word) * 1099511628211u;
				sum ^= sum >> 29;
			}
			return sum;
		}

		std::vector<char> ReadStored()
		{
			std::vector<char> data;
			FILE* const file = fopen(Path().c_str(), "rb");
			if (!file)
			{
				return data;
			}
			FileHead head = {};
			struct stat info = {};
			if (fread(&head, sizeof(head), 1, file) == 1 && head.magic == kMagic && !fstat(fileno(file), &info) &&
				uint64_t(info.st_size) == sizeof(head) + head.size)
			{
				data.resize(head.size);
				if (fread(data.data(), 1, data.size(), file) != data.size() || SumOf(data) != head.sum)
				{
					data.clear();
				}
			}
			fclose(file);
			return data;
		}

		bool WriteStored(const std::vector<char>& data)
		{
			mkdir(CacheFolder().c_str(), 0700);
			const std::string beside = Path() + ".new";
			FILE* const file = fopen(beside.c_str(), "wb");
			if (!file)
			{
				return false;
			}
			const FileHead head = {kMagic, uint32_t(data.size()), SumOf(data)};
			const bool isWritten =
				fwrite(&head, sizeof(head), 1, file) == 1 && fwrite(data.data(), 1, data.size(), file) == data.size();
			const bool isClosed = fclose(file) == 0;
			return isWritten && isClosed && rename(beside.c_str(), Path().c_str()) == 0;
		}

		std::vector<char> AskDriver()
		{
			std::vector<char> data;
			size_t size = 0;
			if (s_getData(s_device, s_cache, &size, nullptr) == VK_SUCCESS)
			{
				data.resize(size);
				const VkResult result = s_getData(s_device, s_cache, &size, data.data());
				data.resize(result == VK_SUCCESS ? size : 0); // (it grew in between: the next time, then)
			}
			return data;
		}

		void KeepWriting()
		{
			setpriority(PRIO_PROCESS, 0, kWriterNice);
			uint32_t written = 0;
			size_t writtenSize = 0;
			std::unique_lock lock(s_mutex);
			for (;;)
			{
				s_madeOne.wait(lock, [&] { return s_made != written; });
				const auto start = Clock::now();
				uint32_t seen;
				do
				{
					seen = s_made;
					s_madeOne.wait_for(lock, kQuiet, [&] { return s_made != seen; });
				} while (s_made != seen && Clock::now() - start < kLongest);
				written = s_made;
				const auto milliseconds = [](Clock::duration time)
				{
					return std::chrono::duration<double, std::milli>(time).count();
				};
				const std::string told = str::format("Pipelines: ", s_made, " made in ", milliseconds(s_time),
					" ms, the slowest ", milliseconds(s_slowest));
				lock.unlock();
				Logger::info(told);
				const std::vector<char> data = AskDriver();
				if (!data.empty() && data.size() != writtenSize && WriteStored(data))
				{
					writtenSize = data.size();
				}
				lock.lock();
			}
		}

		void Start()
		{
			const std::vector<char> stored = ReadStored();
			VkPipelineCacheCreateInfo info = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
			info.initialDataSize = stored.size();
			info.pInitialData = stored.data();
			if (s_createCache(s_device, &info, nullptr, &s_cache) != VK_SUCCESS)
			{
				info.initialDataSize = 0;
				if (s_createCache(s_device, &info, nullptr, &s_cache) != VK_SUCCESS)
				{
					s_cache = VK_NULL_HANDLE;
					return;
				}
			}
			Logger::info(str::format("Pipelines: ", stored.size() / 1024, " KB from earlier starts"));
			std::thread(KeepWriting).detach();
		}

		void Count(Clock::time_point before, uint32_t count)
		{
			const Clock::duration time = Clock::now() - before;
			std::lock_guard lock(s_mutex);
			s_made += count;
			s_time += time;
			s_slowest = std::max(s_slowest, time);
			s_madeOne.notify_one();
		}

		VkResult VKAPI_CALL CreateGraphicsPipelines(VkDevice device, VkPipelineCache, uint32_t count,
			const VkGraphicsPipelineCreateInfo* infos, const VkAllocationCallbacks* callbacks, VkPipeline* out)
		{
			std::call_once(s_isStarted, Start);
			const auto before = Clock::now();
			const VkResult result = s_createGraphics(device, s_cache, count, infos, callbacks, out);
			Count(before, count);
			return result;
		}

		VkResult VKAPI_CALL CreateComputePipelines(VkDevice device, VkPipelineCache, uint32_t count,
			const VkComputePipelineCreateInfo* infos, const VkAllocationCallbacks* callbacks, VkPipeline* out)
		{
			std::call_once(s_isStarted, Start);
			const auto before = Clock::now();
			const VkResult result = s_createCompute(device, s_cache, count, infos, callbacks, out);
			Count(before, count);
			return result;
		}
	} // namespace

	std::string CacheFolder()
	{
		const char* const cache = getenv("XDG_CACHE_HOME");
		return cache ? std::string(cache) + "/dxvk" : std::string();
	}

	PFN_vkVoidFunction PipelineCacheProc(const Driver& driver, const char* name, PFN_vkVoidFunction next)
	{
		static const bool s_isOff = getenv("SASRT_PIPELINECACHE") && *getenv("SASRT_PIPELINECACHE") == '0';
		const bool isGraphics = !std::strcmp(name, "vkCreateGraphicsPipelines");
		if (s_isOff || !next || CacheFolder().empty() || (!isGraphics && std::strcmp(name, "vkCreateComputePipelines")))
		{
			return nullptr;
		}
		s_device = driver.device;
		driver.Load(s_createCache, "vkCreatePipelineCache");
		driver.Load(s_getData, "vkGetPipelineCacheData");
		if (isGraphics)
		{
			s_createGraphics = reinterpret_cast<PFN_vkCreateGraphicsPipelines>(next);
			return AsProc(&CreateGraphicsPipelines);
		}
		s_createCompute = reinterpret_cast<PFN_vkCreateComputePipelines>(next);
		return AsProc(&CreateComputePipelines);
	}
} // namespace dxvk::vkcompat
