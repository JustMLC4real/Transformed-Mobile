// Reads the nodes of a sound bank, and the parts that other objects have as well.
#pragma once
#include "byte_reader.h"
#include "objects.h"
#include <memory>
#include <vector>

namespace sound
{
	std::vector<Id> ReadIds(ByteReader& in);
	Properties ReadProperties(ByteReader& in);
	void ReadRanges(ByteReader& in, Properties& to); // of nodes and actions; these come after their properties
	void ReadCurve(ByteReader& in, Curve& curve);
	std::vector<RtpcUse> ReadRtpcUses(ByteReader& in);
	std::vector<StateUse> ReadStateUses(ByteReader& in);

	// Null when objects of this type aren't nodes.
	std::unique_ptr<Node> ReadNode(ObjectType type, Id id, ByteReader& in);
} // namespace sound
