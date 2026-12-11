#pragma once

#ifdef PLATFORM_ANDROID

#include "o2/Render/Platforms/Android/OpenGL.h"

namespace o2
{
    class TextureBase
    {
        friend class AndroidVideoDecoder;
        friend class Render;
        friend class VectorFont;

    protected:
        GLuint mHandle = 0;            // Texture handle
        GLuint mFrameBuffer = 0;       // Frame buffer for rendering into texture
        GLuint mDepthRenderBuffer = 0; // Depth attachment for render targets

        // Set only when they change: changing a frame buffer the GPU still draws makes Mali wait for it
        GLuint mAttachedTargets[3] = { 0, 0, 0 };
        int    mDrawBuffersCount = 1;
        unsigned mAttachmentsEpoch = 0;

        static unsigned& TexturesDeletedEpoch() { static unsigned epoch = 1; return epoch; }
    };
}

#endif // PLATFORM_ANDROID
