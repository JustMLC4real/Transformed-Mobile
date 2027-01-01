#include "ScreenEdges.h"
#include "SiffScreenFit.h"
#include "SiffLoader.h"
#include "ObjectEntry.h"
#include "ObjectDefManager.h"
#include <math.h>

namespace ScreenEdges
{
	namespace
	{
		// How far an object's left and right end go to the screen's edge, in percents of the way: to the left below 0, to the
		// right above. Not alike: it becomes wider. What is in a group goes along with it, and can go back or on from there.
		struct Side
		{
			unsigned int m_id;
			short m_left;
			short m_right;
		};

		const Side kSides[] =
		{
			{ 0xAA535144, -100, -100 },  // HEADER\MAINGROUP
			{ 0x0477B02C, -100, -100 },  // COMPLETED_STAR\COMPLETED_STAR_GROUP, beside the title
			{ 0xA4F4EB29, -100, -100 },  // BUTTON_BAR\BACK_BUTTON
			{ 0xD4ACEB29, -100, -100 },  // the same of the iOS version's options (MobileOptions.cpp)
			{ 0x8F310098, -100, -100 },  // BUTTON_BAR\CENTRE_DYN
			{ 0x4B57903F, -100, -100 },  // BUTTON_BAR\LEFT_DYN
			{ 0x450EF7CE, -100, -100 },  // BUTTON_BAR\RIGHT_DYN
			{ 0x9ED436F4, -100, -100 },  // BUTTON_BAR\HELP_TEXT
			{ 0x029CCA53, -100, -100 },  // BUTTON_BAR\DIVIDER: its left end
			{ 0x87A1C2F4, -100, 100 },  // its line
			{ 0x7AD5639F, 100, 100 },  // its right end
			{ 0x99CAF466, -100, -100 },  // BUTTON_BAR\WAITING_GROUP
			{ 0x78552553, 0, 200 },  // its bar, up to the other side
			{ 0x36C47138, -100, -100 },  // BUTTON_BAR\COUNTDOWN_TIMER
			{ 0xEF93A953, 0, 200 },  // its bars
			{ 0xCCC774C5, 0, 200 },
			{ 0x14A35FB0, 100, 100 },  // BUTTON_BAR\PARTY_MENU
			{ 0x59A932D4, 100, 100 },  // VOICE
			{ 0x47D57BC1, 100, 100 },  // SAVING_ICON\MAINGROUP
			{ 0x179F655B, -100, -100 },  // VERTICAL_MENU\MENUPOS_GROUP
			{ 0x888CBFC5, -100, -100 },  // VERTICAL_MENU_SMALL\MENUPOS_GROUP
			{ 0x83F9209E, -100, -100 },  // MENUSCENE\OPTION_1_GROUP, the main menu's
			{ 0xE2E981B6, -33, -33 },  // MENUSCENE\OPTION_2_GROUP
			{ 0xD555B0A3, 33, 33 },  // MENUSCENE\OPTION_3_GROUP
			{ 0xB61DDC4D, 100, 100 },  // MENUSCENE\OPTION_4_GROUP
			{ 0x4DDBE96C, -100, 100 },  // the title screen's bar
			{ 0x2D528613, 100, 100 },  // MINI_LEADERBOARD\MAINGROUP
			{ 0x63A2A972, 100, 100 },  // STAR_PANEL\MAINGROUP

			{ 0x663C0E01, -100, -100 },  // ALT_GP_SELECT\GP_SELECT_GROUP
			{ 0x660A9357, 100, 100 },  // ALT_GP_SELECT\TIME_ATTACK_STATS
			{ 0xE65BB56C, -100, -100 },  // ALT_TRACK_SELECT: the tracks
			{ 0x1EC167A2, 100, 100 },  // ALT_TRACK_SELECT\TIME_ATTACK_STATS
			{ 0x5BF47728, -100, -100 },  // GRAND_PRIX_SELECT_NEW\MAINGROUP
			{ 0xD7210103, -100, -100 },  // CHAPTER_SELECT_NEW\MAINGROUP
			{ 0x8A519418, -100, -100 },  // DIFFICULTY_SELECT\MAINGROUP
			{ 0x1BC928E2, 200, 200 },  // the panel at its right
			{ 0xD54BF2CE, -100, -100 },  // CHARACTER_SELECT\GRID_POS
			{ 0x68B0B968, -100, -100 },  // EVENT_SELECT_NEW\MAINGROUP
			{ 0xC43431D7, 200, 200 },  // the logo at its right
			{ 0xC2D17303, -100, -100 },  // MATCHMAKING_PLAYLIST_SELECT: the playlists
			{ 0xABDB67FC, 100, 100 },  // and what is in the chosen one
			{ 0x6A910370, 100, 100 },  // CONTROLLER_OPTIONS\MAINGROUP
			{ 0x5A5CE846, -200, -200 },  // the text in it, below the menu

			{ 0x09B9715F, -100, -100 },  // LOBBYNEW: the event
			{ 0xAA67AA35, 100, 100 },  // LOBBYNEW\PLAYERGROUP
			{ 0x74E93649, 100, 100 },  // LOBBYNEW\BUTTON_GROUP
			{ 0x3E3CBC79, 100, 100 },  // the bar beside the players

			{ 0xCBD8A817, -100, -100 },  // LOADING_FRONTEND: the logo
			{ 0xF240563B, -100, -100 },  // the line, as in BUTTON_BAR\DIVIDER
			{ 0x1B20EFA8, -100, 100 },
			{ 0xF1980736, 100, 100 },
			{ 0x3C79948A, -100, -100 },  // LOADING_FRONTEND\HELP_TIPS_GROUP
			{ 0x36E522A3, -100, -100 },  // WORLD_TOUR_LOADING: the line
			{ 0xB6E48738, -100, 100 },
			{ 0xA4B7B3FF, 100, 100 },
			{ 0x39CC5D2B, -100, -100 },  // WORLD_TOUR_LOADING\HELP_TIPS_GROUP
			{ 0x73AF2A78, -100, -100 },  // the title
			{ 0x88B5C0C1, -100, -100 },  // WORLD_TOUR_LOADING\INFO_GROUP
			{ 0x7FB5A54F, 100, 100 },  // WORLD_TOUR_LOADING\TIME_ATTACK_STATS
			{ 0xBB036E23, 100, 100 },  // LOADING_ANIM_SCENE\LOADING_GROUP
			{ 0xC8D42699, -100, -100 },  // FRUIT_MACHINE\SINGLEPLAYER
			{ 0x29E8318D, -100, -100 },  // FRUIT_MACHINE\WINNER_POPUP
			{ 0xEC1FE359, -100, -100 },  // FRUIT_MACHINE\PLAYER1
			{ 0xB3932422, 100, 100 },  // FRUIT_MACHINE\PLAYER2
			{ 0xA917E12F, -100, -100 },  // FRUIT_MACHINE\PLAYER3
			{ 0xDA11F02C, 100, 100 },  // FRUIT_MACHINE\PLAYER4
			{ 0xC170A139, -100, -100 },  // FRUIT_MACHINE\WINNER_POPUP_P1
			{ 0x1F2BF4DB, 100, 100 },  // FRUIT_MACHINE\WINNER_POPUP_P2
			{ 0xA8C1C2AD, -100, -100 },  // FRUIT_MACHINE\WINNER_POPUP_P3
			{ 0x360914DC, 100, 100 },  // FRUIT_MACHINE\WINNER_POPUP_P4
			{ 0xA6CE64D7, 100, 100 },  // FRUIT_MACHINE_LOADING_ICON\ICON_GROUP
			{ 0x9AB14060, 100, 100 },  // FRUIT_MACHINE_LOADING_ICON\SEARCHING_TEXT

			{ 0xAF146A14, -100, -100 },  // the pause menu: its title
			{ 0x85D50E05, -100, -100 },  // the line below it
			{ 0xC346EF20, -100, -100 },  // its options
			{ 0xC3F73778, 100, 100 },  // the picture at its right
			{ 0x2407F485, -100, 100 },  // the shade up to that
			{ 0xEB4CEAA0, 100, 100 },  // INLINE3_TRACK_INTRO\BUTTONS
			{ 0xF16D441D, -100, -100 },  // INLINE3_TRACK_INTRO\TRACK_LOGO

			{ 0x42B34A6B, -100, 100 },  // finishgp, the four for a whole screen: the bar
			{ 0x65390388, -100, 100 },
			{ 0x13A58F72, -100, 100 },
			{ 0x019B39CD, -100, 100 },
			{ 0xE9F8BA56, -100, -100 },  // the place on it
			{ 0x45FCEE3D, -100, -100 },
			{ 0x31C02692, -100, -100 },
			{ 0x2FBE6B45, -100, -100 },
			{ 0xCB2B945D, 100, 100 },  // the picture at its right end
			{ 0x416168AA, 100, 100 },
			{ 0x295F73B4, 100, 100 },
			{ 0xCB9F9CEF, 100, 100 },
			{ 0xAA424CC8, -100, -100 },  // REWARDS\REWARDS_GROUP
			{ 0x7F7F808D, -100, -100 },  // REWARDS\REWARDS_P1
			{ 0xFCC33CE2, -100, -100 },  // REWARDS\REWARDS_P3
			{ 0x62A19321, -100, -100 },  // REWARDS: the event
			{ 0x10D1EC97, 200, 200 },  // the bars in it, from the screen's right side
			{ 0xEA564DE1, -100, -100 },  // resultsstandard: the event
			{ 0x03069C50, 200, 200 },  // the bars in it
			{ 0xBE296C28, -100, -100 },  // TIME_ATTACK_MINI_LEADERBOARD: the event
			{ 0xAA56DB97, 100, 100 },  // and the times
		};

		// What goes from one place to another on the screen, and at each has another part of the way to go: all between those
		// two places in proportion.
		struct Mover
		{
			unsigned int m_id;
			float m_firstX;  // as in its key frames
			float m_firstPercent;
			float m_secondX;
			float m_secondPercent;
		};

		const Mover kMovers[] =
		{
			{ 0xA53A484B, -0.012f, -100.0f, 0.609f, 100.0f },  // the light around the main menu's chosen option
			{ 0x8443A0C5, 0.0f, 100.0f, -0.568f, -100.0f },  // ALT_GP_SELECT\TRACK_SELECT_GROUP: beside the cups, then in their place
			{ 0xEDFF556B, 0.188f, 0.0f, -0.048f, -100.0f },  // the title screen's logo: from the middle to the left
			{ 0x49EA1E8F, 0.459f, 0.0f, 0.218f, -100.0f },  // the line below it
			{ 0x0D8E6407, 0.217f, 0.0f, 0.051f, -100.0f },  // the glints on it
			{ 0x0A9BBEB6, 0.379f, 0.0f, 0.150f, -100.0f },
			{ 0xDDB9ABE3, 0.379f, 0.0f, 0.180f, -100.0f },
			{ 0xE0986CC2, 0.200f, 0.0f, 0.040f, -100.0f },
			{ 0xB3DF2BD6, 0.538f, 0.0f, 0.906f, 100.0f },  // "PRESS START"
		};

		// Of those: bars that fill, from no width at all. They become wider in proportion, so that empty stays empty.
		const unsigned int kFilling[] = { 0x78552553, 0xEF93A953, 0xCCC774C5 };

		bool IsFilling(unsigned int id)
		{
			for (unsigned int i = 0; i < sizeof(kFilling) / sizeof(kFilling[0]); ++i)
			{
				if (kFilling[i] == id)
				{
					return true;
				}
			}
			return false;
		}

		const unsigned int kGroup = 0x504F5247;  // 'GROP'
		const unsigned int kGouraud = 0x44524F47;  // 'GORD'
		const unsigned int kCallback = 0x43524E47;  // 'GNRC'
		const unsigned int kText = 0x54584554;  // 'TEXT'
		const unsigned int kTexture = 0x52545854;  // 'TXTR'
		const unsigned int kPointerArea = 0x52544E50;  // 'PNTR'

		// (a shorter way is a movement within something, not one onto the screen)
		const float kLeastSlide = 0.3f;
		// (most go by the area's width; a group of them may have parts that reach further, and wait somewhere of their own)
		const float kWholeSlide = 0.9f;
		const float kOff = 0.002f;

		struct Box
		{
			float m_low[2];
			float m_high[2];

			bool IsOff(int axis) const
			{
				return m_high[axis] <= kOff || m_low[axis] >= 1.0f - kOff;
			}

			// how much of it is in the 16:9 area, less what is not
			float Inside() const
			{
				float sum = 0.0f;
				for (int axis = 0; axis < 2; ++axis)
				{
					const float before = m_low[axis] < 0.0f ? -m_low[axis] : 0.0f;
					const float after = m_high[axis] > 1.0f ? m_high[axis] - 1.0f : 0.0f;
					sum += m_high[axis] - m_low[axis] - 2.0f * (before + after);
				}
				return sum;
			}

			void Add(const Box& other)
			{
				for (int axis = 0; axis < 2; ++axis)
				{
					m_low[axis] = other.m_low[axis] < m_low[axis] ? other.m_low[axis] : m_low[axis];
					m_high[axis] = other.m_high[axis] > m_high[axis] ? other.m_high[axis] : m_high[axis];
				}
			}
		};

		// what an object's data says of its place
		struct Shape
		{
			CKeyFrameEntry* m_pFrames;
			float m_origin[2];
			const Siff::Object::GroupObject* m_pGroup;  // or 0
			bool m_isGouraud;
			bool m_isText;
			bool m_inWindow;  // a picture or text of which only what is in a scissor object's rectangle is drawn

			// (a gouraud object's frames are longer)
			Siff::KeyFrame::KeyFrameData& Frame(unsigned int number) const
			{
				return m_isGouraud ? const_cast<Siff::KeyFrame::GouraudKeyFrameData&>(m_pFrames->m_pGouraudFrames[number])
					: m_pFrames->m_pFrames[number];
			}
		};

		template <class Data>
		Shape ShapeOf(const Siff::Object::TableEntry& entry)
		{
			const Data* const data = static_cast<const Data*>(entry.m_pData);
			Shape shape = {};
			shape.m_pFrames = entry.m_pLoadSet->m_keyFrames.GetKeyFrameEntry(data->m_keyFrameHash);
			shape.m_origin[0] = data->m_originX;
			shape.m_origin[1] = data->m_originY;
			return shape;
		}

		bool GetShape(const Siff::Object::TableEntry& entry, Shape& shape)
		{
			switch (entry.m_type)
			{
			case kGroup:
				shape = ShapeOf<Siff::Object::GroupObject>(entry);
				shape.m_pGroup = static_cast<const Siff::Object::GroupObject*>(entry.m_pData);
				break;
			case kGouraud:
				shape = ShapeOf<Siff::Object::GouraudObject>(entry);
				shape.m_isGouraud = true;
				break;
			case kCallback:
				shape = ShapeOf<Siff::Object::CallbackObject>(entry);
				break;
			case kText:
				shape = ShapeOf<Siff::Object::TextObject>(entry);
				shape.m_isText = true;
				shape.m_inWindow = static_cast<const Siff::Object::TextObject*>(entry.m_pData)->m_targetId != 0;
				break;
			case kTexture:
				shape = ShapeOf<Siff::Object::TextureObject>(entry);
				shape.m_inWindow = static_cast<const Siff::Object::TextureObject*>(entry.m_pData)->m_targetId != 0;
				break;
			case kPointerArea:
				shape = ShapeOf<Siff::Object::PointerAreaObject>(entry);
				break;
			default:
				return false;
			}
			return shape.m_pFrames != 0 && shape.m_pFrames->m_count != 0;
		}

		const Siff::Object::TableEntry* Find(const Siff::Object::Header& library, unsigned int id)
		{
			const unsigned int slot = (library.m_pDisplacements[id % library.m_count] ^ id) % library.m_count;
			return library.m_pEntries[slot].m_id == id ? &library.m_pEntries[slot] : 0;
		}

		// the box at a key frame, of one with this box where nothing is moved (turning left out)
		Box At(const Box& own, const Shape& shape, const Siff::KeyFrame::KeyFrameData& frame)
		{
			const float places[2] = { frame.m_x, frame.m_y };
			const float scales[2] = { frame.m_scaleX, frame.m_scaleY };
			Box box;
			for (int axis = 0; axis < 2; ++axis)
			{
				const float origin = shape.m_origin[axis];
				const float one = places[axis] + origin + (own.m_low[axis] - origin) * scales[axis];
				const float other = places[axis] + origin + (own.m_high[axis] - origin) * scales[axis];
				box.m_low[axis] = one < other ? one : other;  // (a mirrored one has a scale below 0)
				box.m_high[axis] = one < other ? other : one;
			}
			return box;
		}

		// The frame where an object is at rest: a group's where it is moved least, for what is in it is where it belongs then;
		// for anything else where most of it is on the screen. The last of those that are as good: some slide in a little too
		// far and come back.
		unsigned int FindRest(const Box& own, const Shape& shape)
		{
			unsigned int rest = 0;
			float best = 0.0f;
			for (unsigned int i = 0; i < shape.m_pFrames->m_count; ++i)
			{
				const Siff::KeyFrame::KeyFrameData& frame = shape.Frame(i);
				const float good = shape.m_pGroup != 0 ? -(fabsf(frame.m_x) + fabsf(frame.m_y)) : At(own, shape, frame).Inside();
				if (i == 0 || good >= best)
				{
					rest = i;
					best = good;
				}
			}
			return rest;
		}

		// the box where nothing is moved: a group's has all that is in it, at rest
		bool GetOwnBox(const Siff::Object::Header& library, const Shape& shape, Box& box)
		{
			if (shape.m_pGroup == 0)
			{
				// (a text's size is not in the file: all have the size of the screen there)
				box.m_low[0] = 0.0f;
				box.m_low[1] = 0.0f;
				box.m_high[0] = shape.m_isText ? 0.0f : shape.m_pFrames->m_width;
				box.m_high[1] = shape.m_isText ? 0.0f : shape.m_pFrames->m_height;
				return true;
			}
			bool any = false;
			for (unsigned int i = 0; i < shape.m_pGroup->m_childCount; ++i)
			{
				const Siff::Object::TableEntry* const entry = Find(library, shape.m_pGroup->m_childIds[i]);
				Shape child;
				Box own;
				if (entry == 0 || !GetShape(*entry, child) || !GetOwnBox(library, child, own))
				{
					continue;
				}
				const Box atRest = At(own, child, child.Frame(FindRest(own, child)));
				if (any)
				{
					box.Add(atRest);
				}
				else
				{
					box = atRest;
				}
				any = true;
			}
			return any;
		}

		// (a group is when all that is in it is, such as a reel of the slot machine)
		bool IsInWindow(const Siff::Object::Header& library, const Shape& shape)
		{
			if (shape.m_pGroup == 0)
			{
				return shape.m_inWindow;
			}
			bool any = false;
			for (unsigned int i = 0; i < shape.m_pGroup->m_childCount; ++i)
			{
				const Siff::Object::TableEntry* const entry = Find(library, shape.m_pGroup->m_childIds[i]);
				Shape child;
				if (entry == 0 || !GetShape(*entry, child))
				{
					continue;
				}
				if (!IsInWindow(library, child))
				{
					return false;
				}
				any = true;
			}
			return any;
		}

		bool HasSlide(const Shape& shape)
		{
			const Siff::KeyFrame::KeyFrameData& first = shape.Frame(0);
			float low[2] = { first.m_x, first.m_y };
			float high[2] = { first.m_x, first.m_y };
			for (unsigned int i = 1; i < shape.m_pFrames->m_count; ++i)
			{
				const float places[2] = { shape.Frame(i).m_x, shape.Frame(i).m_y };
				for (int axis = 0; axis < 2; ++axis)
				{
					low[axis] = places[axis] < low[axis] ? places[axis] : low[axis];
					high[axis] = places[axis] > high[axis] ? places[axis] : high[axis];
				}
			}
			return high[0] - low[0] >= kLeastSlide || high[1] - low[1] >= kLeastSlide;
		}

		// Further out where it is off the 16:9 area, this way from where it is at rest. (The whole width of the screen's two
		// sides: at rest it may be at the other one.)
		float SlideOut(const Box& box, int axis, float way, const SiffScreenFit::Axis& fit)
		{
			const bool isOff = fabsf(way) >= kWholeSlide || (fabsf(way) >= kLeastSlide && box.IsOff(axis));
			const float further = SiffScreenFit::Last(fit) - SiffScreenFit::First(fit) - 1.0f;
			return isOff ? (way < 0.0f ? -further : further) : 0.0f;
		}

		float WayToSide(float percent, const SiffScreenFit::Axis& across)
		{
			return -SiffScreenFit::First(across) * percent / 100.0f;
		}

		template <class Row, unsigned int kCount>
		const Row* FindRow(const Row (&table)[kCount], unsigned int id)
		{
			for (unsigned int i = 0; i < kCount; ++i)
			{
				if (table[i].m_id == id)
				{
					return &table[i];
				}
			}
			return 0;
		}

		void MoveToSide(Siff::KeyFrame::KeyFrameData& frame, const Shape& shape, const Side& side, const SiffScreenFit::Axis& across)
		{
			const float left = WayToSide(side.m_left, across);
			const float right = WayToSide(side.m_right, across);
			float wider = right != left ? (right - left) / shape.m_pFrames->m_width : 0.0f;
			if (IsFilling(side.m_id))
			{
				wider *= frame.m_scaleX;
			}
			frame.m_scaleX += wider;
			frame.m_x += left + shape.m_origin[0] * wider;
		}

		void Move(const Shape& shape, const Mover& mover, const SiffScreenFit::Axis& across)
		{
			const float perX = (mover.m_secondPercent - mover.m_firstPercent) / (mover.m_secondX - mover.m_firstX);
			for (unsigned int i = 0; i < shape.m_pFrames->m_count; ++i)
			{
				float& x = shape.Frame(i).m_x;
				x += WayToSide(mover.m_firstPercent + (x - mover.m_firstX) * perX, across);
			}
			shape.m_pFrames->m_restFrame = 1;
		}

		void Change(const Siff::Object::Header& library, const Siff::Object::TableEntry& entry, const SiffScreenFit::Fit& fit)
		{
			const Side* const side = FindRow(kSides, entry.m_id);
			const Mover* const mover = FindRow(kMovers, entry.m_id);
			Shape shape;
			Box own;
			// (a file that stayed in memory has its key frames changed already)
			if (!GetShape(entry, shape) || shape.m_pFrames->m_restFrame != 0)
			{
				return;
			}
			if (mover != 0)
			{
				Move(shape, *mover, fit.m_x);
				return;
			}
			// (what slides in a window waits behind its edge, not beside the screen: the racer after the finish, the XP earned, the slot machine's reels)
			if ((side == 0 && (!HasSlide(shape) || IsInWindow(library, shape))) || !GetOwnBox(library, shape, own))
			{
				return;
			}
			const unsigned int kMostFrames = 254;
			const unsigned int number = FindRest(own, shape);
			const Siff::KeyFrame::KeyFrameData rest = shape.Frame(number);
			const Box atRest = At(own, shape, rest);
			if (number > kMostFrames || (side == 0 && (atRest.IsOff(0) || atRest.IsOff(1))))
			{
				return;
			}
			bool changed = side != 0;
			for (unsigned int i = 0; i < shape.m_pFrames->m_count; ++i)
			{
				Siff::KeyFrame::KeyFrameData& frame = shape.Frame(i);
				const Box box = At(own, shape, frame);
				const float outX = SlideOut(box, 0, frame.m_x - rest.m_x, fit.m_x);
				const float outY = SlideOut(box, 1, frame.m_y - rest.m_y, fit.m_y);
				changed = changed || outX != 0.0f || outY != 0.0f;
				frame.m_x += outX;
				frame.m_y += outY;
				if (side != 0)
				{
					MoveToSide(frame, shape, *side, fit.m_x);
				}
			}
			if (changed)
			{
				shape.m_pFrames->m_restFrame = static_cast<unsigned char>(number + 1);
			}
		}
	}

	void ObjectsLoaded(const Siff::Object::Header* library, SiffLoadSet* loadSet, float scale)
	{
		SiffScreenFit::Fit fit = SiffScreenFit::Current();
		if (fit.None())
		{
			return;
		}
		// (what is beside the area is as wide on the screen, but more of the scenes' own units)
		fit.m_x.m_share = 1.0f / (1.0f + (1.0f / fit.m_x.m_share - 1.0f) / scale);
		for (unsigned int i = 0; i < library->m_count; ++i)
		{
			if (library->m_pEntries[i].m_pLoadSet == loadSet)
			{
				Change(*library, library->m_pEntries[i], fit);
			}
		}
	}

	Offset FromRest(const CObjectEntry* object)
	{
		Offset offset = { 0.0f, 0.0f };
		for (; object != 0; object = object->m_pParentObject)
		{
			const CKeyFrameEntry* const frames = object->m_pKeyFrames;
			if (frames != 0 && frames->m_restFrame != 0)
			{
				const unsigned int number = frames->m_restFrame - 1u;
				const bool isGouraud = object->m_pTableEntry->m_type == kGouraud;
				const Siff::KeyFrame::KeyFrameData& rest = isGouraud ? frames->m_pGouraudFrames[number] : frames->m_pFrames[number];
				offset.m_x += object->m_state.m_x - rest.m_x;
				if (object->m_side != 0)
				{
					offset.m_x += WayToSide(kSides[object->m_side - 1].m_left, SiffScreenFit::Current().m_x);
				}
				offset.m_y += object->m_state.m_y - rest.m_y;
			}
			if (object->m_pParentObject != 0)
			{
				const float* const parent = object->m_pParentObject->m_transform.m_matrix;
				const float x = offset.m_x * parent[0] + offset.m_y * parent[1];
				offset.m_y = offset.m_x * parent[3] + offset.m_y * parent[4];
				offset.m_x = x;
			}
		}
		return offset;
	}

	void SetSide(CObjectEntry* object, unsigned int id)
	{
		const Side* const side = FindRow(kSides, id);
		object->m_side = side != 0 ? static_cast<unsigned char>(side - kSides + 1) : 0;
		// (these have no one place at rest to go by, or are not as wide there; on a screen that is not wider they are like the rest)
		const bool changes = FindRow(kMovers, id) != 0 || (side != 0 && side->m_left != side->m_right);
		const bool isWider = SiffScreenFit::Current().m_x.m_share != 1.0f;
		object->m_besideArea = object->m_besideArea || (isWider && changes);
	}
}
