// Loads the game's image, build/game.macho, and runs it.
//
// The image is a Mach-O file (the format of Apple's systems, as its compiler target is one of theirs) with ARM64 code
// and 32-bit pointers. Its parts, the segments, are copied to one block of memory below 4 GB. Two lists in the file, in
// the small language of Apple's own loader, then tell what to change in that memory:
//   Rebase   which words are addresses within the image: they count from 0, and get the place where the image is added
//   Bind     which words are addresses of functions and variables that the host has, by name (imports.cpp)
#include "guest.h"
#include "loader.h"
#include "old_processor.h"
#include <algorithm>
#include <sys/mman.h>
#include <vector>

u32 g_constructor;

namespace
{
	// ---- the file's layout

	const u32 kMagic32Bit = 0xFEEDFACE;

	struct FileHeader
	{
		u32 magic, processor, processorKind, fileKind, commands, commandsSize, flags;
	};

	const u32 kSegmentCommand = 1, kLinksCommand = 0x22;
	const u32 kMustBeUnderstood = 0x80000000; // a flag in the kind of a command

	struct Command
	{
		u32 kind, size;
	};

	struct SegmentCommand
	{
		Command command;
		char name[16];
		u32 address, addressSize, fileOffset, fileSize, mostProtection, firstProtection, sections, flags;
	};

	struct SectionHeader // these follow their segment's command
	{
		char name[16], segment[16];
		u32 address, size, fileOffset, alignment, relocations, relocationCount, flags, reserved[2];
	};

	struct FilePart
	{
		u32 offset, size;
	};

	struct LinksCommand
	{
		Command command;
		FilePart rebase, bind, weakBind, lazyBind, exports;
	};

	static_assert(sizeof(FileHeader) == 28 && sizeof(SegmentCommand) == 56 && sizeof(SectionHeader) == 68, "Mach-O");

	// ---- the image in memory

	struct Section
	{
		u32 address, size;
	};

	u8* g_image; // addresses in the file count from here
	u32 g_imageSize, g_entry;
	Section g_instructions, g_constructors, g_threadData, g_threadZeros;

	// Reads the numbers of the loader's lists: 7 bits a byte, the lowest first; the 8th tells that there is more.
	class ListReader
	{
	public:
		ListReader(const u8* start, const u8* end) : m_at(start), m_end(end) {}

		bool HasMore() const { return m_at < m_end; }

		u8 Byte() { return *m_at++; }

		u32 Number()
		{
			u64 value = 0;
			for (int shift = 0;; shift += 7)
			{
				const u8 byte = Byte();
				value |= u64(byte & 0x7F) << shift;
				if (!(byte & 0x80))
				{
					return u32(value);
				}
			}
		}

		i64 SignedNumber()
		{
			i64 value = 0;
			int shift = 0;
			u8 byte;
			do
			{
				byte = Byte();
				value |= i64(byte & 0x7F) << shift;
				shift += 7;
			} while (byte & 0x80);
			if (byte & 0x40 && shift < 64)
			{
				value |= -(i64(1) << shift);
			}
			return value;
		}

		const char* Text()
		{
			const char* const text = reinterpret_cast<const char*>(m_at);
			m_at += strlen(text) + 1;
			return text;
		}

	private:
		const u8 *m_at, *m_end;
	};

	// In both lists each byte has an operation in its upper half and a small number in its lower half.
	const u8 kOperation = 0xF0, kSmallNumber = 0x0F;

	enum RebaseOperation : u8
	{
		kRebaseEnd = 0x00,
		kRebaseSetType = 0x10,
		kRebaseSetPlace = 0x20,
		kRebaseSkip = 0x30,
		kRebaseSkipWords = 0x40,
		kRebaseSmallNumber = 0x50,
		kRebaseNumber = 0x60,
		kRebaseOneAndSkip = 0x70,
		kRebaseNumberWithGaps = 0x80,
	};

	enum BindOperation : u8
	{
		kBindEnd = 0x00,
		kBindSetLibrary = 0x10,
		kBindSetLibraryNumber = 0x20,
		kBindSetSpecialLibrary = 0x30,
		kBindSetName = 0x40,
		kBindSetType = 0x50,
		kBindSetAddend = 0x60,
		kBindSetPlace = 0x70,
		kBindSkip = 0x80,
		kBindOne = 0x90,
		kBindOneAndSkip = 0xA0,
		kBindOneAndSkipWords = 0xB0,
		kBindNumberWithGaps = 0xC0,
	};

	u32& WordAt(u32 place)
	{
		return *reinterpret_cast<u32*>(g_image + place);
	}

	void Rebase(ListReader list, const std::vector<u32>& segments)
	{
		u32 place = 0;
		const auto rebase = [&place](u32 count, u32 gap)
		{
			for (u32 i = 0; i < count; ++i)
			{
				WordAt(place) += G(g_image);
				place += 4 + gap;
			}
		};
		while (list.HasMore())
		{
			const u8 byte = list.Byte();
			const u8 number = byte & kSmallNumber;
			switch (byte & kOperation)
			{
			case kRebaseEnd:
				return;
			case kRebaseSetType:
				break;
			case kRebaseSetPlace:
				place = segments[number] + list.Number();
				break;
			case kRebaseSkip:
				place += list.Number();
				break;
			case kRebaseSkipWords:
				place += number * 4;
				break;
			case kRebaseSmallNumber:
				rebase(number, 0);
				break;
			case kRebaseNumber:
				rebase(list.Number(), 0);
				break;
			case kRebaseOneAndSkip:
				rebase(1, list.Number());
				break;
			case kRebaseNumberWithGaps:
			{
				const u32 count = list.Number();
				const u32 gap = list.Number();
				rebase(count, gap);
				break;
			}
			default:
				Fatal("rebase opcode %x", byte & kOperation);
			}
		}
	}

	enum class BindKind
	{
		AtOnce,
		Lazy // meant to be looked up one by one at their first call: here kBindEnd only ends the entry of one function
	};

	void Bind(ListReader list, const std::vector<u32>& segments, BindKind kind)
	{
		const char* name = "";
		i64 addend = 0;
		u32 place = 0;
		const auto bind = [&]
		{
			u32 target = GuestImport(name);
			if (!target)
			{
				target = MissingThunk(name);
			}
			WordAt(place) = target + u32(addend);
			place += 4;
		};
		while (list.HasMore())
		{
			const u8 byte = list.Byte();
			const u8 number = byte & kSmallNumber;
			switch (byte & kOperation)
			{
			case kBindEnd:
				if (kind == BindKind::AtOnce)
				{
					return;
				}
				break;
			case kBindSetLibrary:
			case kBindSetSpecialLibrary:
			case kBindSetType:
				break;
			case kBindSetLibraryNumber:
				list.Number();
				break;
			case kBindSetName:
				name = list.Text();
				break;
			case kBindSetAddend:
				addend = list.SignedNumber();
				break;
			case kBindSetPlace:
				place = segments[number] + list.Number();
				break;
			case kBindSkip:
				place += list.Number();
				break;
			case kBindOne:
				bind();
				break;
			case kBindOneAndSkip:
				bind();
				place += list.Number();
				break;
			case kBindOneAndSkipWords:
				bind();
				place += number * 4;
				break;
			case kBindNumberWithGaps:
			{
				const u32 count = list.Number();
				const u32 gap = list.Number();
				for (u32 i = 0; i < count; ++i)
				{
					bind();
					place += gap;
				}
				break;
			}
			default:
				Fatal("bind opcode %x", byte & kOperation);
			}
		}
	}

	// ---- the file

	class ImageFile
	{
	public:
		explicit ImageFile(const char* path)
		{
			ReadFile(path);
			const FileHeader header = Read<FileHeader>(0);
			if (header.magic != kMagic32Bit)
			{
				Fatal("not a 32-bit image: %x", header.magic);
			}
			size_t offset = sizeof(FileHeader);
			for (u32 i = 0; i < header.commands; ++i)
			{
				const Command command = Read<Command>(offset);
				const u32 kind = command.kind & ~kMustBeUnderstood;
				if (kind == kSegmentCommand)
				{
					ReadSegment(offset);
				}
				else if (kind == kLinksCommand)
				{
					m_links = Read<LinksCommand>(offset);
				}
				offset += command.size;
			}
		}

		void CopyToImage() const
		{
			for (const SegmentCommand& segment : m_segments)
			{
				if (segment.fileSize)
				{
					memcpy(g_image + segment.address, &m_bytes[segment.fileOffset], segment.fileSize);
				}
			}
		}

		void Connect() const
		{
			std::vector<u32> places;
			for (const SegmentCommand& segment : m_segments)
			{
				places.push_back(segment.address);
			}
			Rebase(ListIn(m_links.rebase), places);
			Bind(ListIn(m_links.bind), places, BindKind::AtOnce);
			Bind(ListIn(m_links.lazyBind), places, BindKind::Lazy);
		}

		// The place of the one symbol that the image exports, the game's WinMain. The exports are a tree in which each
		// step adds letters to the name; with one name it is a single path.
		u32 FindEntry() const
		{
			const u8* const tree = &m_bytes[m_links.exports.offset];
			u32 node = 0;
			for (;;)
			{
				ListReader reader(tree + node, tree + m_links.exports.size);
				if (reader.Byte()) // how much it tells about a symbol that ends here
				{
					reader.Number(); // flags
					return reader.Number();
				}
				if (!reader.Byte()) // how many branches there are
				{
					Fatal("no entry point");
				}
				reader.Text();
				node = reader.Number();
			}
		}

		// The first segment is the code.
		u32 CodeSize() const { return m_segments[0].fileSize; }

	private:
		void ReadFile(const char* path)
		{
			FILE* const file = fopen(path, "rb");
			if (!file)
			{
				Fatal("no game image at %s", path);
			}
			fseek(file, 0, SEEK_END);
			m_bytes.resize(ftell(file));
			fseek(file, 0, SEEK_SET);
			if (fread(m_bytes.data(), 1, m_bytes.size(), file) != m_bytes.size())
			{
				Fatal("reading %s", path);
			}
			fclose(file);
		}

		template <class T>
		T Read(size_t offset) const
		{
			T value;
			memcpy(&value, &m_bytes[offset], sizeof value);
			return value;
		}

		void ReadSegment(size_t offset)
		{
			const SegmentCommand segment = Read<SegmentCommand>(offset);
			m_segments.push_back(segment);
			g_imageSize = std::max(g_imageSize, segment.address + segment.addressSize);
			for (u32 i = 0; i < segment.sections; ++i)
			{
				const size_t place = offset + sizeof(SegmentCommand) + i * sizeof(SectionHeader);
				const SectionHeader header = Read<SectionHeader>(place);
				const auto isNamed = [&header](const char* name)
				{
					return !strncmp(header.name, name, sizeof header.name);
				};
				const Section section = {header.address, header.size};
				if (isNamed("__text"))
				{
					g_instructions = section;
				}
				else if (isNamed("__mod_init_func"))
				{
					g_constructors = section;
				}
				else if (isNamed("__thread_data"))
				{
					g_threadData = section;
				}
				else if (isNamed("__thread_bss"))
				{
					g_threadZeros = section;
				}
			}
		}

		ListReader ListIn(FilePart part) const
		{
			const u8* const start = &m_bytes[part.offset];
			return ListReader(start, start + part.size);
		}

		std::vector<u8> m_bytes;
		std::vector<SegmentCommand> m_segments;
		LinksCommand m_links = {};
	};

	// The thread-local variables that start as 0 come after those that start with a value.
	u32 ThreadStorageSize()
	{
		const u32 start = g_threadData.size ? g_threadData.address : g_threadZeros.address;
		return g_threadZeros.size ? g_threadZeros.address + g_threadZeros.size - start : g_threadData.size;
	}

	void MakeCodeExecutable(u32 size)
	{
		char* const start = reinterpret_cast<char*>(g_image);
		__builtin___clear_cache(start, start + size);
		if (mprotect(g_image, size, PROT_READ | PROT_EXEC))
		{
			Fatal("the code can't be made executable");
		}
	}

	void LogMissingImports()
	{
		std::string names;
		for (const auto& entry : MissingImports())
		{
			names += " " + entry.first;
		}
		if (!names.empty())
		{
			Log("missing:%s", names.c_str());
		}
	}
} // namespace

void LoadGame(const char* imagePath, const char* mapPath)
{
	const ImageFile file(imagePath);
	const size_t kRoomAfterImage = 0x80000;
	g_image = static_cast<u8*>(low::Map(g_imageSize + kRoomAfterImage, PROT_READ | PROT_WRITE));
	if (!g_image)
	{
		Fatal("no room below 4 GB");
	}
	SetImagePlace(G(g_image), g_imageSize);
	file.CopyToImage();
	MakeRoomForThunks();
	const u32 threadStorage = ThreadStorageSize();
	SetThreadStorage(g_image + g_threadData.address, g_threadData.size, threadStorage);
	file.Connect();
	g_entry = file.FindEntry();
	FitCodeToProcessor(&WordAt(g_instructions.address), g_instructions.size);
	MakeCodeExecutable(file.CodeSize());
	const size_t functions = ReadFunctionNames(mapPath);
	Log("image at %p, %u KB, entry %x, %zu imports missing, %zu symbols, thread storage %u", g_image, g_imageSize >> 10,
		g_entry, MissingImports().size(), functions, threadStorage);
	LogMissingImports();
}

void RunGameConstructors()
{
	typedef void Constructor(int argc, void* argv, void* environment, void* apple);
	const u32* const constructors = reinterpret_cast<u32*>(g_image + g_constructors.address);
	for (u32 i = 0; i < g_constructors.size / sizeof(u32); ++i)
	{
		g_constructor = constructors[i];
		H<Constructor>(g_constructor)(0, nullptr, nullptr, nullptr);
	}
}

int RunGameMain()
{
	typedef int WinMain(u64 instance, u64 previousInstance, u64 commandLine, int show);
	const u64 kInstance = 0x400000; // as GetModuleHandle(0) gives it
	const int kShow = 5;
	return H<WinMain>(G(g_image + g_entry))(kInstance, 0, G(low::String("")), kShow);
}
