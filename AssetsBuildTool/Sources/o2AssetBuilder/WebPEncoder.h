#pragma once

#include "o2/Utils/Types/String.h"

namespace o2
{
    class Bitmap;

    // Encodes the bitmap into a WebP file. Colours under transparent pixels are kept: sprites are filtered without
    // premultiplied alpha and would get dark edges otherwise
    bool SaveWebPImage(const Bitmap& image, const String& fileName, int quality, bool lossless);
}
