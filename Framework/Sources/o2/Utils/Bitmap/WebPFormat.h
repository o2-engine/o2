#pragma once

#include "o2/Utils/Types/CommonTypes.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    class Bitmap;

    // Returns true when the data is a WebP image (RIFF....WEBP)
    bool IsWebPData(const UInt8* data, UInt size);

    // Decodes a WebP image from memory into an RGBA bitmap, rows bottom-up like the PNG loader
    bool LoadWebPImageFromMemory(const UInt8* data, UInt size, Bitmap* image, bool errors = true);

    // Reads the file and decodes it like LoadWebPImageFromMemory
    bool LoadWebPImage(const String& fileName, Bitmap* image, bool errors = true);
}
