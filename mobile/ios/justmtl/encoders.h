// Metal's encoders as this part uses them: each command has Metal's own name, but is only noted, for the encoder that is open by the
// time that it is carried out (notes.h).
#pragma once
#include "driver.h"

namespace justmtl
{
	// For whoever carries out the notes: what is being written now. nil: nothing.
	void SetEncoder(id<MTLRenderCommandEncoder> step);
	void SetEncoder(id<MTLBlitCommandEncoder> copies, bool isBefore);
} // namespace justmtl

__attribute__((objc_direct_members))
@interface StepEncoder : NSObject
+ (StepEncoder*)only;

- (void)setRenderPipelineState:(id<MTLRenderPipelineState>)pipeline;
- (void)setDepthStencilState:(id<MTLDepthStencilState>)state;
- (void)setStencilReferenceValue:(uint32_t)value;
- (void)setCullMode:(MTLCullMode)mode;
- (void)setTriangleFillMode:(MTLTriangleFillMode)mode;
- (void)setFrontFacingWinding:(MTLWinding)winding;
- (void)setDepthBias:(float)bias slopeScale:(float)slope clamp:(float)clamp;
- (void)setViewport:(MTLViewport)viewport;
- (void)setScissorRect:(MTLScissorRect)part;
- (void)setBlendColorRed:(float)red green:(float)green blue:(float)blue alpha:(float)alpha;
- (void)setVisibilityResultMode:(MTLVisibilityResultMode)mode offset:(NSUInteger)at;

// (the bytes are copied; there may be 32 of them)
- (void)setVertexBytes:(const void*)bytes length:(NSUInteger)length atIndex:(NSUInteger)index;
- (void)setVertexBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)at atIndex:(NSUInteger)index;
- (void)setVertexBufferOffset:(NSUInteger)at atIndex:(NSUInteger)index;
- (void)setFragmentBytes:(const void*)bytes length:(NSUInteger)length atIndex:(NSUInteger)index;
- (void)setFragmentBuffer:(id<MTLBuffer>)buffer offset:(NSUInteger)at atIndex:(NSUInteger)index;
- (void)setFragmentBufferOffset:(NSUInteger)at atIndex:(NSUInteger)index;
- (void)setFragmentTexture:(id<MTLTexture>)texture atIndex:(NSUInteger)index;
- (void)setFragmentSamplerState:(id<MTLSamplerState>)sampler atIndex:(NSUInteger)index;

- (void)drawPrimitives:(MTLPrimitiveType)kind vertexStart:(NSUInteger)first vertexCount:(NSUInteger)count;
- (void)drawPrimitives:(MTLPrimitiveType)kind
		   vertexStart:(NSUInteger)first
		   vertexCount:(NSUInteger)count
		 instanceCount:(NSUInteger)instances;
- (void)drawIndexedPrimitives:(MTLPrimitiveType)kind
				   indexCount:(NSUInteger)count
					indexType:(MTLIndexType)type
				  indexBuffer:(id<MTLBuffer>)buffer
			indexBufferOffset:(NSUInteger)at
				instanceCount:(NSUInteger)instances
				   baseVertex:(NSInteger)firstVertex
				 baseInstance:(NSUInteger)firstInstance;
@end

__attribute__((objc_direct_members))
@interface CopyEncoder : NSObject
+ (CopyEncoder*)only;
// For the list that comes before all others of the batch.
+ (CopyEncoder*)before;

- (void)copyFromBuffer:(id<MTLBuffer>)from
		  sourceOffset:(NSUInteger)at
	 sourceBytesPerRow:(NSUInteger)row
   sourceBytesPerImage:(NSUInteger)image
			sourceSize:(MTLSize)size
			 toTexture:(id<MTLTexture>)to
	  destinationSlice:(NSUInteger)slice
	  destinationLevel:(NSUInteger)level
	 destinationOrigin:(MTLOrigin)origin;
- (void)copyFromTexture:(id<MTLTexture>)from
				 sourceSlice:(NSUInteger)slice
				 sourceLevel:(NSUInteger)level
				sourceOrigin:(MTLOrigin)origin
				  sourceSize:(MTLSize)size
					toBuffer:(id<MTLBuffer>)to
		   destinationOffset:(NSUInteger)at
	  destinationBytesPerRow:(NSUInteger)row
	destinationBytesPerImage:(NSUInteger)image;
- (void)copyFromTexture:(id<MTLTexture>)from
			sourceSlice:(NSUInteger)slice
			sourceLevel:(NSUInteger)level
		   sourceOrigin:(MTLOrigin)origin
			 sourceSize:(MTLSize)size
			  toTexture:(id<MTLTexture>)to
	   destinationSlice:(NSUInteger)toSlice
	   destinationLevel:(NSUInteger)toLevel
	  destinationOrigin:(MTLOrigin)toOrigin;
@end
