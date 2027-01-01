#include "encoders.h"
#include "notes.h"
#include <cstdlib>
#include <cstring>

using namespace justmtl;

namespace
{
	struct Bytes
	{
		u8 data[32];
	};

	Bytes Copy(const void* bytes, size_t length)
	{
		Bytes copy;
		if (length > sizeof(copy.data))
		{
			Log("%zu bytes are too many for a command", length);
			abort();
		}
		memcpy(copy.data, bytes, length);
		return copy;
	}

	// (Work holds on to them)
	__unsafe_unretained id<MTLRenderCommandEncoder> s_step;
	__unsafe_unretained id<MTLBlitCommandEncoder> s_copies[2];
} // namespace

void justmtl::SetEncoder(id<MTLRenderCommandEncoder> step)
{
	s_step = step;
}

void justmtl::SetEncoder(id<MTLBlitCommandEncoder> copies, bool isBefore)
{
	s_copies[isBefore] = copies;
}

// In what follows only the pointers of Metal's things are kept, as notes.h says that they stay.

@implementation StepEncoder

+ (StepEncoder*)only
{
	static StepEncoder* const s_only = [StepEncoder new];
	return s_only;
}

- (void)setRenderPipelineState:(id<MTLRenderPipelineState>)pipeline
{
	__unsafe_unretained id<MTLRenderPipelineState> const ownPipeline = pipeline;
	notes::Keep([=] { [s_step setRenderPipelineState:ownPipeline]; });
}

- (void)setDepthStencilState:(id<MTLDepthStencilState>)state
{
	__unsafe_unretained id<MTLDepthStencilState> const ownState = state;
	notes::Keep([=] { [s_step setDepthStencilState:ownState]; });
}

- (void)setStencilReferenceValue:(uint32_t)value
{
	notes::Keep([=] { [s_step setStencilReferenceValue:value]; });
}

- (void)setCullMode:(MTLCullMode)mode
{
	notes::Keep([=] { [s_step setCullMode:mode]; });
}

- (void)setTriangleFillMode:(MTLTriangleFillMode)mode
{
	notes::Keep([=] { [s_step setTriangleFillMode:mode]; });
}

- (void)setFrontFacingWinding:(MTLWinding)winding
{
	notes::Keep([=] { [s_step setFrontFacingWinding:winding]; });
}

- (void)setDepthBias:(float)bias slopeScale:(float)slope clamp:(float)clamp
{
	notes::Keep([=] { [s_step setDepthBias:bias slopeScale:slope clamp:clamp]; });
}

- (void)setViewport:(MTLViewport)viewport
{
	notes::Keep([=] { [s_step setViewport:viewport]; });
}

- (void)setScissorRect:(MTLScissorRect)part
{
	notes::Keep([=] { [s_step setScissorRect:part]; });
}

- (void)setBlendColorRed:(float)red green:(float)green blue:(float)blue alpha:(float)alpha
{
	notes::Keep([=] { [s_step setBlendColorRed:red green:green blue:blue alpha:alpha]; });
}

- (void)setVisibilityResultMode:(MTLVisibilityResultMode)mode offset:(NSUInteger)at
{
	notes::Keep([=] { [s_step setVisibilityResultMode:mode offset:at]; });
}

- (void)setVertexBytes:(const void*)bytes length:(NSUInteger)length atIndex:(NSUInteger)index
{
	const Bytes own = Copy(bytes, length);
	notes::Keep([=] { [s_step setVertexBytes:own.data length:length atIndex:index]; });
}

- (void)setVertexBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)at atIndex:(NSUInteger)index
{
	__unsafe_unretained id<MTLBuffer> const ownBuffer = buffer;
	notes::Keep([=] { [s_step setVertexBuffer:ownBuffer offset:at atIndex:index]; });
}

- (void)setVertexBufferOffset:(NSUInteger)at atIndex:(NSUInteger)index
{
	notes::Keep([=] { [s_step setVertexBufferOffset:at atIndex:index]; });
}

- (void)setFragmentBytes:(const void*)bytes length:(NSUInteger)length atIndex:(NSUInteger)index
{
	const Bytes own = Copy(bytes, length);
	notes::Keep([=] { [s_step setFragmentBytes:own.data length:length atIndex:index]; });
}

- (void)setFragmentBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)at atIndex:(NSUInteger)index
{
	__unsafe_unretained id<MTLBuffer> const ownBuffer = buffer;
	notes::Keep([=] { [s_step setFragmentBuffer:ownBuffer offset:at atIndex:index]; });
}

- (void)setFragmentBufferOffset:(NSUInteger)at atIndex:(NSUInteger)index
{
	notes::Keep([=] { [s_step setFragmentBufferOffset:at atIndex:index]; });
}

- (void)setFragmentTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index
{
	__unsafe_unretained id<MTLTexture> const ownTexture = texture;
	notes::Keep([=] { [s_step setFragmentTexture:ownTexture atIndex:index]; });
}

- (void)setFragmentSamplerState:(id<MTLSamplerState>)sampler atIndex:(NSUInteger)index
{
	__unsafe_unretained id<MTLSamplerState> const ownSampler = sampler;
	notes::Keep([=] { [s_step setFragmentSamplerState:ownSampler atIndex:index]; });
}

- (void)drawPrimitives:(MTLPrimitiveType)kind vertexStart:(NSUInteger)first vertexCount:(NSUInteger)count
{
	notes::Keep([=] { [s_step drawPrimitives:kind vertexStart:first vertexCount:count]; });
}

- (void)drawPrimitives:(MTLPrimitiveType)kind
		   vertexStart:(NSUInteger)first
		   vertexCount:(NSUInteger)count
		 instanceCount:(NSUInteger)instances
{
	notes::Keep([=] { [s_step drawPrimitives:kind vertexStart:first vertexCount:count instanceCount:instances]; });
}

- (void)drawIndexedPrimitives:(MTLPrimitiveType)kind
				   indexCount:(NSUInteger)count
					indexType:(MTLIndexType)type
				  indexBuffer:(id<MTLBuffer>)buffer
			indexBufferOffset:(NSUInteger)at
				instanceCount:(NSUInteger)instances
				   baseVertex:(NSInteger)firstVertex
				 baseInstance:(NSUInteger)firstInstance
{
	__unsafe_unretained id<MTLBuffer> const ownBuffer = buffer;
	notes::Keep(
		[=]
		{
			[s_step drawIndexedPrimitives:kind indexCount:count indexType:type indexBuffer:ownBuffer
				indexBufferOffset:at instanceCount:instances baseVertex:firstVertex baseInstance:firstInstance];
		});
}

@end

@implementation CopyEncoder
{
	bool m_isBefore;
}

+ (CopyEncoder*)only
{
	static CopyEncoder* const s_only = [CopyEncoder new];
	return s_only;
}

+ (CopyEncoder*)before
{
	static CopyEncoder* const s_before = []
	{
		CopyEncoder* const made = [CopyEncoder new];
		made->m_isBefore = true;
		return made;
	}();
	return s_before;
}

- (void)copyFromBuffer:(id<MTLBuffer>)from
		  sourceOffset:(NSUInteger)at
	 sourceBytesPerRow:(NSUInteger)row
   sourceBytesPerImage:(NSUInteger)image
			sourceSize:(MTLSize)size
			 toTexture:(id<MTLTexture>)to
	  destinationSlice:(NSUInteger)slice
	  destinationLevel:(NSUInteger)level
	 destinationOrigin:(MTLOrigin)origin
{
	__unsafe_unretained id<MTLBuffer> const ownFrom = from;
	__unsafe_unretained id<MTLTexture> const ownTo = to;
	notes::Keep(
		[=, isBefore = m_isBefore]
		{
			[s_copies[isBefore] copyFromBuffer:ownFrom sourceOffset:at sourceBytesPerRow:row sourceBytesPerImage:image
				sourceSize:size toTexture:ownTo destinationSlice:slice destinationLevel:level destinationOrigin:origin];
		});
}

- (void)copyFromTexture:(id<MTLTexture>)from
			sourceSlice:(NSUInteger)slice
			sourceLevel:(NSUInteger)level
		   sourceOrigin:(MTLOrigin)origin
			 sourceSize:(MTLSize)size
			   toBuffer:(id<MTLBuffer>)to
	  destinationOffset:(NSUInteger)at
 destinationBytesPerRow:(NSUInteger)row
destinationBytesPerImage:(NSUInteger)image
{
	__unsafe_unretained id<MTLTexture> const ownFrom = from;
	__unsafe_unretained id<MTLBuffer> const ownTo = to;
	notes::Keep(
		[=, isBefore = m_isBefore]
		{
			[s_copies[isBefore] copyFromTexture:ownFrom sourceSlice:slice sourceLevel:level sourceOrigin:origin
				sourceSize:size toBuffer:ownTo destinationOffset:at destinationBytesPerRow:row
				destinationBytesPerImage:image];
		});
}

- (void)copyFromTexture:(id<MTLTexture>)from
			sourceSlice:(NSUInteger)slice
			sourceLevel:(NSUInteger)level
		   sourceOrigin:(MTLOrigin)origin
			 sourceSize:(MTLSize)size
			  toTexture:(id<MTLTexture>)to
	   destinationSlice:(NSUInteger)toSlice
	   destinationLevel:(NSUInteger)toLevel
	  destinationOrigin:(MTLOrigin)toOrigin
{
	__unsafe_unretained id<MTLTexture> const ownFrom = from;
	__unsafe_unretained id<MTLTexture> const ownTo = to;
	notes::Keep(
		[=, isBefore = m_isBefore]
		{
			[s_copies[isBefore] copyFromTexture:ownFrom sourceSlice:slice sourceLevel:level sourceOrigin:origin
				sourceSize:size toTexture:ownTo destinationSlice:toSlice destinationLevel:toLevel
				destinationOrigin:toOrigin];
		});
}

@end
