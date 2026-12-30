#include "quads.h"
#include "device9.h"
#include "sum.h"
#include "work.h"
#include <unordered_map>

namespace justmtl
{
	namespace
	{
		const char* const kText = R"(#include <metal_stdlib>
using namespace metal;

struct Place { float4 position [[position]]; float2 at; };

// Two triangles over all that the viewport shows. numbers: the depth
vertex Place wholeVertex(uint number [[vertex_id]], constant float& depth [[buffer(0)]])
{
	const float2 corner = float2(number & 1, number >> 1);
	return {float4(corner * float2(2, -2) + float2(-1, 1), depth, 1), corner};
}

struct Colours { float4 a [[color(0)]]; float4 b [[color(1)]]; float4 c [[color(2)]]; float4 d [[color(3)]]; };

fragment Colours clearFragment(constant float4& colour [[buffer(0)]]) { return {colour, colour, colour, colour}; }

fragment float4 copyFragment(Place in [[stage_in]], constant float4& part [[buffer(0)]], constant uint& level [[buffer(1)]],
	texture2d<float> picture [[texture(0)]], sampler how [[sampler(0)]])
{
	return picture.sample(how, part.xy + in.at * part.zw, metal::level(level));
}
)";

		id<MTLFunction> Function(NSString* name)
		{
			static id<MTLLibrary> const s_library = []
			{
				NSError* problem = nil;
				id<MTLLibrary> const library = [g_chip.device newLibraryWithSource:@(kText)
																		   options:CompileOptions()
																			 error:&problem];
				if (!library)
				{
					Log("our own programs: %s", problem.localizedDescription.UTF8String);
				}
				return library;
			}();
			return [s_library newFunctionWithName:name];
		}

		id<MTLRenderPipelineState> PipelineFor(NSString* fragment, const TargetFormats& formats, u32 colours)
		{
			struct Key
			{
				TargetFormats formats;
				u64 colours;
			};

			static std::unordered_map<u64, id<MTLRenderPipelineState>> s_made;
			Key key = {formats, u64(colours) | u64(fragment.length) << 32};
			__strong id<MTLRenderPipelineState>& made = s_made[SumOf(&key, sizeof(key))];
			if (!made)
			{
				MTLRenderPipelineDescriptor* const wanted = [MTLRenderPipelineDescriptor new];
				wanted.vertexFunction = Function(@"wholeVertex");
				wanted.fragmentFunction = Function(fragment);
				for (u32 i = 0; i < kColours; ++i)
				{
					wanted.colorAttachments[i].pixelFormat = formats.colours[i];
					wanted.colorAttachments[i].writeMask = colours >> i & 1 ? MTLColorWriteMaskAll : MTLColorWriteMaskNone;
				}
				wanted.depthAttachmentPixelFormat = formats.depth;
				wanted.stencilAttachmentPixelFormat =
					formats.depth == MTLPixelFormatDepth32Float_Stencil8 ? formats.depth : MTLPixelFormatInvalid;
				NSError* problem = nil;
				made = [g_chip.device newRenderPipelineStateWithDescriptor:wanted error:&problem];
				if (!made)
				{
					Log("our own program: %s", problem.localizedDescription.UTF8String);
				}
			}
			return made;
		}
	} // namespace

	void ClearParts(Commands commands, const TargetFormats& formats, const ClearingValues& values,
		const std::vector<MTLScissorRect>& parts, u32 width, u32 height)
	{
		DepthState depth = {};
		depth.testsDepth = depth.writesDepth = values.clearsDepth;
		depth.depthTest = D3DCMP_ALWAYS;
		depth.hasStencil = values.clearsStencil;
		depth.readMask = depth.writeMask = 0xFF;
		depth.front = depth.back = {D3DCMP_ALWAYS, D3DSTENCILOP_REPLACE, D3DSTENCILOP_REPLACE, D3DSTENCILOP_REPLACE};
		id<MTLRenderPipelineState> const pipeline = PipelineFor(@"clearFragment", formats, values.colours);
		if (!pipeline)
		{
			return;
		}
		[commands setRenderPipelineState:pipeline];
		[commands setDepthStencilState:FindDepthState(depth)];
		[commands setStencilReferenceValue:values.stencil];
		[commands setCullMode:MTLCullModeNone];
		[commands setTriangleFillMode:MTLTriangleFillModeFill];
		[commands setDepthBias:0 slopeScale:0 clamp:0];
		[commands setViewport:{0, 0, double(width), double(height), 0, 1}];
		[commands setVertexBytes:&values.depth length:sizeof(values.depth) atIndex:0];
		[commands setFragmentBytes:values.colour length:sizeof(values.colour) atIndex:0];
		for (const MTLScissorRect& part : parts)
		{
			[commands setScissorRect:part];
			[commands drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
		}
	}

	void DrawCopy(Picture& from, const PicturePart& source, Picture& to, const PicturePart& target, bool isSmooth)
	{
		static id<MTLSamplerState> s_samplers[2];
		if (!s_samplers[isSmooth])
		{
			MTLSamplerDescriptor* const how = [MTLSamplerDescriptor new];
			how.minFilter = how.magFilter = isSmooth ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest;
			how.mipFilter = MTLSamplerMipFilterNearest;
			s_samplers[isSmooth] = [g_chip.device newSamplerStateWithDescriptor:how];
		}
		TargetFormats formats = {};
		formats.colours[0] = to.GetFormat().plain;
		id<MTLRenderPipelineState> const pipeline = PipelineFor(@"copyFragment", formats, 1);
		if (!pipeline || from.GetKind() != Kind::k2D || from.GetFormat().IsDepth())
		{
			static bool isTold;
			if (!std::exchange(isTold, true))
			{
				Log("NOT AVAILABLE: copying such a picture into another format");
			}
			return;
		}
		MTLRenderPassDescriptor* const step = [MTLRenderPassDescriptor new];
		step.colorAttachments[0].texture = to.TargetView(false);
		step.colorAttachments[0].level = target.level;
		step.colorAttachments[0].slice = target.layer;
		step.colorAttachments[0].loadAction = MTLLoadActionLoad;
		step.colorAttachments[0].storeAction = MTLStoreActionStore;
		id<MTLRenderCommandEncoder> const commands = g_work.BeginStep(step);
		const Extent size = from.GetExtent().At(source.level);
		const RECT &a = source.rect, &b = target.rect;
		const float part[] = {float(a.left) / float(size.width), float(a.top) / float(size.height),
			float(a.right - a.left) / float(size.width), float(a.bottom - a.top) / float(size.height)};
		const float depth = 0;
		[commands setRenderPipelineState:pipeline];
		[commands setViewport:{double(b.left), double(b.top), double(b.right - b.left), double(b.bottom - b.top), 0, 1}];
		[commands setVertexBytes:&depth length:sizeof(depth) atIndex:0];
		[commands setFragmentBytes:part length:sizeof(part) atIndex:0];
		[commands setFragmentBytes:&source.level length:sizeof(source.level) atIndex:1];
		[commands setFragmentTexture:from.Texture() atIndex:0];
		[commands setFragmentSamplerState:s_samplers[isSmooth] atIndex:0];
		[commands drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
		g_work.EndStep();
	}
} // namespace justmtl
