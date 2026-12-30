#include "module.h"
#include <cstring>

namespace shader
{
	namespace
	{
		constexpr uint32_t kVersion = 0x00010300; // 1.3, of Vulkan 1.1

		// A text as SPIR-V has it: four letters a word, with at least one zero at the end.
		std::vector<uint32_t> WordsOf(const char* text)
		{
			std::vector<uint32_t> words(strlen(text) / 4 + 1);
			memcpy(words.data(), text, strlen(text));
			return words;
		}
	} // namespace

	void Append(Code& code, spv::Op op, const std::vector<uint32_t>& words)
	{
		code.push_back(uint32_t(words.size() + 1) << spv::WordCountShift | op);
		code.insert(code.end(), words.begin(), words.end());
	}

	void Append(Code& code, spv::Op op, std::initializer_list<uint32_t> words)
	{
		code.push_back(uint32_t(words.size() + 1) << spv::WordCountShift | op);
		code.insert(code.end(), words.begin(), words.end());
	}

	Module::Module() : m_library(NewId())
	{
		Need(spv::CapabilityShader);
	}

	Id Module::Once(spv::Op op, const std::vector<uint32_t>& words, Id type)
	{
		std::vector<uint32_t> key = {uint32_t(op), type};
		key.insert(key.end(), words.begin(), words.end());
		Id& id = m_made[key];
		if (!id)
		{
			id = NewId();
			std::vector<uint32_t> all;
			if (type)
			{
				all.push_back(type);
			}
			all.push_back(id);
			all.insert(all.end(), words.begin(), words.end());
			Append(m_globals, op, all);
		}
		return id;
	}

	Id Module::Float(int size)
	{
		const Id number = Once(spv::OpTypeFloat, {32});
		return size == 1 ? number : Once(spv::OpTypeVector, {number, uint32_t(size)});
	}

	Id Module::Bools(int size)
	{
		return size == 1 ? Bool() : Once(spv::OpTypeVector, {Bool(), uint32_t(size)});
	}

	Id Module::Ints(int size)
	{
		return size == 1 ? Int() : Once(spv::OpTypeVector, {Int(), uint32_t(size)});
	}

	Id Module::SampledImage(spv::Dim dimension, bool isCompared)
	{
		const uint32_t kSampled = 1;
		const Id image = Once(spv::OpTypeImage,
			{Float(1), uint32_t(dimension), isCompared, 0, 0, kSampled, uint32_t(spv::ImageFormatUnknown)});
		const Id sampled = Once(spv::OpTypeSampledImage, {image});
		m_images[sampled] = image;
		return sampled;
	}

	Id Module::ArrayBlock(int count)
	{
		const Id array = Once(spv::OpTypeArray, {Float(4), Constant(count)});
		Decorate(array, spv::DecorationArrayStride, {16});
		const Id block = Once(spv::OpTypeStruct, {array});
		Decorate(block, spv::DecorationBlock);
		Append(m_marks, spv::OpMemberDecorate, {block, 0, uint32_t(spv::DecorationOffset), 0});
		return block;
	}

	Id Module::FloatsBlock(int count)
	{
		const Id block = Once(spv::OpTypeStruct, std::vector<uint32_t>(count, Float(1)));
		Decorate(block, spv::DecorationBlock);
		for (uint32_t i = 0; i < uint32_t(count); ++i)
		{
			Append(m_marks, spv::OpMemberDecorate, {block, i, uint32_t(spv::DecorationOffset), i * 4});
		}
		return block;
	}

	Id Module::Constant(float value)
	{
		uint32_t bits;
		memcpy(&bits, &value, sizeof(bits));
		const Id id = Once(spv::OpConstant, {bits}, Float(1));
		m_constants.insert(id);
		return id;
	}

	Id Module::Constant(int32_t value)
	{
		const Id id = Once(spv::OpConstant, {uint32_t(value)}, Int());
		m_constants.insert(id);
		return id;
	}

	Id Module::Constant(float value, int size)
	{
		return size == 1 ? Constant(value) : Composite(std::vector<Id>(size, Constant(value)));
	}

	Id Module::Composite(const std::vector<Id>& parts)
	{
		const Id id = Once(spv::OpConstantComposite, parts, Float(int(parts.size())));
		m_constants.insert(id);
		m_composites[id] = parts;
		return id;
	}

	Id Module::Variable(spv::StorageClass storage, Id type)
	{
		const Id id = NewId();
		Append(m_globals, spv::OpVariable, {Pointer(storage, type), id, uint32_t(storage)});
		return id;
	}

	void Module::Decorate(Id id, spv::Decoration decoration, std::initializer_list<uint32_t> values)
	{
		std::vector<uint32_t> words = {id, uint32_t(decoration)};
		words.insert(words.end(), values.begin(), values.end());
		Append(m_marks, spv::OpDecorate, words);
	}

	void Module::Need(spv::Capability capability)
	{
		if (m_capabilities.insert(capability).second)
		{
			Append(m_needs, spv::OpCapability, {uint32_t(capability)});
		}
	}

	void Module::NeedExtension(const char* name)
	{
		Append(m_extensions, spv::OpExtension, WordsOf(name));
	}

	Code Module::Finish(spv::ExecutionModel model, const std::vector<Id>& interface, bool writesDepth, const Code& body)
	{
		const Id nothing = Void();
		const Id kind = Once(spv::OpTypeFunction, {nothing});
		const Id function = NewId();

		Code all = {spv::MagicNumber, kVersion, 0, 0, 0};
		all.insert(all.end(), m_needs.begin(), m_needs.end());
		all.insert(all.end(), m_extensions.begin(), m_extensions.end());

		std::vector<uint32_t> library = {m_library};
		const std::vector<uint32_t> libraryName = WordsOf("GLSL.std.450");
		library.insert(library.end(), libraryName.begin(), libraryName.end());
		Append(all, spv::OpExtInstImport, library);
		Append(all, spv::OpMemoryModel, {uint32_t(spv::AddressingModelLogical), uint32_t(spv::MemoryModelGLSL450)});

		std::vector<uint32_t> entry = {uint32_t(model), function};
		const std::vector<uint32_t> name = WordsOf("main");
		entry.insert(entry.end(), name.begin(), name.end());
		entry.insert(entry.end(), interface.begin(), interface.end());
		Append(all, spv::OpEntryPoint, entry);
		if (model == spv::ExecutionModelFragment)
		{
			Append(all, spv::OpExecutionMode, {function, uint32_t(spv::ExecutionModeOriginUpperLeft)});
			if (writesDepth)
			{
				Append(all, spv::OpExecutionMode, {function, uint32_t(spv::ExecutionModeDepthReplacing)});
			}
		}

		all.insert(all.end(), m_marks.begin(), m_marks.end());
		all.insert(all.end(), m_globals.begin(), m_globals.end());
		Append(all, spv::OpFunction, {nothing, function, uint32_t(spv::FunctionControlMaskNone), kind});
		all.insert(all.end(), body.begin(), body.end());
		Append(all, spv::OpFunctionEnd, {});
		all[3] = m_nextId;
		return all;
	}
} // namespace shader
