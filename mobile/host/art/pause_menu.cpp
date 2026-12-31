// The pause menu of the iOS version. The game reads the file in MobilePauseMenu.cpp.
//
// It holds the scenes of two of the iOS version's files as the game's own chunks, which it then loads like any file of
// its own: everything but the texts once, and the texts for each language. What is changed in them:
//   - only the scenes that the pause menu uses are kept, with the pictures and letters they show;
//   - the pictures are on one sheet of a kind the game knows, twice as large and with sharp edges: they were made for
//     a screen half as high as today's;
//   - the letters are the Windows version's larger ones, at the same size on the screen;
//   - the button to go back has names of its own, as the Windows version has another one with the same names.
#include "art.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace art
{
	namespace
	{
		// our own names, far from those of the game
		const Id kBoldPage = 0x70550b00, kDinPage = 0x70550b01;
		const Id kFirstFont = 0x70571000;     // the fonts, in the order they are met
		const Id kOwnNameChange = 0x70580000; // what the names of the button to go back are changed with (exclusive or)

		const Id kButtonBar = 0x64448f7d;                         // the scene of that button
		const Id kMissingPicture = 0x10601bec;                    // named by an object, but in neither version
		const Id kIcons[] = {0xd8da74fa, 0x71101cb2, 0x194eb136}; // which the game puts in the scenes itself

		// Icons for the options in the main menu. An app from before those were there did not keep the file they are
		// in: then another picture that it does have.
		const char* const kMainMenuFile = "iosmainfe/iosmainfe_en";

		struct MainMenuIcon
		{
			Id name;
			Id standIn;
			double size; // of the stand-in, as part of the icon
		};

		const MainMenuIcon kMainMenuIcons[] = {
			{0x52c94121, 0x1fbea8d3, 1.6}, // the credits; a star
			{0xf53ce159, 0x924e5f64, 0.6}, // the defaults; the same, larger
		};

		struct SourceFile
		{
			const char* name; // its language comes after it
			std::set<Id> scenes;
		};

		const SourceFile kSourceFiles[] = {
			{"pausemenu/pausemenu_", {0x0849ce9d, 0x1aae6742, 0xc422ad70}},
			{"ioscommonprojects/ioscommonprojects_", {kButtonBar, 0x6c6c0e6c, 0x925435ad, 0xe3f99ef5, 0xb8339331}},
		};

		Id BackButton()
		{
			return Hash("BUTTON_BAR\\BACK_BUTTON");
		}

		// ---- chunks

		struct Chunk
		{
			std::string name;
			Bytes data, relocations;
		};

		// The places of a chunk's addresses, as the game's files have them: pairs of 1 and the place, then two zeros.
		Bytes RelocationsOf(const std::vector<uint32_t>& places)
		{
			Bytes result;
			for (uint32_t place : places)
			{
				AddU32(result, 1);
				AddU32(result, place);
			}
			result.resize(result.size() + 8);
			return result;
		}

		// Without the addresses from one place up to another: the game refuses a file with an address where it expects none.
		Bytes WithoutPlaces(const Bytes& relocations, uint32_t from, uint32_t to)
		{
			std::vector<uint32_t> places;
			for (size_t at = 0; at + 8 <= relocations.size() && ReadU32(relocations, at) == 1; at += 8)
			{
				const uint32_t place = ReadU32(relocations, at + 4);
				if (place < from || place >= to)
				{
					places.push_back(place);
				}
			}
			return RelocationsOf(places);
		}

		void AddChunk(Bytes& to, const std::string& name, const Bytes& data)
		{
			const uint32_t kHead = 16, kMark = 0x44332211;
			const uint32_t used = uint32_t(data.size()), size = (kHead + used + 63) & ~63u;
			const size_t end = to.size() + size;
			to.insert(to.end(), name.begin(), name.end());
			AddU32(to, size);
			AddU32(to, used);
			AddU32(to, kMark);
			Append(to, data);
			to.resize(end);
		}

		// ---- the scenes

		struct MenuScene
		{
			Id name;
			uint32_t fitMode;
			std::vector<Id> objects;
			Bytes rest; // of its record; the same here
		};

		std::vector<MenuScene> ScenesOf(const Bytes& library, const std::set<Id>& wanted)
		{
			std::vector<MenuScene> result;
			const uint32_t count = ReadU32(library, 0);
			for (uint32_t i = 0; i < count; ++i)
			{
				const size_t record = 4 + 24ull * i;
				MenuScene scene;
				scene.name = ReadU32(library, record);
				if (!wanted.count(scene.name))
				{
					continue;
				}
				scene.fitMode = ReadU32(library, record + 8);
				scene.objects = scene.name == kButtonBar
									? std::vector<Id>{BackButton()}
									: ReadList(library, ReadU32(library, record + 12), ReadU32(library, record + 4));
				Append(scene.rest, At(library, record + 16, 8), 8);
				result.push_back(scene);
			}
			return result;
		}

		Chunk SceneChunk(const std::vector<MenuScene>& scenes)
		{
			Bytes records, lists;
			std::vector<uint32_t> addresses;
			const uint32_t firstList = uint32_t(4 + 24 * scenes.size());
			AddU32(records, uint32_t(scenes.size()));
			for (const MenuScene& scene : scenes)
			{
				const Id change = scene.name == kButtonBar ? kOwnNameChange : 0;
				addresses.push_back(uint32_t(records.size() + 12));
				AddU32(records, scene.name ^ change);
				AddU32(records, uint32_t(scene.objects.size()));
				AddU32(records, scene.fitMode);
				AddU32(records, firstList + uint32_t(lists.size()));
				Append(records, scene.rest);
				for (Id object : scene.objects)
				{
					AddU32(lists, object ^ change);
				}
			}
			Append(records, lists);
			return {"SCNE", records, RelocationsOf(addresses)};
		}

		// The pictures and fonts that the scenes show, in the order they are met.
		class Shown
		{
		public:
			std::vector<Id> pictures, fonts;

			Shown(const IosScene& file, const std::vector<MenuScene>& scenes) : m_file(file)
			{
				for (Id icon : kIcons)
				{
					AddPicture(icon);
				}
				for (const MenuScene& scene : scenes)
				{
					for (Id object : scene.objects)
					{
						AddObject(object);
					}
				}
			}

		private:
			static void AddOnce(std::vector<Id>& to, Id name)
			{
				if (std::find(to.begin(), to.end(), name) == to.end())
				{
					to.push_back(name);
				}
			}

			void AddPicture(Id name)
			{
				if (m_file.HasPicture(name))
				{
					AddOnce(pictures, name);
				}
			}

			void AddObject(Id name)
			{
				const auto found = m_file.objects.find(name);
				if (found == m_file.objects.end() || !m_seen.insert(name).second)
				{
					return;
				}
				const Object& object = found->second;
				if (object.kind == "TXTR")
				{
					AddPicture(ReadU32(m_file.ObjectData(), object.offset));
					AddPicture(ReadU32(m_file.ObjectData(), object.offset + 4));
				}
				else if (object.kind == "TEXT")
				{
					AddOnce(fonts, ReadU32(m_file.ObjectData(), object.offset));
				}
				for (Id child : m_file.ChildrenOf(object))
				{
					AddObject(child);
				}
			}

			const IosScene& m_file;
			std::set<Id> m_seen;
		};

		// ---- letters and pictures

		Id PageOf(Id iosFont)
		{
			return Letters::IsDin(iosFont) ? kDinPage : kBoldPage;
		}

		Chunk FontChunk(IosScene& scene, const std::vector<Id>& iosFonts, const Letters& letters, Id firstFont)
		{
			LinkedData library(20);
			std::vector<uint32_t> places;
			std::vector<Id> names;
			for (Id iosName : iosFonts)
			{
				const Font& iosFont = FindFont(scene.fonts, iosName);
				const Typeface& typeface = letters.For(iosName);
				const Scale scale = ScaleLike(scene, iosFont, typeface);
				const int lineHeight =
					int(nearbyint(iosFont.lineHeight / 768.0 / scale.down)); // on the screen as on iOS
				names.push_back(firstFont + Id(names.size()));
				places.push_back(AddFont(library, names.back(), typeface, PageOf(iosName), lineHeight,
					scale.across / kSceneAspect, scale.down)); // (these scenes stay in the measures of iOS)
			}

			const HashTable table(names);
			WriteU32(library.data, 8, uint32_t(names.size()));
			library.Link(12, library.Add(ListOf(table.displacements)));
			const uint32_t list = library.Add(Bytes(4 * names.size()));
			for (size_t i = 0; i < table.order.size(); ++i)
			{
				library.Link(uint32_t(list + 4 * i), places[table.order[i] - firstFont]);
			}
			library.Link(16, list);
			return {"FONT", library.data, RelocationsOf(library.links)};
		}

		Chunk PictureChunk(std::vector<NamedPicture> pictures)
		{
			std::sort(pictures.begin(), pictures.end(),
				[](const NamedPicture& a, const NamedPicture& b)
				{
					const int heightA = a.picture->height, heightB = b.picture->height;
					return heightA != heightB ? heightA > heightB : a.name < b.name;
				});
			const PictureSheet sheet(pictures);
			const Bytes dds = sheet.Dds();
			const uint32_t sheetList = uint32_t(12 + 40 * pictures.size());
			Bytes data;
			AddU32(data, uint32_t(pictures.size()));
			AddU32(data, 1); // one sheet
			AddU32(data, sheetList);
			for (const PlacedPicture& place : sheet.places)
			{
				sheet.AddRecord(data, place);
			}
			AddU32(data, sheetList + 8);
			AddU32(data, uint32_t(dds.size() + sheet.pixels.size()));
			Append(data, dds);
			Append(data, sheet.pixels);
			return {"PTEX", data, RelocationsOf({8, sheetList})};
		}

		// On a tile as the icons are: above the middle, where the text is below it. size: the picture's, as part of the
		// icon; what falls off it (of one with much air of its own) is left out.
		Picture AsIcon(const Picture& picture, double size)
		{
			const double kMiddle = 0.375; // of the height
			const int side = int(picture.width / size);
			const int left = (side - picture.width) / 2, top = int(side * kMiddle) - picture.height / 2;
			Picture result(side, side);
			for (int y = std::max(0, -top); y < std::min(picture.height, side - top); ++y)
			{
				for (int x = std::max(0, -left); x < std::min(picture.width, side - left); ++x)
				{
					std::copy_n(picture.At(x, y), 4, result.At(left + x, top + y));
				}
			}
			return result;
		}

		std::map<Id, Picture> MainMenuIcons(const std::string& ios, IosScene& scene)
		{
			std::map<Id, Picture> result;
			if (IosScene::IsKept(ios, kMainMenuFile))
			{
				IosScene mainMenu(ios, kMainMenuFile);
				for (const MainMenuIcon& icon : kMainMenuIcons)
				{
					result[icon.name] = mainMenu.PictureOf(icon.name);
				}
				return result;
			}
			for (const MainMenuIcon& icon : kMainMenuIcons)
			{
				if (scene.HasPicture(icon.standIn))
				{
					result[icon.name] = AsIcon(scene.PictureOf(icon.standIn), icon.size);
				}
			}
			return result;
		}

		// ---- the objects

		void CollectParts(const IosScene& scene, Id name, std::set<Id>& to)
		{
			if (to.insert(name).second)
			{
				for (Id child : scene.ChildrenOf(scene.ObjectOf(name)))
				{
					CollectParts(scene, child, to);
				}
			}
		}

		// Changes the names of some objects, in the table of objects and where others refer to them.
		class Renamer
		{
		public:
			static const uint32_t kEntry = 16; // the size of a place in that table

			Renamer(Bytes& objectData, const IosScene& scene, const std::set<Id>& names)
				: m_data(objectData), m_scene(scene), m_names(names)
			{
			}

			void Run()
			{
				for (const auto& entry : m_scene.objects)
				{
					RenameNeighbours(entry.second);
				}
				RenameTable();
			}

		private:
			void RenameList(size_t at, uint32_t count)
			{
				for (uint32_t i = 0; i < count; ++i)
				{
					const Id name = ReadU32(m_data, at + 4ull * i);
					if (m_names.count(name))
					{
						WriteU32(m_data, at + 4ull * i, name ^ kOwnNameChange);
					}
				}
			}

			void RenameNeighbours(const Object& object)
			{
				if (object.kind == "TEXT" || object.kind == "TXTR")
				{
					RenameList(object.offset + 12, 2);
				}
				else if (object.kind == "GORD" || object.kind == "GNRC")
				{
					RenameList(object.offset + 4, 2);
				}
				else if (object.kind == "GROP")
				{
					RenameList(object.offset + 4, 1);
					RenameList(
						ReadU32(m_data, object.offset + kGroupChildren), ReadU32(m_data, object.offset + kGroupCount));
				}
			}

			void RenameTable()
			{
				const uint32_t count = ReadU32(m_data, 8), displacements = ReadU32(m_data, 12),
							   entries = ReadU32(m_data, 16);
				std::map<Id, Bytes> entryOf; // iOS version 1.7 has an object twice: the last counts, as in Scene::objects
				for (uint32_t i = 0; i < count; ++i)
				{
					const size_t at = entries + kEntry * i;
					RenameList(at, 1);
					const uint8_t* const entry = At(m_data, at, kEntry);
					entryOf[ReadU32(m_data, at)] = Bytes(entry, entry + kEntry);
				}
				std::vector<Id> names;
				for (const auto& entry : entryOf)
				{
					names.push_back(entry.first);
				}
				const HashTable table(names);
				WriteU32(m_data, 8, uint32_t(names.size()));
				for (uint32_t i = 0; i < names.size(); ++i)
				{
					WriteU32(m_data, displacements + 4 * i, table.displacements[i]);
					const Bytes& entry = entryOf[table.order[i]];
					std::copy(entry.begin(), entry.end(), m_data.begin() + entries + kEntry * i);
				}
			}

			Bytes& m_data;
			const IosScene& m_scene;
			const std::set<Id>& m_names;
		};

		Chunk ObjectChunk(const IosScene& scene, const std::vector<Id>& iosFonts, Id firstFont)
		{
			Bytes data = scene.ObjectData();
			for (const auto& entry : scene.objects)
			{
				const uint32_t at = entry.second.offset;
				const Id shown = ReadU32(data, at);
				const auto font = std::find(iosFonts.begin(), iosFonts.end(), shown);
				if (entry.second.kind == "TEXT" && font != iosFonts.end())
				{
					WriteU32(data, at, firstFont + Id(font - iosFonts.begin()));
				}
				if (entry.second.kind == "TXTR" && shown == kMissingPicture)
				{
					WriteU32(data, at, 0);
				}
			}
			if (scene.objects.count(BackButton()))
			{
				std::set<Id> names;
				CollectParts(scene, BackButton(), names);
				Renamer(data, scene, names).Run();
			}
			const uint32_t entries = ReadU32(data, 16), before = ReadU32(scene.ObjectData(), 8), now = ReadU32(data, 8);
			return {"OBJS", data,
				WithoutPlaces(scene.relocations.at("OBJS"), entries + Renamer::kEntry * now, entries + Renamer::kEntry * before)};
		}

		// ---- the file

		// firstFont: the first name that is free for a font; goes up by those used here.
		std::vector<Chunk> ChunksOf(
			const std::string& ios, const SourceFile& file, const Letters& letters, Id& firstFont)
		{
			IosScene scene(ios, std::string(file.name) + "en");
			const std::vector<MenuScene> scenes = ScenesOf(scene.chunks["SCNE"], file.scenes);
			const Shown shown(scene, scenes);

			std::map<Id, Picture> larger;
			const auto add = [&larger](Id name, const Picture& picture)
			{
				if (std::min(picture.width, picture.height) > 0)
				{
					larger[name] = WithNarrowEdges(TwiceAsLarge(picture));
				}
			};
			for (Id name : shown.pictures)
			{
				add(name, scene.PictureOf(name));
			}
			if (file.scenes.count(kButtonBar)) // the options
			{
				for (const auto& icon : MainMenuIcons(ios, scene))
				{
					add(icon.first, icon.second);
				}
			}
			std::vector<NamedPicture> pictures;
			for (const auto& picture : larger)
			{
				pictures.push_back({picture.first, &picture.second});
			}
			std::set<Id> pages;
			for (Id font : shown.fonts)
			{
				if (pages.insert(PageOf(font)).second)
				{
					pictures.push_back({PageOf(font), &letters.For(font).page});
				}
			}

			const std::vector<Chunk> chunks = {
				PictureChunk(pictures),
				{"KFRM", scene.MovementData(), scene.relocations["KFRM"]},
				ObjectChunk(scene, shown.fonts, firstFont),
				SceneChunk(scenes),
				FontChunk(scene, shown.fonts, letters, firstFont),
			};
			firstFont += Id(shown.fonts.size());
			return chunks;
		}

		Chunk TextChunk(const std::string& ios, const SourceFile& file, const char* language)
		{
			IosScene scene(ios, std::string(file.name) + language);
			return {"TEXT", scene.chunks["TEXT"], scene.relocations["TEXT"]};
		}

		// A mark, how many files there are, and of each where its chunks and their relocations are; then those
		// themselves.
		Bytes Pack(const std::vector<std::vector<Chunk>>& files)
		{
			Bytes result((8 + 16 * files.size() + 63) & ~size_t(63));
			memcpy(result.data(), "PIOS", 4);
			WriteU32(result, 4, uint32_t(files.size()));
			for (size_t i = 0; i < files.size(); ++i)
			{
				const uint32_t data = uint32_t(result.size());
				for (const Chunk& chunk : files[i])
				{
					AddChunk(result, chunk.name, chunk.data);
				}
				const uint32_t relocations = uint32_t(result.size());
				for (const Chunk& chunk : files[i])
				{
					Bytes named(chunk.name.begin(), chunk.name.end());
					Append(named, chunk.relocations);
					AddChunk(result, "RELO", named);
				}
				const size_t entry = 8 + 16 * i;
				WriteU32(result, entry, data);
				WriteU32(result, entry + 4, relocations - data);
				WriteU32(result, entry + 8, relocations);
				WriteU32(result, entry + 12, uint32_t(result.size()) - relocations);
			}
			return result;
		}
	} // namespace

	void MakePauseMenu(const std::string& ios, const Letters& letters, const std::string& out)
	{
		std::vector<std::vector<Chunk>> files;
		Id firstFont = kFirstFont;
		for (const SourceFile& file : kSourceFiles)
		{
			files.push_back(ChunksOf(ios, file, letters, firstFont));
		}
		for (const char* language : kLanguages)
		{
			for (const SourceFile& file : kSourceFiles)
			{
				files.push_back({TextChunk(ios, file, language)});
			}
		}
		SaveFile(out, Pack(files));
	}
} // namespace art
