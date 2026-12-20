#include "o2/stdafx.h"
#include "WebPFormat.h"

#include "webp/decode.h"

#include "o2/Utils/Bitmap/Bitmap.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/FileSystem/File.h"

#include <cstring>

namespace o2
{
    bool IsWebPData(const UInt8* data, UInt size)
    {
        return size >= 12 && std::memcmp(data, "RIFF", 4) == 0 && std::memcmp(data + 8, "WEBP", 4) == 0;
    }

    bool LoadWebPImageFromMemory(const UInt8* data, UInt size, Bitmap* image, bool errors /*= true*/)
    {
        int width = 0, height = 0;
        if (!IsWebPData(data, size) || !WebPGetInfo(data, size, &width, &height))
        {
            if (errors)
                o2Debug.LogError("Can't decode image: not a WebP");
            return false;
        }

        WebPDecoderConfig config;
        WebPInitDecoderConfig(&config);
        image->Create(PixelFormat::R8G8B8A8, Vec2I(width, height));

        config.options.flip = 1;
        config.output.colorspace = MODE_RGBA;
        config.output.is_external_memory = 1;
        config.output.u.RGBA.rgba = image->GetData();
        config.output.u.RGBA.stride = width*4;
        config.output.u.RGBA.size = (size_t)width*(size_t)height*4;

        VP8StatusCode status = WebPDecode(data, size, &config);
        WebPFreeDecBuffer(&config.output);
        if (status != VP8_STATUS_OK)
        {
            if (errors)
                o2Debug.LogError("Can't decode WebP image: error " + (String)(int)status);
            return false;
        }

        return true;
    }

    bool LoadWebPImage(const String& fileName, Bitmap* image, bool errors /*= true*/)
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
        return LoadWebPImageFromMemory(bytes.Data(), size, image, errors);
    }
}
