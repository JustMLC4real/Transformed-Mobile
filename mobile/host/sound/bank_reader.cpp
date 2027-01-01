#include "bank_reader.h"
#include "node_reader.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sound
{
	// A bank is a row of parts, each with a name of four letters and its size.
	void BankReader::Read()
	{
		const size_t kHead = 8;
		const uint8_t *index = nullptr, *mediaData = nullptr;
		size_t indexSize = 0, mediaSize = 0;
		for (size_t offset = 0; offset + kHead <= m_bank.size;)
		{
			const char* const name = reinterpret_cast<const char*>(m_bank.data + offset);
			uint32_t size;
			memcpy(&size, m_bank.data + offset + 4, 4);
			if (size > m_bank.size - offset - kHead)
			{
				break;
			}
			const uint8_t* const part = m_bank.data + offset + kHead;
			ByteReader in(part, size);
			if (!memcmp(name, "DIDX", 4))
			{
				index = part;
				indexSize = size;
			}
			else if (!memcmp(name, "DATA", 4))
			{
				mediaData = part;
				mediaSize = size;
			}
			else if (!memcmp(name, "HIRC", 4))
			{
				ReadObjects(in);
			}
			else if (!memcmp(name, "STMG", 4))
			{
				ReadGlobalSettings(in);
			}
			else if (!memcmp(name, "ENVS", 4))
			{
				ReadBlockedCurves(in);
			}
			offset += kHead + size_t(size);
		}
		AddMedia(index, indexSize, mediaData, mediaSize);
	}

	void BankReader::ReadObjects(ByteReader& in)
	{
		const size_t kMostNamed = 20;
		in.Repeat(in.U32(),
			[&]
			{
				const ObjectType type = ObjectType(in.U8());
				const uint32_t size = in.U32();
				const uint8_t* const data = in.Next();
				in.Skip(size);
				if (in.IsBad())
				{
					return;
				}
				ByteReader object(data, size);
				ReadObject(type, object);
				if (object.IsBad() || object.Left())
				{
					++m_library.misreadObjects;
					if (m_library.firstMisread.size() < kMostNamed)
					{
						m_library.firstMisread.push_back(ByteReader(data, size).U32());
					}
				}
			});
	}

	// Only one bank has this ("Init").
	void BankReader::ReadGlobalSettings(ByteReader& in)
	{
		m_library.threshold = in.Float();
		in.U16(); // at most so many sounds at the same time
		in.Repeat(in.U32(),
			[&]
			{
				StateChange& change = m_library.stateChanges[in.U32()];
				change.standard = in.I32();
				in.Repeat(in.U32(),
					[&]
					{
						const Id from = in.U32(), to = in.U32();
						change.betweenTwo[{from, to}] = in.I32();
					});
			});
		// The switches that follow from an RTPC: the game has none that matter, so these aren't kept.
		in.Repeat(in.U32(),
			[&]
			{
				in.Skip(8); // the switch group and the RTPC
				Curve curve;
				in.ReadPoints(curve, in.U32());
			});
		in.Repeat(in.U32(),
			[&]
			{
				const Id rtpc = in.U32();
				m_library.rtpcDefaults[rtpc] = in.Float();
			});
	}

	void BankReader::ReadBlockedCurves(ByteReader& in)
	{
		for (BlockedCurves* curves : {&m_library.obstruction, &m_library.occlusion})
		{
			for (Curve* curve : {&curves->volume, &curves->lowPass})
			{
				const bool isUsed = in.Bool();
				ReadCurve(in, *curve);
				if (!isUsed)
				{
					curve->points.clear();
				}
			}
		}
	}

	void BankReader::AddMedia(const uint8_t* index, size_t indexSize, const uint8_t* data, size_t dataSize)
	{
		ByteReader in(index, indexSize);
		for (size_t i = 0; i < indexSize / 12; ++i)
		{
			const Id id = in.U32();
			const uint32_t offset = in.U32(), size = in.U32();
			if (data && size_t(offset) + size <= dataSize)
			{
				m_library.bankMedia.insert({id, {&m_bank, m_bank.language, size, data + offset, nullptr, 0}});
			}
		}
	}

	void BankReader::ReadObject(ObjectType type, ByteReader& in)
	{
		const Id id = in.U32();
		switch (type)
		{
		case ObjectType::kState:
			m_library.stateProperties[id] = ReadProperties(in);
			break;
		case ObjectType::kAction:
			ReadAction(id, in);
			break;
		case ObjectType::kEvent:
			ReadEvent(id, in);
			break;
		case ObjectType::kAttenuation:
			ReadAttenuation(id, in);
			break;
		case ObjectType::kDialogueEvent:
			ReadDialogueEvent(id, in);
			break;
		case ObjectType::kSharedEffect:
			ReadEffect(id, in);
			break;
		case ObjectType::kOwnEffect:
			ReadOwnEffect(id, in);
			break;
		case ObjectType::kMotionBus:
			in.SkipRest();
			break;
		case ObjectType::kBus:
		case ObjectType::kAuxiliaryBus:
			ReadBus(id, in);
			break;
		default:
			if (std::unique_ptr<Node> node = ReadNode(type, id, in))
			{
				AddNode(std::move(node));
			}
			else
			{
				in.SetBad();
			}
		}
	}

	void BankReader::ReadAction(Id id, ByteReader& in)
	{
		Action action;
		action.scope = in.U8();
		action.type = ActionType(in.U8());
		action.target = in.U32();
		action.isTargetBus = in.Bool();
		action.properties = ReadProperties(in);
		ReadRanges(in, action.properties);
		switch (action.type)
		{
		case ActionType::kPlay:
			in.Skip(1 + 4); // the shape of the fade, the bank
			break;
		case ActionType::kPause:
		case ActionType::kResume:
			in.Skip(1); // whether actions that wait are paused as well
			[[fallthrough]];
		case ActionType::kStop:
		case ActionType::kMute:
		case ActionType::kUnmute:
			in.Skip(1); // the shape of the fade
			in.Repeat(in.Count(),
				[&]
				{
					action.exceptions.push_back(in.U32());
					in.Skip(1); // whether it is a bus
				});
			break;
		default:
			in.SetBad();
		}
		m_library.actions.try_emplace(id, std::move(action)); // (a mod's package came before the game's)
	}

	void BankReader::ReadEvent(Id id, ByteReader& in)
	{
		const std::vector<Id> actions = ReadIds(in);
		Event& event = m_library.events[id];
		if (event.actions.empty())
		{
			event.actions = actions;
		}
		event.banks.push_back(&m_bank);
	}

	void BankReader::ReadAttenuation(Id id, ByteReader& in)
	{
		Attenuation attenuation;
		if (in.Bool())
		{
			in.Skip(16); // the cone in front of the sound in which it is loudest
		}
		for (int8_t& number : attenuation.curveFor)
		{
			number = in.Take<int8_t>();
		}
		attenuation.curves.resize(in.U8());
		for (Curve& curve : attenuation.curves)
		{
			ReadCurve(in, curve);
		}
		ReadRtpcUses(in); // (of the cone)
		m_library.attenuations[id] = std::move(attenuation);
	}

	void BankReader::ReadDialogueEvent(Id id, ByteReader& in)
	{
		const size_t kBranchBytes = 12;
		DialogueEvent dialogue;
		dialogue.arguments = ReadIds(in);
		const uint32_t treeBytes = in.U32();
		in.Skip(2); // how likely it is that anything is said, and how a branch is chosen: here always the best
		in.Repeat(treeBytes / kBranchBytes,
			[&]
			{
				DialogueEvent::Branch branch;
				branch.value = in.U32();
				branch.node = in.U32(); // or, in the same place:
				branch.firstChild = uint16_t(branch.node);
				branch.children = uint16_t(branch.node >> 16);
				in.Skip(4); // how likely it is
				dialogue.tree.push_back(branch);
			});
		m_library.dialogues[id] = std::move(dialogue);
	}

	void BankReader::ReadEffect(Id id, ByteReader& in)
	{
		Effect effect;
		effect.plugin = in.U32();
		const uint32_t size = in.U32();
		if (size <= in.Left())
		{
			effect.settings.assign(in.Next(), in.Next() + size);
		}
		m_library.effects[id] = std::move(effect);
		in.SkipRest();
	}

	void BankReader::ReadOwnEffect(Id id, ByteReader& in)
	{
		const unsigned kByEnvelope = 2;
		if (in.U32() == Shake::kPlugin)
		{
			Shake shake;
			in.Skip(4); // its size
			shake.period = in.Float();
			shake.period *= in.Float();
			in.Skip(4); // how long it lasts, for a third way that the game doesn't use
			shake.attack = in.Float();
			shake.decay = in.Float();
			shake.sustain = in.Float();
			shake.release = in.Float();
			shake.sustainLevel = powf(10, in.Float() / 20);
			shake.isByEnvelope = in.U16() == kByEnvelope;
			in.Repeat(in.U16(),
				[&, motor = 0]() mutable
				{
					Curve curve;
					in.ReadPoints(curve, in.U16());
					if (motor < 2)
					{
						shake.motors[motor++] = std::move(curve);
					}
				});
			m_library.shakes[id] = std::move(shake);
		}
		in.SkipRest();
	}

	void BankReader::ReadBus(Id id, ByteReader& in)
	{
		if (m_library.buses.count(id))
		{
			in.SkipRest();
			return;
		}
		auto bus = std::make_unique<Bus>();
		bus->id = id;
		bus->parentId = in.U32();
		bus->properties = ReadProperties(in);
		bus->limit.isNewestStopped = in.Bool();
		in.Skip(1); // whether what is over the limit plays on unheard
		bus->limit.most = in.U16();
		bus->hasOwnLimit = in.Bool();
		in.Skip(4); // the speakers
		bus->duckRecovery = in.I32();
		in.Skip(4); // how soft it can become at most by other buses
		in.Repeat(in.Count(),
			[&]
			{
				Bus::Duck duck;
				duck.bus = in.U32();
				duck.volume = in.Float();
				duck.fadeOut = in.I32();
				duck.fadeIn = in.I32();
				in.Skip(2); // the shape of the fade, and which volume it changes
				bus->ducks.push_back(duck);
			});
		if (const unsigned effects = in.U8())
		{
			in.Skip(1); // which of them are passed over
			in.Repeat(effects,
				[&]
				{
					in.Skip(1); // its place
					bus->effects.push_back(in.U32());
					in.Skip(2); // whether it is shared, whether it was worked out beforehand
				});
		}
		bus->rtpcs = ReadRtpcUses(in);
		bus->states = ReadStateUses(in);
		in.Skip(4); // the motion bus
		m_library.buses[id] = std::move(bus);
	}

	// Several banks can have the same node, each with only those children that its own sounds need.
	void BankReader::AddNode(std::unique_ptr<Node> node)
	{
		std::unique_ptr<Node>& known = m_library.nodes[node->id];
		if (!known)
		{
			known = std::move(node);
			return;
		}
		if (known->type != node->type)
		{
			return;
		}
		const auto addMissing = [](std::vector<Id>& to, const std::vector<Id>& from)
		{
			for (Id id : from)
			{
				if (std::find(to.begin(), to.end(), id) == to.end())
				{
					to.push_back(id);
				}
			}
		};
		addMissing(known->children, node->children);
		for (const auto& entry : node->choice.children)
		{
			addMissing(known->choice.children[entry.first], entry.second);
		}
		for (size_t i = 0; i < std::min(known->layers.size(), node->layers.size()); ++i)
		{
			known->layers[i].children.insert(node->layers[i].children.begin(), node->layers[i].children.end());
		}
		if (node->random.children.size() > known->random.children.size())
		{
			known->random.children = std::move(node->random.children);
		}
	}
} // namespace sound
