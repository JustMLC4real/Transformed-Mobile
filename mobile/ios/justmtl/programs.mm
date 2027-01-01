#include "programs.h"
#include "measure.h"
#include "notes.h"
#include "sum.h"
#include "ways.h"
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <sys/stat.h>
#include <thread>
#include <unordered_map>

namespace justmtl
{
	// ---- numbers for formats

	static std::vector<TargetFormats> s_formats;

	u16 NumberOf(const TargetFormats& formats)
	{
		const auto found = std::find(s_formats.begin(), s_formats.end(), formats);
		const u16 number = u16(found - s_formats.begin());
		if (found == s_formats.end())
		{
			s_formats.push_back(formats);
		}
		return number;
	}

	const TargetFormats& FormatsOf(u16 number)
	{
		return s_formats[number];
	}

	// ---- from Direct3D's numbers to Metal's

	namespace
	{
		MTLBlendFactor FactorOf(u8 blend, bool isAlpha, bool hasNoAlpha)
		{
			switch (blend)
			{
			case D3DBLEND_ONE:
				return MTLBlendFactorOne;
			case D3DBLEND_SRCCOLOR:
				return MTLBlendFactorSourceColor;
			case D3DBLEND_INVSRCCOLOR:
				return MTLBlendFactorOneMinusSourceColor;
			case D3DBLEND_SRCALPHA:
			case D3DBLEND_BOTHSRCALPHA:
				return MTLBlendFactorSourceAlpha;
			case D3DBLEND_INVSRCALPHA:
			case D3DBLEND_BOTHINVSRCALPHA:
				return MTLBlendFactorOneMinusSourceAlpha;
			case D3DBLEND_DESTALPHA:
				return hasNoAlpha ? MTLBlendFactorOne : MTLBlendFactorDestinationAlpha;
			case D3DBLEND_INVDESTALPHA:
				return hasNoAlpha ? MTLBlendFactorZero : MTLBlendFactorOneMinusDestinationAlpha;
			case D3DBLEND_DESTCOLOR:
				return MTLBlendFactorDestinationColor;
			case D3DBLEND_INVDESTCOLOR:
				return MTLBlendFactorOneMinusDestinationColor;
			case D3DBLEND_SRCALPHASAT:
				return MTLBlendFactorSourceAlphaSaturated;
			case D3DBLEND_BLENDFACTOR:
				return isAlpha ? MTLBlendFactorBlendAlpha : MTLBlendFactorBlendColor;
			case D3DBLEND_INVBLENDFACTOR:
				return isAlpha ? MTLBlendFactorOneMinusBlendAlpha : MTLBlendFactorOneMinusBlendColor;
			case D3DBLEND_SRCCOLOR2:
				return MTLBlendFactorSource1Color;
			case D3DBLEND_INVSRCCOLOR2:
				return MTLBlendFactorOneMinusSource1Color;
			default:
				return MTLBlendFactorZero;
			}
		}

		MTLBlendOperation OperationOf(u8 operation)
		{
			switch (operation)
			{
			case D3DBLENDOP_SUBTRACT:
				return MTLBlendOperationSubtract;
			case D3DBLENDOP_REVSUBTRACT:
				return MTLBlendOperationReverseSubtract;
			case D3DBLENDOP_MIN:
				return MTLBlendOperationMin;
			case D3DBLENDOP_MAX:
				return MTLBlendOperationMax;
			default:
				return MTLBlendOperationAdd;
			}
		}

		MTLColorWriteMask WritesOf(u8 parts)
		{
			return (parts & 1 ? MTLColorWriteMaskRed : 0) | (parts & 2 ? MTLColorWriteMaskGreen : 0) |
				   (parts & 4 ? MTLColorWriteMaskBlue : 0) | (parts & 8 ? MTLColorWriteMaskAlpha : 0);
		}

		MTLCompareFunction TestOf(u8 test)
		{
			// (in the same order, from 1 on)
			return test >= D3DCMP_NEVER && test <= D3DCMP_ALWAYS ? MTLCompareFunction(test - D3DCMP_NEVER)
																 : MTLCompareFunctionAlways;
		}

		MTLStencilOperation StencilOf(u8 operation)
		{
			// (in Direct3D's order, from 1 on)
			static const MTLStencilOperation kOperations[] = {MTLStencilOperationKeep, MTLStencilOperationZero,
				MTLStencilOperationReplace, MTLStencilOperationIncrementClamp, MTLStencilOperationDecrementClamp,
				MTLStencilOperationInvert, MTLStencilOperationIncrementWrap, MTLStencilOperationDecrementWrap};
			return operation >= 1 && operation <= 8 ? kOperations[operation - 1] : MTLStencilOperationKeep;
		}
	} // namespace

	// ---- shaders

	MTLCompileOptions* CompileOptions()
	{
		static MTLCompileOptions* const s_options = []
		{
			MTLCompileOptions* const options = [MTLCompileOptions new];
			options.languageVersion = MTLLanguageVersion2_4;
			options.preserveInvariance = YES;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
			options.fastMathEnabled = g_ways.fastMath; // (what iOS 15 has)
#pragma clang diagnostic pop
			return options;
		}();
		return s_options;
	}

	namespace
	{
		std::mutex& s_functionLock = *new std::mutex;

		// nil: it can't be made. For any thread.
		id<MTLFunction> FindFunction(const Program& program, const justmtl::Variant& variant)
		{
			static_assert(sizeof(justmtl::Variant) == 14, "there is a gap in it");
			static auto& s_functions = *new std::unordered_map<u64, id<MTLFunction>>;
			const u64 key = SumOf(&variant, sizeof(variant), program.Sum());
			{
				std::lock_guard<std::mutex> hold(s_functionLock);
				const auto found = s_functions.find(key);
				if (found != s_functions.end())
				{
					return found->second;
				}
			}
			std::string error;
			shader::Program parsed = program.Parsed();
			shader::KeepPreciseWhereItShows(parsed);
			Settings settings;
			settings.usesHalves = g_ways.usesHalves;
			const Shader shader = Translate(parsed, variant, settings, error);
			id<MTLFunction> function = nil;
			if (!shader.text.empty())
			{
				NSError* problem = nil;
				id<MTLLibrary> const library = [g_chip.device newLibraryWithSource:@(shader.text.c_str())
																		   options:CompileOptions()
																			 error:&problem];
				function = [library newFunctionWithName:@(kFunctionName)];
				error = function ? "" : problem.localizedDescription.UTF8String ?: "no function";
			}
			if (!function)
			{
				Log("NOT AVAILABLE: shader %016llx: %s", (unsigned long long)program.Sum(), error.c_str());
			}
			std::lock_guard<std::mutex> hold(s_functionLock);
			s_functions[key] = function;
			return function;
		}

		// ---- making a pipeline

		// How the vertices of a layout come into a shader.
		MTLVertexDescriptor* VerticesOf(const Program& program, const VertexLayout& layout, const PipelineState& state)
		{
			MTLVertexDescriptor* const vertices = [MTLVertexDescriptor new];
			u32 used = 0;
			for (u32 number = 0; number < program.Inputs().size(); ++number)
			{
				const shader::Semantic semantic = program.Inputs()[number];
				const auto part = std::find_if(
					layout.begin(), layout.end(), [&](const VertexPart& p) { return p.semantic == semantic; });
				const bool isThere = part != layout.end();
				const u32 stream = isThere ? part->stream : kStreams;
				MTLVertexAttributeDescriptor* const attribute = vertices.attributes[number];
				attribute.format = isThere ? FormatOfVertex(D3DDECLTYPE(part->type)) : MTLVertexFormatFloat4;
				attribute.offset = isThere ? part->offset : 0;
				attribute.bufferIndex = kFirstStream + stream;
				if (attribute.format == MTLVertexFormatInvalid)
				{
					Log("NOT AVAILABLE: vertices of type %u", part->type);
					attribute.format = MTLVertexFormatFloat4;
				}
				used |= 1 << stream;
			}
			for (u32 stream = 0; stream <= kStreams; ++stream)
			{
				if (used >> stream & 1)
				{
					MTLVertexBufferLayoutDescriptor* const buffer = vertices.layouts[kFirstStream + stream];
					const u32 stride = stream < kStreams ? state.strides[stream] : 0;
					const bool isInstanced = state.instanced >> stream & 1;
					buffer.stride = stride ? stride : 16;
					buffer.stepFunction = !stride       ? MTLVertexStepFunctionConstant
										  : isInstanced ? MTLVertexStepFunctionPerInstance
														: MTLVertexStepFunctionPerVertex;
					buffer.stepRate = stride ? 1 : 0;
				}
			}
			return vertices;
		}

		// All that a pipeline is made of, for another thread.
		struct Job
		{
			const Program *vertex, *pixel;
			PipelineState state;
			VertexLayout layout;
			TargetFormats formats;
		};

		id<MTLRenderPipelineState> Make(const Job& job)
		{
			const PipelineState& state = job.state;
			MTLRenderPipelineDescriptor* const wanted = [MTLRenderPipelineDescriptor new];
			wanted.vertexFunction = FindFunction(*job.vertex, {});
			wanted.fragmentFunction = job.pixel->IsEmpty() ? nil : FindFunction(*job.pixel, state.variant);
			if (!wanted.vertexFunction || (!wanted.fragmentFunction && !job.pixel->IsEmpty()))
			{
				return nil;
			}
			wanted.vertexDescriptor = VerticesOf(*job.vertex, job.layout, state);
			for (u32 i = 0; i < kColours; ++i)
			{
				if (job.formats.colours[i] == MTLPixelFormatInvalid)
				{
					continue;
				}
				MTLRenderPipelineColorAttachmentDescriptor* const colour = wanted.colorAttachments[i];
				const bool hasNoAlpha = state.noAlpha >> i & 1;
				colour.pixelFormat = job.formats.colours[i];
				colour.writeMask = WritesOf(state.writes[i]);
				colour.blendingEnabled = state.isBlended;
				colour.sourceRGBBlendFactor = FactorOf(state.source, false, hasNoAlpha);
				colour.destinationRGBBlendFactor = FactorOf(state.destination, false, hasNoAlpha);
				colour.rgbBlendOperation = OperationOf(state.operation);
				colour.sourceAlphaBlendFactor = FactorOf(state.alphaSource, true, hasNoAlpha);
				colour.destinationAlphaBlendFactor = FactorOf(state.alphaDestination, true, hasNoAlpha);
				colour.alphaBlendOperation = OperationOf(state.alphaOperation);
			}
			wanted.depthAttachmentPixelFormat = job.formats.depth;
			wanted.stencilAttachmentPixelFormat = job.formats.stencil;
			NSError* problem = nil;
			id<MTLRenderPipelineState> const pipeline = [g_chip.device newRenderPipelineStateWithDescriptor:wanted
																									  error:&problem];
			if (!pipeline)
			{
				Log("NOT AVAILABLE: a program of %016llx and %016llx: %s", (unsigned long long)job.vertex->Sum(),
					(unsigned long long)job.pixel->Sum(), problem.localizedDescription.UTF8String);
			}
			return pipeline;
		}
	} // namespace

	// ---- finding them again

	namespace
	{
		static_assert(sizeof(PipelineState) == 40 && alignof(PipelineState) == 2, "there is a gap in it");

		struct PipelineKey
		{
			u32 vertex, pixel; // Program::number
			PipelineState state;
		};

		static_assert(sizeof(PipelineKey) == 48, "there is a gap in it");

		struct KeyHash
		{
			size_t operator()(const PipelineKey& key) const { return SumOf(&key, sizeof(key)); }
		};

		struct KeyEqual
		{
			bool operator()(const PipelineKey& a, const PipelineKey& b) const { return !memcmp(&a, &b, sizeof(a)); }
		};

		struct Pipeline
		{
			id<MTLRenderPipelineState> pipeline;
			bool isReady = false;
		};

		// One that was drawn with at an earlier start: all that its key stands for.
		struct Record
		{
			u64 vertex, pixel; // the sums of the shaders
			PipelineState state;
			TargetFormats formats;
			VertexLayout layout;
		};

		struct Order
		{
			Job job;
			Pipeline* pipeline;
		};

		constexpr u32 kFileKind = 0x314C544D + sizeof(PipelineState) + sizeof(TargetFormats); // changes with what is in it
		constexpr u32 kMostRecords = 20000;
		constexpr int kThreads = 2;
		constexpr int kCalmFrames = 300;
		const char* const kFile = "/justmtl_programs.bin";

		std::unordered_map<PipelineKey, std::unique_ptr<Pipeline>, KeyHash, KeyEqual> s_pipelines;
		std::unordered_multimap<u64, Record> s_awaited; // by each of its two shaders
		std::vector<Record> s_records;
		size_t s_keptRecords;
		int s_framesSince;

		struct Orders
		{
			std::mutex lock; // for the list, and for whether a pipeline is ready
			std::condition_variable isLonger, isReady;
			std::deque<Order> list;
		};

		Orders& s_orders = *new Orders; // (never taken down: its threads go on until the very end)

		void Finish(const Order& order)
		{
			@autoreleasepool
			{
				id<MTLRenderPipelineState> const made = Make(order.job);
				{
					std::lock_guard<std::mutex> hold(s_orders.lock);
					order.pipeline->pipeline = made;
					order.pipeline->isReady = true;
				}
				s_orders.isReady.notify_all();
			}
		}

		void WorkOnOrders()
		{
			pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0); // below the game
			while (true)
			{
				std::unique_lock<std::mutex> hold(s_orders.lock);
				s_orders.isLonger.wait(hold, [] { return !s_orders.list.empty(); });
				const Order order = std::move(s_orders.list.front());
				s_orders.list.pop_front();
				hold.unlock();
				Finish(order);
			}
		}

		PipelineKey KeyOf(const Program& vertex, const Program& pixel, const PipelineState& state)
		{
			PipelineKey key;
			memset(&key, 0, sizeof(key));
			key.vertex = vertex.number;
			key.pixel = pixel.number;
			key.state = state;
			return key;
		}

		Job JobFor(const Program& vertex, const Program& pixel, const PipelineState& state)
		{
			return {&vertex, &pixel, state, LayoutOf(state.layout), FormatsOf(state.formats)};
		}

		// ---- on the device

		bool Read(FILE* file, void* data, size_t size)
		{
			return fread(data, 1, size, file) == size;
		}

		bool ReadRecord(FILE* file, Record& record)
		{
			u32 parts = 0;
			if (!Read(file, &record.vertex, 8) || !Read(file, &record.pixel, 8) ||
				!Read(file, &record.state, sizeof(record.state)) ||
				!Read(file, &record.formats, sizeof(record.formats)) || !Read(file, &parts, 4) || parts > kMostParts)
			{
				return false;
			}
			record.layout.resize(parts);
			return Read(file, record.layout.data(), parts * sizeof(VertexPart));
		}

		void WriteRecord(FILE* file, const Record& record)
		{
			const u32 parts = u32(record.layout.size());
			fwrite(&record.vertex, 8, 1, file);
			fwrite(&record.pixel, 8, 1, file);
			fwrite(&record.state, sizeof(record.state), 1, file);
			fwrite(&record.formats, sizeof(record.formats), 1, file);
			fwrite(&parts, 4, 1, file);
			fwrite(record.layout.data(), sizeof(VertexPart), parts, file);
		}

		void ReadRecords()
		{
			FILE* const file = fopen((CacheFolder() + kFile).c_str(), "rb");
			if (!file)
			{
				return;
			}
			u32 kind = 0;
			Record record;
			if (Read(file, &kind, 4) && kind == kFileKind)
			{
				while (s_records.size() < kMostRecords && ReadRecord(file, record))
				{
					s_records.push_back(record);
					s_awaited.emplace(record.vertex, record);
					s_awaited.emplace(record.pixel, record);
				}
			}
			fclose(file);
			s_keptRecords = s_records.size();
			Log("%zu programs known from earlier starts", s_records.size());
		}

		// Beside the old file first, which it then takes the place of: so there is never half a file.
		void WriteRecords(const std::vector<Record>& records)
		{
			mkdir(CacheFolder().c_str(), 0700);
			const std::string path = CacheFolder() + kFile, fresh = path + ".new";
			if (FILE* const file = fopen(fresh.c_str(), "wb"))
			{
				fwrite(&kFileKind, 4, 1, file);
				for (const Record& record : records)
				{
					WriteRecord(file, record);
				}
				const bool isWritten = !ferror(file);
				if (!fclose(file) && isWritten)
				{
					rename(fresh.c_str(), path.c_str());
				}
			}
		}
	} // namespace

	void StartPipelines()
	{
		ChooseWays();
		notes::Start();
		ReadRecords();
		for (int i = 0; i < kThreads; ++i)
		{
			std::thread(WorkOnOrders).detach(); // (they live as long as the game)
		}
	}

	void MakeAwaited(const Program& program)
	{
		const auto [first, last] = s_awaited.equal_range(program.Sum());
		for (auto it = first; it != last; ++it)
		{
			const Record& record = it->second;
			const Program *const vertex = KnownProgram(record.vertex), *const pixel = KnownProgram(record.pixel);
			if (!vertex || !pixel)
			{
				continue;
			}
			PipelineState state = record.state;
			state.formats = NumberOf(record.formats);
			state.layout = NumberOf(record.layout);
			std::unique_ptr<Pipeline>& pipeline = s_pipelines[KeyOf(*vertex, *pixel, state)];
			if (pipeline)
			{
				continue;
			}
			pipeline = std::make_unique<Pipeline>();
			{
				std::lock_guard<std::mutex> hold(s_orders.lock);
				s_orders.list.push_back({JobFor(*vertex, *pixel, state), pipeline.get()});
			}
			s_orders.isLonger.notify_one();
		}
	}

	id<MTLRenderPipelineState> FindPipeline(const Program& vertex, const Program& pixel, const PipelineState& state)
	{
		std::unique_ptr<Pipeline>& pipeline = s_pipelines[KeyOf(vertex, pixel, state)];
		if (!pipeline)
		{
			pipeline = std::make_unique<Pipeline>();
			const Job job = JobFor(vertex, pixel, state);
			s_records.push_back({vertex.Sum(), pixel.Sum(), state, job.formats, job.layout});
			s_framesSince = 0;
			const Timed timed(Counter::kPipelinesMade);
			Finish({job, pipeline.get()});
			return pipeline->pipeline;
		}
		std::unique_lock<std::mutex> hold(s_orders.lock);
		if (!pipeline->isReady)
		{
			// Still in line: done here and now, rather than waiting for all before it.
			const auto order = std::find_if(s_orders.list.begin(), s_orders.list.end(),
				[&](const Order& o) { return o.pipeline == pipeline.get(); });
			if (order != s_orders.list.end())
			{
				const Order own = std::move(*order);
				s_orders.list.erase(order);
				hold.unlock();
				Finish(own);
				return pipeline->pipeline;
			}
			s_orders.isReady.wait(hold, [&] { return pipeline->isReady; });
		}
		return pipeline->pipeline;
	}

	void KeepPipelines()
	{
		if (s_records.size() == s_keptRecords || ++s_framesSince < kCalmFrames)
		{
			return;
		}
		s_keptRecords = s_records.size();
		std::thread([records = s_records] { WriteRecords(records); }).detach();
	}

	// ---- depth and stencil

	namespace
	{
		MTLStencilDescriptor* WayOf(const StencilWay& way, const DepthState& state)
		{
			MTLStencilDescriptor* const stencil = [MTLStencilDescriptor new];
			stencil.stencilCompareFunction = TestOf(way.test);
			stencil.stencilFailureOperation = StencilOf(way.fail);
			stencil.depthFailureOperation = StencilOf(way.depthFail);
			stencil.depthStencilPassOperation = StencilOf(way.pass);
			stencil.readMask = state.readMask;
			stencil.writeMask = state.writeMask;
			return stencil;
		}
	} // namespace

	id<MTLDepthStencilState> FindDepthState(const DepthState& state)
	{
		static_assert(sizeof(DepthState) == 14, "there is a gap in it");
		static std::unordered_map<u64, id<MTLDepthStencilState>> s_states;
		__strong id<MTLDepthStencilState>& made = s_states[SumOf(&state, sizeof(state))];
		if (!made)
		{
			MTLDepthStencilDescriptor* const wanted = [MTLDepthStencilDescriptor new];
			wanted.depthCompareFunction = state.testsDepth ? TestOf(state.depthTest) : MTLCompareFunctionAlways;
			wanted.depthWriteEnabled = state.testsDepth && state.writesDepth;
			if (state.hasStencil)
			{
				wanted.frontFaceStencil = WayOf(state.front, state);
				wanted.backFaceStencil = WayOf(state.back, state);
			}
			made = [g_chip.device newDepthStencilStateWithDescriptor:wanted];
		}
		return made;
	}
} // namespace justmtl
