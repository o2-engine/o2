#pragma once

#if defined(PLATFORM_LINUX) && !defined(O2_RENDER_GLES2)

#include "o2/Render/Resources/TextureRef.h"
#include "o2/Render/Platforms/Linux/OpenGL.h"
#include "o2/Utils/Math/Vector2.h"
#include "o2/Utils/Math/Vertex.h"
#include "o2/Utils/Types/CommonTypes.h"

namespace o2
{
    class Texture;

    class RenderBase
    {
    protected:
        GLXContext mGLContext; // OpenGL context

        GLuint mActiveProgram;              // Currently active shader program
        GLint  mActiveMvpUniform;           // Currently active transform uniform location
        GLint  mActiveTextureSample;        // Currently active texture sampler uniform location
        GLint  mActiveDataUniform = -1;     // The vertex data sampler (u_data) of the active program, -1 for none
        GLint  mActivePosAttribute;         // Currently active position attribute location
        GLint  mActiveColorAttribute;       // Currently active color attribute location
        GLint  mActiveUVAttribute;          // Currently active texcoords attribute location
        GLint  mActiveNormalAttribute = -1; // Currently active normal attribute location

        float  mCurrentMvp[16];             // Cached MVP matrix for material rebinding

        const static int mBuffersPoolsSize = 3;       // Count of buffers in pools
        GLuint mVertexBuffersPool[mBuffersPoolsSize]; // GPU vertex buffer objects
        GLuint mIndexBuffersPool[mBuffersPoolsSize];  // GPU index buffer objects
        int    mCurrentBufferIdx = 0;                 // Current buffer pool index

    protected:
    };
};

#endif // PLATFORM_LINUX
