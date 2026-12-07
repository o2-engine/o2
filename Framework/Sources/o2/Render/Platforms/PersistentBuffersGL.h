#pragma once

#include <vector>

#include "o2/Render/Render.h"
#include "o2/Render/Resources/RenderDataBuffer.h"
#include "o2/Render/Resources/RenderGeometry.h"

// GLES 2 headers lack it; the contexts that draw with the vertex data are GLES 3 / WebGL 2
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif

namespace o2
{
    // Texture unit the vertex data is bound to, away from the material's samplers
    constexpr int kVertexDataTextureUnit = 15;

    // A persistent geometry's copy on the GPU
    class GLGeometryBuffers: public RefCounterable
    {
    public:
        GLuint vertices = 0;
        GLuint indexes = 0;
        UInt64 version = 0;
        bool   flipped = false;

    public:
        ~GLGeometryBuffers()
        {
            if (vertices)
                glDeleteBuffers(1, &vertices);

            if (indexes)
                glDeleteBuffers(1, &indexes);
        }
    };

    // The vertex data as an RGBA32F texture RenderDataBuffer::textureWidth texels wide
    class GLDataTexture: public RefCounterable
    {
    public:
        GLuint texture = 0;
        int    rows = 0;
        UInt64 version = 0;

    public:
        ~GLDataTexture()
        {
            if (texture)
                glDeleteTextures(1, &texture);
        }
    };

    // Binds the geometry's GPU copy as the array and element buffers, uploading it when it has changed
    inline void BindPersistentGeometryGL(RenderGeometry& geometry, const VertexType& type, bool flipV)
    {
        auto buffers = static_cast<GLGeometryBuffers*>(geometry.gpuData.Get());
        if (!buffers)
        {
            auto made = mmake<GLGeometryBuffers>();
            geometry.gpuData = made;
            buffers = made.Get();
            glGenBuffers(1, &buffers->vertices);
            glGenBuffers(1, &buffers->indexes);
        }

        glBindBuffer(GL_ARRAY_BUFFER, buffers->vertices);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers->indexes);
        if (buffers->version == geometry.GetVersion() && buffers->flipped == flipV)
            return;

        std::vector<UInt8> vertices(type.GetStride()*(size_t)geometry.vertices.Count());
        Render::FillPersistentVertices(geometry, type, flipV, vertices.data());
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vertices.size(), vertices.data(), GL_STATIC_DRAW);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)geometry.trianglesCount*3*sizeof(VertexIndex)),
                     geometry.indexes, GL_STATIC_DRAW);

        buffers->version = geometry.GetVersion();
        buffers->flipped = flipV;
    }

    // Binds the data to its texture unit and the program's sampler, uploading it when it has changed
    inline void BindDataBufferGL(RenderDataBuffer& data, GLint uniform)
    {
        if (uniform < 0)
            return;

        auto copy = static_cast<GLDataTexture*>(data.gpuData.Get());
        if (!copy)
        {
            auto made = mmake<GLDataTexture>();
            data.gpuData = made;
            copy = made.Get();
            glGenTextures(1, &copy->texture);
        }

        glActiveTexture(GL_TEXTURE0 + kVertexDataTextureUnit);
        glBindTexture(GL_TEXTURE_2D, copy->texture);

        if (copy->version != data.GetVersion())
        {
            const int width = RenderDataBuffer::textureWidth;
            int rows = Math::Max(1, (data.GetCount() + width - 1)/width);
            std::vector<float> texels((size_t)rows*width*4, 0.0f);
            if (!data.data.IsEmpty())
                memcpy(texels.data(), data.data.Data(), (size_t)data.data.Count()*sizeof(float));

            if (rows != copy->rows)
            {
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, rows, 0, GL_RGBA, GL_FLOAT, texels.data());
                copy->rows = rows;
            }
            else
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, rows, GL_RGBA, GL_FLOAT, texels.data());

            copy->version = data.GetVersion();
        }

        glUniform1i(uniform, kVertexDataTextureUnit);
        glActiveTexture(GL_TEXTURE0);
    }
}
