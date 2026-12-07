#pragma once

#include "o2/Utils/Types/CommonTypes.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/Ref.h"

namespace o2
{
    // ---------------------------------------------------------------------------------------------------------------
    // An array of float4 the vertex shaders of the following draws read by index (Render::SetVertexDataBuffer): the
    // places of many objects whose vertices stay on the GPU. Metal: `constant float4* u_data [[buffer(3)]]`, u_data[i];
    // GLSL: `uniform highp sampler2D u_data;`, texelFetch(u_data, ivec2(i % 1024, i / 1024), 0) - an RGBA32F texture
    // 1024 texels wide. A draw sees the content the buffer has when the frame is submitted: fill it once a frame
    // before drawing, not between the draws of one frame
    // ---------------------------------------------------------------------------------------------------------------
    class RenderDataBuffer: public RefCounterable
    {
    public:
        static constexpr int textureWidth = 1024; // Elements in a row of the GL texture

    public:
        Vector<float> data; // Four floats an element

        Ref<RefCounterable> gpuData; // The render platform's copy, owned by the platform

    public:
        // Default constructor
        RenderDataBuffer();

        // Sets the count of elements, keeping the first ones
        void Resize(int elements);

        // Returns the count of elements
        int GetCount() const;

        // Returns the element's four floats to write
        float* GetElement(int index);

        // Must be called after the data has changed: the platform uploads it again
        void OnChanged();

        // Returns version of the content
        UInt64 GetVersion() const;

    private:
        UInt64 mVersion = 0; // Version of the content
    };
}
