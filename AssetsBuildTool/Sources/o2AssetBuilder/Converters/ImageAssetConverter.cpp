#include "o2/stdafx.h"
#include "ImageAssetConverter.h"

#include "o2/Assets/Assets.h"
#include "o2/Assets/Types/ImageAsset.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2AssetBuilder/AssetsBuilder.h"
#include "o2AssetBuilder/WebPEncoder.h"

namespace o2
{
    Vector<const Type*> ImageAssetConverter::GetProcessingAssetsTypes() const
    {
        Vector<const Type*> res;
        res.Add(&TypeOf(ImageAsset));
        return res;
    }

    void ImageAssetConverter::ConvertAsset(const AssetInfo& node)
    {
        String sourceAssetPath = mAssetsBuilder->GetSourceAssetsPath() + node.path;
        String builtAssetPath = mAssetsBuilder->GetBuiltAssetsPath() + node.path;

        auto meta = DynamicCast<ImageAsset::Meta>(node.meta);
        auto platformMeta = meta ? meta->GetResultPlatformMeta(mAssetsBuilder->GetPlatform()) : ImageAsset::PlatformMeta();
        if (platformMeta.fileFormat == Bitmap::ImageType::WebP && meta->atlasId == UID::empty)
        {
            Bitmap bitmap;
            o2FileSystem.FileDelete(builtAssetPath);
            if (bitmap.Load(sourceAssetPath) &&
                SaveWebPImage(bitmap, builtAssetPath, platformMeta.quality, platformMeta.lossless))
            {
                return;
            }

            mAssetsBuilder->mLog->Error("Can't store image as WebP, the source is copied: " + node.path);
        }

        o2FileSystem.FileCopy(sourceAssetPath, builtAssetPath);
    }

    void ImageAssetConverter::RemoveAsset(const AssetInfo& node)
    {
        String builtAssetPath = mAssetsBuilder->GetBuiltAssetsPath() + node.path;

        o2FileSystem.FileDelete(builtAssetPath);
    }

    void ImageAssetConverter::MoveAsset(const AssetInfo& nodeFrom, const AssetInfo& nodeTo)
    {
        String fullPathFrom = mAssetsBuilder->GetBuiltAssetsPath() + nodeFrom.path;
        String fullPathTo = mAssetsBuilder->GetBuiltAssetsPath() + nodeTo.path;

        o2FileSystem.FileMove(fullPathFrom, fullPathTo);
    }
}
// --- META ---

DECLARE_CLASS(o2::ImageAssetConverter, o2__ImageAssetConverter);
// --- END META ---
