#include "node_reader.h"
#include <algorithm>

namespace sound
{
	namespace
	{
		std::vector<uint8_t> ReadPropertyNumbers(ByteReader& in)
		{
			std::vector<uint8_t> numbers(in.U8());
			for (uint8_t& number : numbers)
			{
				number = in.U8();
			}
			return numbers;
		}

		Number ReadNumber(ByteReader& in)
		{
			return {in.U32()};
		}

		Source ReadSource(ByteReader& in)
		{
			const uint32_t kStreamed = 1;
			Source source;
			source.plugin = in.U32();
			source.streaming = in.U32();
			source.id = in.U32();
			in.Skip(4); // the bank or package that it is in
			if (source.streaming != kStreamed)
			{
				in.Skip(8); // where in the bank, and its size
			}
			in.Skip(1); // whether it depends on the language
			const uint32_t kind = source.plugin & 15;
			const bool isMadeByPlugin = kind == 2 || kind == 5; // a sound, or a shake
			if (isMadeByPlugin)
			{
				in.Skip(in.U32()); // its settings
			}
			return source;
		}

		void ReadPlace(ByteReader& in, Node& node)
		{
			const uint32_t kOnPath = 2, kAtObject = 3;
			node.hasOwnPlace = in.Bool();
			if (!node.hasOwnPlace)
			{
				return;
			}
			node.is3d = in.Bool();
			if (!node.is3d)
			{
				in.Skip(1); // whether it is panned
				return;
			}
			const uint32_t kind = in.U32();
			node.isAtObject = kind == kAtObject;
			node.attenuation = in.U32();
			in.Skip(1); // whether it comes from a side
			if (kind == kOnPath)
			{
				in.Skip(10);                    // how it goes along the path
				in.Skip(size_t(in.U32()) * 16); // the points
				in.Skip(size_t(in.U32()) * 16); // the paths
			}
			else if (kind == kAtObject)
			{
				in.Skip(1); // whether it follows the object
			}
		}

		// What every node has.
		void ReadCommon(ByteReader& in, Node& node)
		{
			in.Skip(1); // whether it has its own effects
			if (const unsigned effects = in.U8())
			{
				in.Skip(1 + effects * 7);
			}
			node.busId = in.U32();
			node.parentId = in.U32();
			node.hasOwnPriority = in.Bool();
			in.Skip(1); // whether the priority gets lower with the distance
			node.properties = ReadProperties(in);
			ReadRanges(in, node.properties);
			ReadPlace(in, node);
			node.hasOwnSends = in.Bool();
			node.usesSends = in.Bool();
			in.Skip(1); // whether it has sends of its own, besides those of the game
			if (in.Bool())
			{
				in.Skip(16); // the buses of those
			}
			node.comeBack = ComeBack(in.U8());
			node.limit.isNewestStopped = in.Bool();
			in.Skip(1); // whether what is over the limit plays on unheard
			node.limit.most = in.U16();
			node.isLimitForAll = in.Bool();
			node.belowThreshold = BelowThreshold(in.U8());
			node.hasOwnLimit = in.Bool();
			node.hasOwnThreshold = in.Bool();
			node.states = ReadStateUses(in);
			node.rtpcs = ReadRtpcUses(in);
			in.Skip(4); // the motion bus
		}

		void ReadRandomContainer(ByteReader& in, Node& node)
		{
			RandomChoice& random = node.random;
			random.timesToPlay = in.U16();
			in.Skip(3 * 4); // the time between two, and what is random in that
			random.recentAvoided = in.U16();
			in.Skip(1); // how one goes over to the next
			random.isShuffled = in.Bool();
			random.isInTurn = in.Bool();
			in.Skip(1); // whether the weights are used
			in.Skip(2); // whether each play begins with the first again; whether it goes back after the last
			random.isContinuous = in.Bool();
			in.Skip(1); // whether what was played counts for all game objects together
			node.children = ReadIds(in);
			in.Repeat(in.U16(),
				[&]
				{
					const Id child = in.U32();
					random.children.push_back({child, in.U32()});
				});
		}

		void ReadSwitchContainer(ByteReader& in, Node& node)
		{
			SwitchChoice& choice = node.choice;
			choice.isByState = in.U32() == 1;
			choice.group = in.U32();
			choice.standard = in.U32();
			choice.isFollowed = in.Bool();
			node.children = ReadIds(in);
			in.Repeat(in.Count(),
				[&]
				{
					std::vector<Id>& children = choice.children[in.U32()]; // (a value can be there without any)
					const std::vector<Id> added = ReadIds(in);
					children.insert(children.end(), added.begin(), added.end());
				});
			in.Repeat(in.Count(),
				[&]
				{
					const Id child = in.U32();
					in.Skip(2 + 4); // whether it plays only once, or on after a change; which event stops it
					const int fadeOut = in.I32(), fadeIn = in.I32();
					choice.fades[child] = {fadeOut, fadeIn};
				});
		}

		void ReadBlendContainer(ByteReader& in, Node& node)
		{
			node.children = ReadIds(in);
			in.Repeat(in.Count(),
				[&]
				{
					BlendLayer layer;
					in.Skip(4); // its id
					layer.rtpcs = ReadRtpcUses(in);
					layer.rtpc = in.U32();
					in.Repeat(in.Count(),
						[&]
						{
							const Id child = in.U32();
							in.ReadPoints(layer.children[child], in.Count());
						});
					node.layers.push_back(std::move(layer));
				});
		}

		// What music has in common, but for tracks.
		void ReadMusic(ByteReader& in, Node& node)
		{
			ReadCommon(in, node);
			node.children = ReadIds(in);
			MusicTiming& timing = node.timing;
			timing.grid = in.Double();
			timing.gridOffset = in.Double();
			timing.beatsPerMinute = in.Float();
			timing.beatsPerBar = std::max<unsigned>(1, in.U8());
			timing.beatValue = std::max<unsigned>(1, in.U8());
			if (timing.beatsPerMinute <= 1)
			{
				timing.beatsPerMinute = 120;
			}
			timing.isOwn = in.Bool();
			in.Skip(size_t(in.U32()) * 24); // short pieces over the music ("stingers"), which the game doesn't use
		}

		void ReadSegment(ByteReader& in, Node& node)
		{
			ReadMusic(in, node);
			const double duration = in.Double();
			std::vector<double> markers; // the first is the entry, the last the exit
			in.Repeat(in.Count(),
				[&]
				{
					in.Skip(4); // its id
					markers.push_back(in.Double());
					in.Skip(in.U32()); // its name
				});
			node.entry = markers.empty() ? 0 : markers.front();
			node.exit = markers.empty() ? duration : markers.back();
		}

		void ReadTrack(ByteReader& in, Node& node)
		{
			in.Repeat(in.Count(), [&] { node.sources.push_back(ReadSource(in)); });
			const size_t clips = in.Count();
			in.Repeat(clips,
				[&]
				{
					Clip clip;
					in.Skip(4); // in which of the track's variants
					clip.source = in.U32();
					clip.start = in.Double();
					clip.trimBegin = in.Double();
					clip.trimEnd = in.Double();
					clip.length = in.Double();
					node.clips.push_back(clip);
				});
			if (clips)
			{
				in.Skip(4); // the number of variants
			}
			in.Repeat(in.Count(),
				[&]
				{
					in.Skip(8); // of a volume that changes within a clip: which clip, and what changes
					Curve curve;
					in.ReadPoints(curve, in.Count());
				});
			ReadCommon(in, node);
			in.Skip(8); // what kind of track, and how far to read ahead
		}

		TransitionRule ReadRule(ByteReader& in)
		{
			TransitionRule rule;
			rule.from = in.I32();
			rule.to = in.I32();

			rule.fadeOut = in.I32();
			in.Skip(4 + 4); // the shape and the start of the fade
			rule.sync = MusicSync(in.U32());
			in.Skip(4 + 1); // the marker, for a change at one; whether what comes after the exit is played

			rule.fadeIn = in.I32();
			in.Skip(4 + 4 + 4); // the shape and the start of the fade, a marker
			rule.jumpTo = in.U32();
			rule.entry = in.U16();
			in.Skip(1 + 2); // whether what comes before the entry is played; whether there is something in between

			rule.between = in.U32();
			rule.betweenFadeIn = in.I32();
			in.Skip(4 + 4 + 4 + 4 + 4); // the rest of that fade, and the one out of it
			in.Skip(1 + 1);             // whether what comes before its entry and after its exit is played
			return rule;
		}

		void ReadRules(ByteReader& in, Node& node)
		{
			in.Repeat(in.U32(), [&] { node.rules.push_back(ReadRule(in)); });
		}

		void ReadMusicSwitch(ByteReader& in, Node& node)
		{
			ReadMusic(in, node);
			ReadRules(in, node);
			SwitchChoice& choice = node.choice;
			choice.isByState = in.U32() == 1;
			choice.group = in.U32();
			choice.standard = in.U32();
			choice.isFollowed = in.Bool();
			in.Repeat(in.Count(),
				[&]
				{
					const Id value = in.U32();
					choice.children[value].push_back(in.U32());
				});
		}

		void ReadMusicPlaylist(ByteReader& in, Node& node)
		{
			ReadMusic(in, node);
			ReadRules(in, node);
			in.Repeat(in.Count(),
				[&]
				{
					PlaylistItem item;
					item.segment = in.U32();
					item.id = in.U32();
					item.children = in.U32();
					in.Skip(4); // whether its children come in turn or at random: here always in turn
					item.timesToPlay = in.U16();
					in.Skip(4 + 2 + 1 + 1); // for a random one: the weight, and how it is chosen
					node.items.push_back(item);
				});
		}
	} // namespace

	std::vector<Id> ReadIds(ByteReader& in)
	{
		std::vector<Id> ids(in.Count());
		for (Id& id : ids)
		{
			id = in.U32();
		}
		return ids;
	}

	Properties ReadProperties(ByteReader& in)
	{
		Properties properties;
		for (uint8_t property : ReadPropertyNumbers(in))
		{
			properties.Set(property, ReadNumber(in));
		}
		return properties;
	}

	void ReadRanges(ByteReader& in, Properties& to)
	{
		for (uint8_t property : ReadPropertyNumbers(in))
		{
			const Number low = ReadNumber(in), high = ReadNumber(in);
			to.ranges.push_back({property, low, high});
		}
	}

	void ReadCurve(ByteReader& in, Curve& curve)
	{
		const uint8_t kDecibels = 2;
		curve.isVolume = in.U8() == kDecibels;
		in.ReadPoints(curve, in.U16());
	}

	std::vector<RtpcUse> ReadRtpcUses(ByteReader& in)
	{
		std::vector<RtpcUse> uses;
		in.Repeat(in.U16(),
			[&]
			{
				RtpcUse use;
				use.rtpc = in.U32();
				use.target = in.U32();
				in.Skip(4); // the curve's id
				ReadCurve(in, use.curve);
				uses.push_back(std::move(use));
			});
		return uses;
	}

	std::vector<StateUse> ReadStateUses(ByteReader& in)
	{
		std::vector<StateUse> uses;
		in.Repeat(in.U32(),
			[&]
			{
				StateUse use;
				use.group = in.U32();
				in.Skip(1); // for music: at which moment it changes
				in.Repeat(in.U16(),
					[&]
					{
						const Id state = in.U32();
						use.settings.push_back({state, in.U32()});
					});
				uses.push_back(std::move(use));
			});
		return uses;
	}

	std::unique_ptr<Node> ReadNode(ObjectType type, Id id, ByteReader& in)
	{
		auto node = std::make_unique<Node>();
		node->type = type;
		node->id = id;
		switch (type)
		{
		case ObjectType::kSound:
			node->source = ReadSource(in);
			ReadCommon(in, *node);
			break;
		case ObjectType::kMotionObject:
			in.Repeat(in.U32(),
				[&]
				{
					in.Skip(4 + 4); // the kind of controller; how loud, by which this game doesn't differ
					node->source = ReadSource(in);
				});
			ReadCommon(in, *node);
			break;
		case ObjectType::kRandomContainer:
			ReadCommon(in, *node);
			ReadRandomContainer(in, *node);
			break;
		case ObjectType::kSwitchContainer:
			ReadCommon(in, *node);
			ReadSwitchContainer(in, *node);
			break;
		case ObjectType::kActorMixer:
			ReadCommon(in, *node);
			node->children = ReadIds(in);
			break;
		case ObjectType::kBlendContainer:
			ReadCommon(in, *node);
			ReadBlendContainer(in, *node);
			break;
		case ObjectType::kMusicSegment:
			ReadSegment(in, *node);
			break;
		case ObjectType::kMusicTrack:
			ReadTrack(in, *node);
			break;
		case ObjectType::kMusicSwitch:
			ReadMusicSwitch(in, *node);
			break;
		case ObjectType::kMusicPlaylist:
			ReadMusicPlaylist(in, *node);
			break;
		default:
			return nullptr;
		}
		return node;
	}
} // namespace sound
