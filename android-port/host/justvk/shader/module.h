// A SPIR-V module while it is being written: its types, constants and variables, each made once.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <map>
#include <unordered_set>
#include <vector>
#include <spirv/unified1/spirv.hpp>

namespace shader
{
	typedef uint32_t Id;
	typedef std::vector<uint32_t> Code;

	// Adds one instruction: its length and kind, and the words after it.
	void Append(Code& code, spv::Op op, std::initializer_list<uint32_t> words);
	void Append(Code& code, spv::Op op, const std::vector<uint32_t>& words);

	class Module
	{
	public:
		Module();

		Id NewId() { return m_nextId++; }

		// ---- types

		Id Void() { return Once(spv::OpTypeVoid, {}); }

		Id Bool() { return Once(spv::OpTypeBool, {}); }

		Id Int() { return Once(spv::OpTypeInt, {32, 1}); }

		// size: 1 for a number, 2 to 4 for a vector.
		Id Float(int size);
		Id Bools(int size);
		Id Ints(int size);

		Id Pointer(spv::StorageClass storage, Id type) { return Once(spv::OpTypePointer, {uint32_t(storage), type}); }

		Id SampledImage(spv::Dim dimension, bool isCompared);

		Id ImageOf(Id sampledImage) const { return m_images.at(sampledImage); }

		// A block with one array of four floats in it.
		Id ArrayBlock(int count);
		// A block with this many floats.
		Id FloatsBlock(int count);

		// ---- constants

		Id Constant(float value);
		Id Constant(int32_t value);
		Id Constant(float value, int size);         // the same in each part
		Id Composite(const std::vector<Id>& parts); // of constants

		bool IsConstant(Id id) const { return m_constants.count(id); }

		// A part of a constant vector; 0 when it isn't one.
		Id PartOf(Id vector, int part) const
		{
			const auto found = m_composites.find(vector);
			return found == m_composites.end() ? 0 : found->second[part];
		}

		// ---- the rest

		Id Variable(spv::StorageClass storage, Id type);
		void Decorate(Id id, spv::Decoration decoration, std::initializer_list<uint32_t> values = {});
		void Need(spv::Capability capability);
		void NeedExtension(const char* name);

		Id Library() const { return m_library; } // GLSL.std.450

		// The whole module. body: of its one function, from the first label on.
		Code Finish(spv::ExecutionModel model, const std::vector<Id>& interface, bool writesDepth, const Code& body);

	private:
		// A type or constant that hasn't been made before; with its result as the first word, or as the second after
		// its type.
		Id Once(spv::Op op, const std::vector<uint32_t>& words, Id type = 0);

		uint32_t m_nextId = 1;
		Id m_library;
		std::map<std::vector<uint32_t>, Id> m_made;
		std::map<Id, Id> m_images; // the type of a sampled image, and that of the image alone
		std::unordered_set<Id> m_constants;
		std::map<Id, std::vector<Id>> m_composites; // the constant vectors, and what is in them
		std::unordered_set<uint32_t> m_capabilities;
		Code m_needs, m_extensions, m_marks, m_globals;
	};
} // namespace shader
