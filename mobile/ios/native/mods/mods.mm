#include "foundation.h"
#include "mods/mods.h"
#include "files/disk.h"
#include "files/mod_unpacker.h"
#include "files/stream.h"
#include "menu/words.h"
#include "mods/mod_shop.h"
#include "mods/site.h"
#include <filesystem>
#include <unistd.h>

using menu::Say;

namespace mods
{
	namespace
	{
		constexpr size_t kPictureMemory = 48 << 20;
		constexpr float kForUnpacking = .2f; // the last part of what is shown while a mod is fetched
		const char* const kUnfinished = ".part";

		size_t BytesOf(const menu::Picture& picture)
		{
			return size_t(picture.Width() * picture.Height()) * 4;
		}

		// Does the work, and then on the main thread what has to be done with it; what went wrong is in the log then.
		template<class Result>
		void Do(NSOperationQueue* queue, std::function<Result()> work, std::function<void(std::optional<Result>)> then)
		{
			[queue addOperationWithBlock:^{
				std::optional<Result> result;
				try
				{
					result = work();
				}
				catch (const std::exception& error)
				{
					Log("mods: %s", error.what());
				}
				dispatch_async(dispatch_get_main_queue(), ^{ then(result); });
			}];
		}

		NSString* Small(const std::string& text)
		{
			return [@(text.c_str()) lowercaseString];
		}

		std::string NoSite()
		{
			return Say("GameBanana cannot be reached. Is your device connected to the internet?");
		}
	} // namespace

	struct Mods::Work
	{
		NSOperationQueue *pages = [NSOperationQueue new], *pictures = [NSOperationQueue new];

		Work()
		{
			pages.maxConcurrentOperationCount = 1;
			pictures.maxConcurrentOperationCount = 2;
		}
	};

	Mods::Mods(const std::string& gameFolder, const std::string& ownFiles)
		: gameFolder(gameFolder), library(gameFolder, ownFiles), m_work(std::make_unique<Work>())
	{
	}

	Mods::~Mods() = default;

	void Mods::Tell(std::function<void()> changed, std::function<void(ModPointer)> added)
	{
		m_changed = std::move(changed);
		m_added = std::move(added);
	}

	void Mods::Change()
	{
		m_changed();
	}

	// ---- the list

	void Mods::Look()
	{
		if (m_found || m_isLooking || !problem.empty())
		{
			return;
		}
		m_isLooking = true;
		problem.clear();
		const auto self = shared_from_this();
		Do<std::vector<ModPointer>>(m_work->pages, ListOfShop,
			[self](std::optional<std::vector<ModPointer>> found)
			{
				self->m_isLooking = false;
				self->problem = found ? "" : NoSite();
				self->m_found = std::move(found);
				self->Change();
			});
	}

	void Mods::SetSearch(const std::string& text)
	{
		m_search = [@(text.c_str()) stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].UTF8String;
		Change();
	}

	bool Mods::Matches(const Mod& mod) const
	{
		return m_search.empty() || [Small(mod.name + " " + mod.maker + " " + mod.inShort) containsString:Small(m_search)];
	}

	std::vector<ModPointer> Mods::Shown() const
	{
		std::vector<ModPointer> shown;
		for (const ModPointer& mod : showsOwn ? library.All() : m_found.value_or(std::vector<ModPointer>()))
		{
			if (Matches(*mod))
			{
				shown.push_back(mod);
			}
		}
		return shown;
	}

	// ---- one of them

	const Details* Mods::FindDetails(const ModPointer& mod)
	{
		const auto [found, isNew] = m_details.try_emplace(mod->id);
		if (isNew)
		{
			problem.clear();
			const auto self = shared_from_this();
			Do<Details>(
				m_work->pages, [mod] { return DetailsInShop(*mod); },
				[self, mod](std::optional<Details> details)
				{
					self->problem = details ? self->problem : NoSite();
					self->m_details[mod->id] = std::move(details);
					self->Change();
				});
		}
		return found->second ? &*found->second : nullptr;
	}

	void Mods::TryAgain()
	{
		for (auto page = m_details.begin(); page != m_details.end();)
		{
			page = page->second ? std::next(page) : m_details.erase(page);
		}
		m_asked.clear();
		problem.clear();
	}

	const menu::Picture* Mods::FindPicture(const std::string& address)
	{
		const auto kept =
			std::find_if(m_pictures.begin(), m_pictures.end(), [&](const KeptPicture& each) { return each.address == address; });
		if (kept != m_pictures.end())
		{
			m_pictures.splice(m_pictures.begin(), m_pictures, kept);
			return kept->picture.get();
		}
		if (m_asked.insert(address).second)
		{
			const auto self = shared_from_this();
			Do<std::shared_ptr<const menu::Picture>>(
				m_work->pictures, [address] { return PictureInShop(address); },
				[self, address](std::optional<std::shared_ptr<const menu::Picture>> picture)
				{
					if (picture)
					{
						self->Keep(address, *picture);
						self->Change();
					}
				});
		}
		return nullptr;
	}

	void Mods::Keep(const std::string& address, std::shared_ptr<const menu::Picture> picture)
	{
		m_asked.erase(address); // (when it has to go for others, it can come again)
		m_pictures.push_front({address, std::move(picture)});
		size_t bytes = 0;
		for (auto each = m_pictures.begin(); each != m_pictures.end();)
		{
			bytes += BytesOf(*each->picture);
			const bool stays = bytes <= kPictureMemory || each == m_pictures.begin();
			each = stays ? std::next(each) : m_pictures.erase(each);
		}
	}

	void Mods::ForgetPictures()
	{
		m_pictures.clear();
	}

	// ---- fetching one

	void Mods::Stop()
	{
		if (m_isStopped)
		{
			*m_isStopped = true;
		}
	}

	// Makes the folder of a mod; false when it was stopped. show: is told how far it is, from 0 to 1.
	static bool Get(const Choice& mod, const std::string& packed, const std::string& folder, const std::atomic<bool>& isStopped,
		const std::function<void(float part)>& show)
	{
		if (mod.racers)
		{
			files::WriteRacers(folder, mod.racers);
			return true;
		}
		if (files::FreeSpace(NSTemporaryDirectory().UTF8String) < mod.size * 2)
		{
			files::Fail("there is not enough free space on the device.");
		}
		const auto goOn = [&](int64_t bytes)
		{
			show((1 - kForUnpacking) * float(bytes) / float(mod.size));
			return !isStopped;
		};
		if (!FetchFromShop(mod, packed, goOn))
		{
			return false;
		}
		files::UnpackMod(packed, {mod.version, mod.character}, folder,
			[&](int64_t bytes, int64_t of) { show(1 - kForUnpacking + kForUnpacking * float(bytes) / float(of)); });
		return true;
	}

	void Mods::Fetch(ModPointer mod, const Choice& chosen)
	{
		if (m_fetching)
		{
			return;
		}
		m_fetching = mod;
		m_fetched = 0;
		m_isStopped = std::make_shared<std::atomic<bool>>(false);
		problem.clear();
		const auto self = shared_from_this();
		const auto isStopped = m_isStopped;
		const std::string folder = library.FolderOf(*mod);
		const Choice choice = chosen;
		dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
			float shown = 0;
			const auto show = [&](float part)
			{
				if (part - shown >= .01f)
				{
					shown = part;
					const auto kept = self; // (a block would only keep the reference, and may run when all of this is done)
					dispatch_async(dispatch_get_main_queue(), ^{ kept->ShowFetched(part); });
				}
			};
			const std::string packed = std::string(NSTemporaryDirectory().UTF8String) + "/mod", unfinished = folder + kUnfinished;
			std::string wrong;
			bool isThere = false;
			std::error_code error;
			try
			{
				std::filesystem::remove_all(unfinished, error);
				if (Get(choice, packed, unfinished, *isStopped, show))
				{
					std::filesystem::remove_all(folder, error);
					isThere = !rename(unfinished.c_str(), folder.c_str());
				}
			}
			catch (const SiteIsAway& why)
			{
				Log("mod %d: %s", mod->id, why.what());
				wrong = Say("That did not work: %s", {NoSite()});
			}
			catch (const std::exception& why)
			{
				Log("mod %d: %s", mod->id, why.what());
				wrong = Say("That did not work: %s", {why.what()});
			}
			unlink(packed.c_str());
			std::filesystem::remove_all(unfinished, error);
			dispatch_async(dispatch_get_main_queue(), ^{ self->Finish(mod, isThere, wrong); });
		});
	}

	void Mods::ShowFetched(float part)
	{
		m_fetched = part;
		Change();
	}

	void Mods::Finish(const ModPointer& mod, bool isThere, const std::string& wrong)
	{
		if (isThere)
		{
			library.Add(mod);
		}
		m_fetching = nullptr;
		problem = wrong;
		Change();
		if (isThere)
		{
			m_added(mod);
		}
	}
} // namespace mods
