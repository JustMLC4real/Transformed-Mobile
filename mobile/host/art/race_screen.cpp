// The race screen of the iOS version (position, laps, timers, name tags, notices), made ready for the 16:9 screen of
// the Windows version, and the introduction of a track. The game reads the files in HudOverlay.h.
//
// The parts have the same names in both versions. The game looks in these files first and leaves the rest of its own
// screen as it is, so whatever it does with a part has to be possible with these too.
#include "art.h"
#include "art_names.h" // kHudNames
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>

namespace art
{
	namespace
	{
		// our own names, far from those of the game
		const Id kRaceMovements = 0x70560000, kIntroMovements = 0x70568000, kFonts = 0x70570000;
		const Id kPictures = 0x70550800, kBoldPage = 0x70550a00, kDinPage = 0x70550a01;

		const char* const kRaceScreen = "HUD_1PLAYER_P1\\";
		const char* const kIntroduction = "INLINE3_TRACK_INTRO\\";

		// The iOS version shows its scene of 1024 x 768 with the pixels at their own size in the middle of the screen,
		// which is 1136 x 640 at 16:9 (SiffRendererEm::Initialise). In heights of that screen:
		const double kSceneScale = 768 / 640.0;
		const double kSceneLeft = kScreenAspect / 2 - kSceneScale * kSceneAspect / 2, kSceneTop = .5 - kSceneScale / 2;

		const int kDeepest = 30;

		// Where a part hangs (HudOverlay.h's Root).
		enum Side
		{
			kSide_Left = -1,
			kSide_None = 0,
			kSide_Right = 1,
			kSide_WholeScreen = 2,
			kSide_AsWideAsScreen = 3,
			kSide_ComesIn = 4,     // from beyond the screen's edge
			kSide_ComesInLeft = 5, // the same, and hangs from the left
		};

		struct Root
		{
			Id name;
			Side side;
		};

		struct Converted
		{
			std::string kind;
			Bytes data;
			std::vector<Id> children;
		};

		// Puts the parts of one iOS screen into the coordinates of the Windows version's.
		class ScreenConverter
		{
		public:
			ScreenConverter(IosScene& ios, PcScene& pc, const std::string& screen, Id firstMovement);

			// Everything inside the part is converted with it.
			void AddPart(Id name, const double anchor[2], bool slidesPast = false);

			// A part whose place the game sets.
			void AddLoosePart(Id name) { Convert(name, nullptr, false, 0); }

			void AddRoot(Id name, Side side) { roots.push_back({name, side}); }

			Id NameOf(const std::string& part) const { return Hash(m_screen + part); }

			// What the game calls a part whose names the versions have the other way round.
			std::unordered_map<Id, Id> otherNames;
			// How a text's font is changed; each screen has a way of its own.
			std::function<void(Bytes& data, std::vector<KeyFrame>& frames)> convertText;

			uint32_t AddMovements(LinkedData& to) const;
			uint32_t AddObjects(LinkedData& to) const;
			uint32_t AddRoots(LinkedData& to) const;
			const Converted& ObjectOf(Id name) const;

			std::vector<std::pair<Id, Id>> ownPictures; // those only the iOS version has: its name for it, and ours
			std::vector<Root> roots;

			Id FirstMovement() const { return m_firstMovement; }

			size_t MovementCount() const { return m_movements.size(); }

		private:
			void Convert(Id name, const double* anchor, bool slidesPast, int depth);
			void AddMomentsOfPc(Id name, std::vector<KeyFrame>& frames) const;
			void MakeAtItsSize(Movement& movement, double& originX, double& originY) const;
			void SlidePast(const std::string& kind, std::vector<KeyFrame>& frames) const;
			void ConvertPictures(Bytes& data);
			std::vector<Id> ShownChildren(const Object& object) const;
			bool IsShown(Id name) const;
			Id GameName(Id name) const;

			IosScene& m_ios;
			PcScene& m_pc;
			std::string m_screen;
			Id m_firstMovement;
			std::set<Id> m_largeArrows; // whose size the game sets
			std::vector<Movement> m_movements;
			std::unordered_map<Id, Converted> m_objects;
			std::vector<Id> m_order; // of the objects, as they were met
		};

		ScreenConverter::ScreenConverter(IosScene& ios, PcScene& pc, const std::string& screen, Id firstMovement)
			: m_ios(ios), m_pc(pc), m_screen(screen), m_firstMovement(firstMovement)
		{
			for (const std::string name : kHudNames)
			{
				if (name.find("ARROW_LARGE") != std::string::npos)
				{
					m_largeArrows.insert(NameOf(name));
				}
			}
		}

		Id ScreenConverter::GameName(Id name) const
		{
			const auto found = otherNames.find(name);
			return found == otherNames.end() ? name : found->second;
		}

		void ScreenConverter::AddPart(Id name, const double anchor[2], bool slidesPast)
		{
			Convert(name, anchor, slidesPast, 0);
		}

		// The moments the game can send the Windows version's object to, for those the iOS version's doesn't have: at
		// the same time, with what lies between its own.
		void ScreenConverter::AddMomentsOfPc(Id name, std::vector<KeyFrame>& frames) const
		{
			const auto found = m_pc.objects.find(name);
			if (found == m_pc.objects.end() || !IsKnownKind(found->second.kind))
			{
				return;
			}
			std::set<Id> there;
			for (const KeyFrame& frame : frames)
			{
				there.insert(frame.name);
			}
			for (const KeyFrame& wanted : m_pc.MovementOf(found->second).frames)
			{
				if (there.count(wanted.name))
				{
					continue;
				}
				const auto after = std::find_if(
					frames.begin(), frames.end(), [&](const KeyFrame& frame) { return frame.time > wanted.time; });
				const KeyFrame before = after == frames.begin() ? frames.front() : *(after - 1);
				const KeyFrame next = after == frames.end() ? before : *after;
				const bool isBetween = after != frames.end() && wanted.time > before.time;
				const double share =
					isBetween ? (double(wanted.time) - before.time) / (double(next.time) - before.time) : 0;

				KeyFrame made = before;
				made.name = wanted.name;
				made.time = wanted.time;
				for (int c = 0; c < 4; ++c)
				{
					made.colour[c] =
						uint8_t(nearbyint(before.colour[c] + (double(next.colour[c]) - before.colour[c]) * share));
				}
				for (double KeyFrame::* value : {&KeyFrame::x, &KeyFrame::y, &KeyFrame::scaleX, &KeyFrame::scaleY,
						 &KeyFrame::rotation, &KeyFrame::unknown})
				{
					made.*value = before.*value + (next.*value - before.*value) * share;
				}
				frames.insert(after, made);
			}
		}

		// The game sets this one's scale, so its own has to be 1.
		void ScreenConverter::MakeAtItsSize(Movement& movement, double& originX, double& originY) const
		{
			const double scaleX = movement.frames[0].scaleX, scaleY = movement.frames[0].scaleY;
			for (const KeyFrame& frame : movement.frames)
			{
				if (frame.scaleX != scaleX || frame.scaleY != scaleY)
				{
					return;
				}
			}
			movement.width *= scaleX;
			movement.height *= scaleY;
			for (KeyFrame& frame : movement.frames)
			{
				frame.x += originX - originX * scaleX;
				frame.y += originY - originY * scaleY;
				frame.scaleX = frame.scaleY = 1;
			}
			originX *= scaleX;
			originY *= scaleY;
		}

		// The iOS version's group for the introduction comes in from the left in 22 frames and leaves to the right in
		// 10, all of it at once; here each part does, as the game plays them one by one.
		void ScreenConverter::SlidePast(const std::string& kind, std::vector<KeyFrame>& frames) const
		{
			const double kFar = 1.465 * kSceneScale * kSceneAspect / kScreenAspect;

			const struct
			{
				const char* name;
				uint32_t time;
				double shift;
			} moments[] = {
				{kind == "GROP" ? "ANIM_ON_START" : "AMIN_ON_START", 0, -kFar}, // (the game's own spelling)
				{"ANIM_ON_END", 22, 0},
				{"ANIM_OFF_START", 23, 0},
				{"ANIM_OFF_END", 33, kFar},
			};

			const KeyFrame inPlace = frames.back();
			frames.clear();
			for (const auto& moment : moments)
			{
				KeyFrame frame = inPlace;
				frame.name = Hash(moment.name);
				frame.time = moment.time;
				frame.x += moment.shift;
				frames.push_back(frame);
			}
		}

		void ScreenConverter::ConvertPictures(Bytes& data)
		{
			// the lap signs are in both versions, but light blue in the Windows one
			const Id kLapSigns[] = {0x7365e28b, 0xab11ca5c};
			for (size_t at : {0, 4})
			{
				const Id picture = ReadU32(data, at);
				const bool isInPc = m_pc.HasPicture(picture);
				const bool isLapSign = picture == kLapSigns[0] || picture == kLapSigns[1];
				if (!picture || (isInPc && !isLapSign))
				{
					continue;
				}
				if (!isInPc && !m_ios.HasPicture(picture))
				{
					WriteU32(data, at, 0);
					continue;
				}
				auto own = std::find_if(ownPictures.begin(), ownPictures.end(),
					[&](const std::pair<Id, Id>& entry) { return entry.first == picture; });
				if (own == ownPictures.end())
				{
					own = ownPictures.insert(own, {picture, kPictures + Id(ownPictures.size())});
				}
				WriteU32(data, at, own->second);
			}
		}

		// The name tags have a place for a picture from Facebook, which the iOS version never shows
		// and the game doesn't know.
		bool ScreenConverter::IsShown(Id name) const
		{
			const Id kFacebookPicture = 0x18f68c40;
			const Object object = m_ios.ObjectOf(name);
			return object.kind != "TXTR" || ReadU32(m_ios.ObjectData(), object.offset) != kFacebookPicture;
		}

		std::vector<Id> ScreenConverter::ShownChildren(const Object& object) const
		{
			std::vector<Id> result;
			for (Id child : m_ios.ChildrenOf(object))
			{
				const auto found = m_ios.objects.find(child);
				if (found != m_ios.objects.end() && IsKnownKind(found->second.kind) && IsShown(child))
				{
					result.push_back(child);
				}
			}
			return result;
		}

		// The places in an object where names of others are that this file doesn't have (such as the next and previous
		// button).
		std::vector<size_t> NeighbourPlaces(const std::string& kind)
		{
			if (kind == "TXTR" || kind == "TEXT")
			{
				return {0x14, 0x18, 0x1c, 0x20, 0x24};
			}
			return kind == "GROP" ? std::vector<size_t>{8, 12} : std::vector<size_t>{12, 16, 20};
		}

		// anchor: the place of what a part of the screen hangs from; null for what is inside such a part, or placed by
		// the game
		void ScreenConverter::Convert(Id iosName, const double* anchor, bool slidesPast, int depth)
		{
			const Id kFinishBand = 0x2e4b3786;
			const Object object = m_ios.ObjectOf(iosName);
			if (depth > kDeepest || !IsKnownKind(object.kind))
			{
				Fail("a part of the iOS version's screen is of another kind");
			}
			const Id name = GameName(iosName);
			const ObjectLayout layout = LayoutOf(object.kind);
			const uint8_t* const start = At(m_ios.ObjectData(), object.offset, layout.size);
			Bytes data(start, start + layout.size);
			double originX = ReadFloat(data, layout.origin), originY = ReadFloat(data, layout.origin + 4);
			Movement movement = m_ios.MovementOf(object);
			std::vector<KeyFrame>& frames = movement.frames;

			AddMomentsOfPc(name, frames);
			if (name == kFinishBand) // over all of a wider screen too
			{
				for (KeyFrame& frame : frames)
				{
					frame.x -= .5;
					frame.scaleX *= 1.8;
				}
			}
			if (name == NameOf("SCORING_GROUP_MAIN")) // the game slides it itself
			{
				for (KeyFrame& frame : frames)
				{
					frame.x = frames[0].x;
				}
			}
			if (object.kind == "TXTR" && !anchor && m_largeArrows.count(name))
			{
				MakeAtItsSize(movement, originX, originY);
			}
			for (KeyFrame& frame : frames)
			{
				if (anchor)
				{
					frame.x = (kSceneLeft + kSceneScale * (anchor[0] + frame.x) * kSceneAspect +
								  (kSceneScale - 1) * originX * kSceneAspect) /
							  kScreenAspect;
					frame.y = kSceneTop + kSceneScale * (anchor[1] + frame.y) + (kSceneScale - 1) * originY;
					frame.scaleX *= kSceneScale;
					frame.scaleY *= kSceneScale;
				}
				else
				{
					frame.x *= kSceneAspect / kScreenAspect;
				}
			}
			if (slidesPast && anchor)
			{
				SlidePast(object.kind, frames);
			}
			if (object.kind == "TEXT")
			{
				WriteFloat(data, kTextWidth, ReadFloat(data, kTextWidth) * kSceneAspect / kScreenAspect);
				convertText(data, frames);
			}
			if (object.kind == "TXTR")
			{
				ConvertPictures(data);
			}

			movement.width *= kSceneAspect / kScreenAspect;
			WriteU32(data, layout.movement, m_firstMovement + Id(m_movements.size()));
			WriteFloat(data, layout.origin, originX * kSceneAspect / kScreenAspect);
			WriteFloat(data, layout.origin + 4, originY);
			m_movements.push_back(movement);
			for (size_t at : NeighbourPlaces(object.kind))
			{
				WriteU32(data, at, 0);
			}

			const std::vector<Id> children = ShownChildren(object);
			Converted converted = {object.kind, data, {}};
			for (Id child : children)
			{
				converted.children.push_back(GameName(child));
			}
			if (!m_objects.count(name))
			{
				m_order.push_back(name);
			}
			m_objects[name] = converted;
			for (Id child : children)
			{
				Convert(child, nullptr, false, depth + 1);
			}
		}

		uint32_t ScreenConverter::AddMovements(LinkedData& to) const
		{
			std::vector<uint32_t> places;
			for (const Movement& movement : m_movements)
			{
				Bytes frames;
				for (const KeyFrame& frame : movement.frames)
				{
					AddU32(frames, frame.name);
					AddU32(frames, frame.time);
					Append(frames, frame.colour, 4);
					for (double value : {frame.x, frame.y, frame.scaleX, frame.scaleY})
					{
						AddFloat(frames, value);
					}
					Append(frames, frame.layer, 4);
					AddFloat(frames, frame.rotation);
					AddFloat(frames, frame.unknown);
					Append(frames, frame.cornerColours);
				}
				places.push_back(to.Add(frames));
			}

			Bytes table;
			for (size_t i = 0; i < m_movements.size(); ++i)
			{
				AddU32(table, m_firstMovement + Id(i));
				AddU32(table, 0);
				AddI16(table, int(m_movements[i].frames.size()));
				AddI16(table, 0);
				AddFloat(table, m_movements[i].width);
				AddFloat(table, m_movements[i].height);
			}
			const uint32_t tableAt = to.Add(table);
			for (size_t i = 0; i < places.size(); ++i)
			{
				to.Link(uint32_t(tableAt + 20 * i + 4), places[i]);
			}
			return tableAt;
		}

		const Converted& ScreenConverter::ObjectOf(Id name) const
		{
			const auto found = m_objects.find(name);
			if (found == m_objects.end())
			{
				Fail("a part of the iOS version's screen is missing");
			}
			return found->second;
		}

		uint32_t ScreenConverter::AddRoots(LinkedData& to) const
		{
			Bytes list;
			for (const Root& root : roots)
			{
				const Converted& object = ObjectOf(root.name);
				AddU32(list, root.name);
				AddU32(list, uint32_t(root.side));
				AddU32(list, ReadU32(object.data, LayoutOf(object.kind).movement) - m_firstMovement);
			}
			return to.Add(list);
		}

		uint32_t ScreenConverter::AddObjects(LinkedData& to) const
		{
			const HashTable names(m_order);
			std::unordered_map<Id, uint32_t> places;
			for (Id name : m_order)
			{
				const Converted& object = m_objects.at(name);
				const uint32_t place = places[name] = to.Add(object.data);
				if (object.kind != "GROP")
				{
					continue;
				}
				WriteU32(to.data, place + kGroupCount, uint32_t(object.children.size()));
				WriteU32(to.data, place + kGroupChildren, 0);
				if (!object.children.empty())
				{
					to.Link(place + kGroupChildren, to.Add(ListOf(object.children)));
				}
			}

			Bytes table;
			for (Id name : names.order)
			{
				const std::string& kind = m_objects.at(name).kind;
				AddU32(table, name);
				table.insert(table.end(), kind.begin(), kind.end());
				table.resize(table.size() + 8);
			}
			const uint32_t tableAt = to.Add(table);
			for (size_t i = 0; i < names.order.size(); ++i)
			{
				to.Link(uint32_t(tableAt + 16 * i + 8), places[names.order[i]]);
			}
			const uint32_t library = to.Add(ListOf({0, 0, uint32_t(names.order.size()), 0, 0}));
			to.Link(library + 12, to.Add(ListOf(names.displacements)));
			to.Link(library + 16, tableAt);
			return library;
		}

		// The fonts of the race screen; the introduction has none of its own.
		struct MadeFont
		{
			const Typeface* typeface;
			Id page;
			Scale scale;
		};

		uint32_t AddFonts(LinkedData& to, const std::vector<MadeFont>& fonts)
		{
			std::vector<uint32_t> places;
			std::vector<Id> names;
			for (const MadeFont& font : fonts)
			{
				names.push_back(kFonts + Id(names.size()));
				places.push_back(AddFont(to, names.back(), *font.typeface, font.page, font.typeface->font.lineHeight,
					font.scale.across / kScreenAspect, font.scale.down));
			}
			const HashTable table(names);
			const uint32_t list = to.Add(Bytes(4 * names.size()));
			for (size_t i = 0; i < names.size(); ++i)
			{
				to.Link(uint32_t(list + 4 * i), places[table.order[i] - kFonts]);
			}
			const uint32_t library = to.Add(ListOf({0, 0, uint32_t(names.size()), 0, 0}));
			to.Link(library + 12, to.Add(names.empty() ? Bytes(4) : ListOf(table.displacements)));
			to.Link(library + 16, list);
			return library;
		}

		uint32_t AddTexts(LinkedData& to, const std::vector<TextPair>& texts)
		{
			const uint32_t list = to.Add(Bytes(8 * texts.size()));
			uint32_t place = list;
			for (const TextPair& pair : texts)
			{
				for (const std::string& text : {pair.pc, pair.ios})
				{
					to.Link(place, to.Add(Bytes(text.c_str(), text.c_str() + text.size() + 1)));
					place += 4;
				}
			}
			return list;
		}

		// noticeLetters: how wide the iOS version's own letters are in a notice, to these; the game slides it in that
		// far
		void SaveScreen(const std::string& path, const ScreenConverter& screen, Id mainObject,
			const std::vector<MadeFont>& fonts, double noticeLetters, const std::vector<TextPair>& texts)
		{
			const size_t kHeadSize = 64; // HudOverlay.h's File
			LinkedData file(kHeadSize);
			const uint32_t movements = screen.AddMovements(file);
			const uint32_t library = screen.AddObjects(file);
			const uint32_t fontLibrary = AddFonts(file, fonts);
			const uint32_t textList = AddTexts(file, texts);
			const uint32_t rootList = screen.AddRoots(file);
			const uint32_t linkList = file.Add(ListOf(file.links));

			Bytes head = {'H', 'I', 'O', 'S'};
			for (uint32_t value :
				{uint32_t(file.data.size()), linkList, uint32_t(file.links.size()), library, movements,
					uint32_t(screen.MovementCount()), fontLibrary, rootList, uint32_t(screen.roots.size()), mainObject})
			{
				AddU32(head, value);
			}
			AddFloat(head, noticeLetters);
			AddU32(head, screen.FirstMovement());
			AddU32(head, textList);
			AddU32(head, uint32_t(texts.size()));
			std::copy(head.begin(), head.end(), file.data.begin());
			SaveFile(path, file.data);
		}

		// Names that are the other way round in the two versions.
		std::unordered_map<Id, Id> RaceScreenNames(const ScreenConverter& screen)
		{
			std::unordered_map<Id, Id> names;
			// the running time of a time attack and the difference that pops out (the iOS version's
			// HUDHashMap::Initialise)
			const Id lap = screen.NameOf("TIME_CENTRAL_LAP_WT"), total = screen.NameOf("TIME_CENTRAL_TOTAL_WT");
			names[lap] = total;
			names[total] = lap;
			// the parts of the name tags 1 to 9 end in _1 to _9 in the iOS version, and in _0 to _8 in the Windows
			// version
			const std::string lastTag = "_8";
			for (const std::string name : kHudNames)
			{
				const bool isOfTag = name.find("OPP0") != std::string::npos || name == "FLARE_ALL_START_DROPLET_8";
				if (!isOfTag || name.size() <= lastTag.size() ||
					name.compare(name.size() - lastTag.size(), std::string::npos, lastTag))
				{
					continue;
				}
				const std::string part = name.substr(0, name.size() - 1);
				for (int tag = 0; tag < 9; ++tag)
				{
					names[screen.NameOf(part + std::to_string(tag + 1))] = screen.NameOf(part + std::to_string(tag));
				}
			}
			names[0x906cd363] = screen.NameOf("FLARE_ALL_START_DROPLET_4"); // (tag 5's has an odd name there)
			// and those of the racer's item begin with the tag's number there
			for (const std::string part : {"_ARROW_SMALL", "_ARROW_SMALL_BACK", "_ARROW_SMALL_GROUP"})
			{
				for (int tag = 1; tag <= 9; ++tag)
				{
					names[screen.NameOf("OPP" + std::to_string(tag) + part)] =
						screen.NameOf("OPP0" + part + "_" + std::to_string(tag - 1));
				}
			}
			return names;
		}

		void AddRaceScreenParts(ScreenConverter& screen, const IosScene& ios)
		{
			const double kIsThere = 150; // the moment at which everything has come in
			const Id kNotices = 0x2b7f60e8;

			const struct
			{
				const char* anchor;
				Side side;
				std::vector<Id> parts;
			} hanging[] = {
				{"ANCHOR_TOPLEFT", kSide_Left,
					{screen.NameOf("POS_GROUP"), screen.NameOf("POS_GROUP_RING"), screen.NameOf("LAP_GROUP"),
						screen.NameOf("VERSUS_GAUGE"), screen.NameOf("BATTLE_RACE"), screen.NameOf("PLAYER_LIFE_BAR"),
						screen.NameOf("TIME_ATTACK_WT")}},
				{"ANCHOR_TOP", kSide_None,
					{screen.NameOf("LAPS"), screen.NameOf("LAP_FINAL"), screen.NameOf("TIMER_CENTRAL"),
						screen.NameOf("DRIFT_TIMER"), screen.NameOf("ENEMY_HEALTH"),
						screen.NameOf("STAR_MAIN_TEXT_GROUP")}},
				{"ANCHOR_RIGHT", kSide_Right, {screen.NameOf("SCORING_GROUP_MAIN"), kNotices}},
			};

			for (const auto& group : hanging)
			{
				const IosScene::State state = ios.StateOf(screen.NameOf(group.anchor), kIsThere);
				const double anchor[2] = {state.x, state.y};
				for (Id part : group.parts)
				{
					screen.AddPart(part, anchor);
					if (group.side != kSide_None)
					{
						screen.AddRoot(part, group.side);
					}
				}
			}
			const double inPlace[2] = {};
			screen.AddPart(screen.NameOf("WRONG_WAY"), inPlace);
			screen.AddPart(screen.NameOf("CENTRAL_TEXT_STRING_GROUP"), inPlace);
			screen.AddPart(screen.NameOf("RESULT_OVERLAY"), inPlace);
			screen.AddRoot(screen.NameOf("RESULT_OVERLAY"), kSide_WholeScreen);
			screen.AddLoosePart(screen.NameOf("OPPONENT_MARKERS"));
		}
	} // namespace

	void MakeRaceScreen(
		IosScene& ios, PcScene& pc, const Letters& letters, const std::string& out, std::vector<OwnedPicture>& pictures)
	{
		ScreenConverter screen(ios, pc, kRaceScreen, kRaceMovements);
		screen.otherNames = RaceScreenNames(screen);
		screen.convertText = [&](Bytes& data, std::vector<KeyFrame>&)
		{
			const Id wanted = ReadU32(data, 0);
			const auto font = std::find_if(ios.fonts.begin(), ios.fonts.end(),
				[&](const std::pair<Id, Font>& entry) { return entry.first == wanted; });
			if (font == ios.fonts.end())
			{
				Fail("letters are missing in the iOS version");
			}
			WriteU32(data, 0, kFonts + Id(font - ios.fonts.begin()));
		};
		AddRaceScreenParts(screen, ios);

		for (const auto& entry : screen.ownPictures)
		{
			pictures.push_back({entry.second, TwiceAsLarge(ios.PictureOf(entry.first))});
		}
		pictures.push_back({kBoldPage, letters.bold.page});
		pictures.push_back({kDinPage, letters.din.page});

		std::vector<MadeFont> fonts;
		for (const auto& font : ios.fonts)
		{
			const Typeface& typeface = letters.For(font.first);
			const Id page = Letters::IsDin(font.first) ? kDinPage : kBoldPage;
			fonts.push_back({&typeface, page, ScaleLike(ios, font.second, typeface)});
		}
		const Id noticeFont = ReadU32(screen.ObjectOf(screen.NameOf("SCORING_MOVE_TEXT")).data, 0);
		const double noticeLetters = fonts.at(noticeFont - kFonts).scale.across * 768;
		SaveScreen(out, screen, screen.NameOf("POS_GROUP"), fonts, noticeLetters, {});
	}

	void MakeIntroduction(IosScene& ios, PcScene& pc, IosScene& raceScreen, const Letters& letters,
		const std::vector<TextPair>& texts, const std::string& out)
	{
		const Id kBandBehindText = 0x43a98fb7;
		// its texts use the first bold font of the race screen
		const auto font = std::find_if(raceScreen.fonts.begin(), raceScreen.fonts.end(),
			[](const std::pair<Id, Font>& entry) { return !Letters::IsDin(entry.first); });
		if (font == raceScreen.fonts.end())
		{
			Fail("letters are missing in the iOS version");
		}
		const Id fontName = kFonts + Id(font - raceScreen.fonts.begin());
		const Scale fontScale = ScaleLike(raceScreen, font->second, letters.bold);

		ScreenConverter screen(ios, pc, kIntroduction, kIntroMovements);
		screen.convertText = [&](Bytes& data, std::vector<KeyFrame>& frames)
		{
			const Scale own = ScaleLike(ios, FindFont(ios.fonts, ReadU32(data, 0)), letters.bold);
			for (KeyFrame& frame : frames)
			{
				frame.scaleX *= own.across / fontScale.across;
				frame.scaleY *= own.down / fontScale.down;
			}
			WriteU32(data, 0, fontName);
		};
		const double inPlace[2] = {};
		screen.AddPart(screen.NameOf("BUTTONS"), inPlace, true);
		screen.AddPart(screen.NameOf("TRACK_LOGO"), inPlace, true);
		screen.AddPart(screen.NameOf("MIRROR_INTRO_GROUP"), inPlace);
		screen.AddRoot(screen.NameOf("BUTTONS"), kSide_ComesIn);
		screen.AddRoot(screen.NameOf("TRACK_LOGO"), kSide_ComesInLeft);
		screen.AddRoot(screen.NameOf("MIRROR_INTRO_GROUP"), kSide_WholeScreen);
		screen.AddRoot(kBandBehindText, kSide_AsWideAsScreen);
		screen.AddRoot(screen.NameOf("TEXT_BUTTON_1"), kSide_Right);
		if (!screen.ownPictures.empty())
		{
			Fail("the iOS version's introduction is another one");
		}
		SaveScreen(out, screen, screen.NameOf("TRACK_LOGO"), {}, 0, texts);
	}
} // namespace art
