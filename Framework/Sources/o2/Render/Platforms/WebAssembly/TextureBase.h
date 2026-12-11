#pragma once

#ifdef PLATFORM_WASM

#include "o2/Render/Platforms/WebAssembly/OpenGL.h"

namespace o2
{
    class TextureBase
    {
        friend class Render;
        friend class VectorFont;
        friend class WasmVideoDecoder;

    protected:
        GLuint mHandle = 0;            // WebGL texture handle
        GLuint mFrameBuffer = 0;       // Frame buffer for rendering into texture
        GLuint mDepthRenderBuffer = 0; // Depth attachment for render targets

        // Set only when they change: changing a frame buffer the GPU still draws makes Mali wait for it
        GLuint mAttachedTargets[3] = { 0, 0, 0 };
        int    mDrawBuffersCount = 1;
        unsigned mAttachmentsEpoch = 0;

        static unsigned& TexturesDeletedEpoch() { static unsigned epoch = 1; return epoch; }
    };
}

#endif // PLATFORM_WASM
