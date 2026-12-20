#include "o2/stdafx.h"
#include "WebPEncoder.h"

#include "webp/encode.h"

#include "o2/Utils/Bitmap/Bitmap.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/FileSystem/File.h"
#include "o2/Utils/FileSystem/FileSystem.h"

namespace o2
{
    bool SaveWebPImage(const Bitmap& image, const String& fileName, int quality, bool lossless)
    {
        WebPConfig config;
        if (!WebPConfigInit(&config))
            return false;

        if (lossless)
            WebPConfigLosslessPreset(&config, 6);
        else
        {
            config.quality = (float)Math::Clamp(quality, 0, 100);
            config.method = 4;
            config.alpha_quality = 100;
            config.use_sharp_yuv = 1;
        }
        config.exact = 1;

        WebPPicture picture;
        if (!WebPPictureInit(&picture))
            return false;

        Vec2I size = image.GetSize();
        picture.width = size.x;
        picture.height = size.y;
        picture.use_argb = 1;

        bool rgba = image.GetFormat() == PixelFormat::R8G8B8A8;
        int stride = size.x*(rgba ? 4 : 3);
        const UInt8* lastRow = image.GetData() + (size_t)(size.y - 1)*(size_t)stride;
        bool imported = rgba ? WebPPictureImportRGBA(&picture, lastRow, -stride)
                             : WebPPictureImportRGB(&picture, lastRow, -stride);
        if (!imported)
        {
            WebPPictureFree(&picture);
            o2Debug.LogError("Can't encode WebP image '" + fileName + "': out of memory");
            return false;
        }

        WebPMemoryWriter writer;
        WebPMemoryWriterInit(&writer);
        picture.writer = WebPMemoryWrite;
        picture.custom_ptr = &writer;

        bool encoded = WebPEncode(&config, &picture);
        int error = picture.error_code;
        WebPPictureFree(&picture);

        bool saved = false;
        if (encoded)
        {
            o2FileSystem.FolderCreate(o2FileSystem.ExtractPathStr(fileName));
            OutFile file(fileName);
            saved = file.IsOpened();
            if (saved)
                file.WriteData(writer.mem, (UInt)writer.size);
        }

        WebPMemoryWriterClear(&writer);

        if (!encoded)
            o2Debug.LogError("Can't encode WebP image '" + fileName + "': error " + (String)error);
        else if (!saved)
            o2Debug.LogError("Can't write WebP image '" + fileName + "'");

        return saved;
    }
}
