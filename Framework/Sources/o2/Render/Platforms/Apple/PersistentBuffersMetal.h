#pragma once

#import <Metal/Metal.h>

#include <vector>

#include "o2/Render/Render.h"
#include "o2/Render/Resources/RenderDataBuffer.h"
#include "o2/Render/Resources/RenderGeometry.h"

namespace o2
{
    // The render files are built without ARC: a buffer made by new... is ours to release. The frames in flight keep
    // their own references (the command buffers retain what they draw with), so the old one goes at once
    inline void ReleaseMetalBuffer(id<MTLBuffer>& buffer)
    {
#if !__has_feature(objc_arc)
        [buffer release];
#endif
        buffer = nil;
    }

    // A persistent geometry's copy on the GPU, in the vertex type the platform draws with
    class MetalGeometryBuffers: public RefCounterable
    {
    public:
        id<MTLBuffer> vertices = nil;
        id<MTLBuffer> indexes = nil;
        UInt64        version = 0;
        bool          flipped = false;

        ~MetalGeometryBuffers()
        {
            ReleaseMetalBuffer(vertices);
            ReleaseMetalBuffer(indexes);
        }
    };

    // The vertex data a draw reads; a new buffer for every version, the old one stays with the frames that use it
    class MetalDataBuffer: public RefCounterable
    {
    public:
        id<MTLBuffer> buffer = nil;
        UInt64        version = 0;

        ~MetalDataBuffer()
        {
            ReleaseMetalBuffer(buffer);
        }
    };

    // Returns the geometry's GPU copy, uploading it when it has changed. Called on the thread that encodes the frame
    inline MetalGeometryBuffers* GetMetalGeometryBuffers(id<MTLDevice> device, RenderGeometry& geometry,
                                                         const VertexType& type, bool flipV)
    {
        auto buffers = static_cast<MetalGeometryBuffers*>(geometry.gpuData.Get());
        if (!buffers)
        {
            auto made = mmake<MetalGeometryBuffers>();
            geometry.gpuData = made;
            buffers = made.Get();
        }

        if (buffers->vertices && buffers->version == geometry.GetVersion() && buffers->flipped == flipV)
            return buffers;

        std::vector<UInt8> vertices(type.GetStride()*(size_t)geometry.vertices.Count());
        Render::FillPersistentVertices(geometry, type, flipV, vertices.data());
        ReleaseMetalBuffer(buffers->vertices);
        ReleaseMetalBuffer(buffers->indexes);
        buffers->vertices = [device newBufferWithBytes:vertices.data() length:vertices.size() options:MTLResourceStorageModeShared];
        buffers->indexes = [device newBufferWithBytes:geometry.indexes length:(NSUInteger)geometry.trianglesCount*3*sizeof(VertexIndex)
                                               options:MTLResourceStorageModeShared];
        buffers->version = geometry.GetVersion();
        buffers->flipped = flipV;
        return buffers;
    }

    // Returns the data's GPU copy, uploading it when it has changed
    inline id<MTLBuffer> GetMetalDataBuffer(id<MTLDevice> device, RenderDataBuffer& data)
    {
        auto copy = static_cast<MetalDataBuffer*>(data.gpuData.Get());
        if (!copy)
        {
            auto made = mmake<MetalDataBuffer>();
            data.gpuData = made;
            copy = made.Get();
        }

        if (copy->buffer && copy->version == data.GetVersion())
            return copy->buffer;

        const float empty[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        const void* bytes = data.data.IsEmpty() ? (const void*)empty : (const void*)data.data.Data();
        NSUInteger length = data.data.IsEmpty() ? sizeof(empty) : (NSUInteger)data.data.Count()*sizeof(float);
        ReleaseMetalBuffer(copy->buffer);
        copy->buffer = [device newBufferWithBytes:bytes length:length options:MTLResourceStorageModeShared];
        copy->version = data.GetVersion();
        return copy->buffer;
    }
}
