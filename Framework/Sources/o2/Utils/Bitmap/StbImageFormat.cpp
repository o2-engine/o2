#include "o2/stdafx.h"
#include "StbImageFormat.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#include "3rdPartyLibs/stb/stb_image.h"

#include "o2/Utils/Bitmap/Bitmap.h"
#include "o2/Utils/Bitmap/PngFormat.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/FileSystem/File.h"

#include <cstring>

namespace o2
{
    namespace
    {
        constexpr UInt kAlphaTrailerSize = 8;

        // Takes the alpha of the image from the red channel of the second image of the file, false if it has none
        bool LoadAppendedAlpha(const UInt8* data, UInt size, Bitmap* image)
        {
            if (size < kAlphaTrailerSize || std::memcmp(data + size - kAlphaTrailerSize, "JPGA", 4) != 0)
                return false;

            const UInt8* bytes = data + size - 4;
            UInt offset = (UInt)bytes[0] | (UInt)bytes[1] << 8 | (UInt)bytes[2] << 16 | (UInt)bytes[3] << 24;
            if (offset >= size - kAlphaTrailerSize)
                return false;

            Bitmap alpha;
            UInt alphaSize = size - kAlphaTrailerSize - offset;
            if (!LoadPngImageFromMemory(data + offset, alphaSize, &alpha, false) &&
                !LoadStbImageFromMemory(data + offset, alphaSize, &alpha, false))
            {
                return false;
            }

            if (alpha.GetSize() != image->GetSize() || alpha.GetFormat() != PixelFormat::R8G8B8A8)
                return false;

            const UInt8* source = alpha.GetData();
            UInt8* target = image->GetData();
            size_t pixels = (size_t)image->GetSize().x*(size_t)image->GetSize().y;
            for (size_t i = 0; i < pixels; i++)
                target[i*4 + 3] = source[i*4];

            return true;
        }
    }

    bool LoadStbImageFromMemory(const UInt8* data, UInt size, Bitmap* image, bool errors /*= true*/)
    {
        int width = 0, height = 0, components = 0;
        stbi_uc* pixels = stbi_load_from_memory(data, (int)size, &width, &height, &components, 4);
        if (!pixels)
        {
            if (errors)
                o2Debug.LogError(String("Can't decode image: ") + stbi_failure_reason());
            return false;
        }

        image->Create(PixelFormat::R8G8B8A8, Vec2I(width, height));
        UInt8* target = image->GetData();
        size_t rowBytes = (size_t)width * 4;
        for (int y = 0; y < height; y++)
            std::memcpy(target + (size_t)(height - 1 - y) * rowBytes, pixels + (size_t)y * rowBytes, rowBytes);

        stbi_image_free(pixels);

        LoadAppendedAlpha(data, size, image);
        return true;
    }

    bool LoadStbImage(const String& fileName, Bitmap* image, bool errors /*= true*/)
    {
        InFile file(fileName);
        if (!file.IsOpened())
        {
            if (errors)
                o2Debug.LogError("Can't open image file '" + fileName + "'");
            return false;
        }

        UInt size = file.GetDataSize();
        Vector<UInt8> bytes;
        bytes.Resize((int)size);
        file.ReadData(bytes.Data(), size);
        return LoadStbImageFromMemory(bytes.Data(), size, image, errors);
    }
}
