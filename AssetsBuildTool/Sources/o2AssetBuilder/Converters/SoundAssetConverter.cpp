#include "o2/stdafx.h"
#include "SoundAssetConverter.h"

#include "o2/Assets/Types/SoundAsset.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2AssetBuilder/AssetsBuilder.h"
#include "o2AssetBuilder/SoundEncoder.h"

namespace o2
{
    Vector<const Type*> SoundAssetConverter::GetProcessingAssetsTypes() const
    {
        Vector<const Type*> res;
        res.Add(&TypeOf(SoundAsset));
        return res;
    }

    int SoundAssetConverter::GetVersion() const
    {
        return 1;
    }

    void SoundAssetConverter::ConvertAsset(const AssetInfo& node)
    {
        String sourceAssetPath = mAssetsBuilder->GetSourceAssetsPath() + node.path;
        String builtAssetPath = mAssetsBuilder->GetBuiltAssetsPath() + node.path;

        auto meta = DynamicCast<SoundAsset::Meta>(node.meta);
        auto platformMeta = meta ? meta->GetResultPlatformMeta(mAssetsBuilder->GetPlatform()) : SoundAsset::PlatformMeta();
        if (platformMeta.encoding != SoundAsset::Encoding::Auto)
        {
            String error;
            if (EncodeSound(sourceAssetPath, builtAssetPath, platformMeta, error))
            {
                if (o2FileSystem.GetFileInfo(builtAssetPath).size < o2FileSystem.GetFileInfo(sourceAssetPath).size)
                    return;
            }
            else
                mAssetsBuilder->mLog->Warning("Can't encode sound " + node.path + ", the source is copied: " + error);
        }

        o2FileSystem.FileCopy(sourceAssetPath, builtAssetPath);
    }

    void SoundAssetConverter::RemoveAsset(const AssetInfo& node)
    {
        o2FileSystem.FileDelete(mAssetsBuilder->GetBuiltAssetsPath() + node.path);
    }

    void SoundAssetConverter::MoveAsset(const AssetInfo& nodeFrom, const AssetInfo& nodeTo)
    {
        o2FileSystem.FileMove(mAssetsBuilder->GetBuiltAssetsPath() + nodeFrom.path,
                              mAssetsBuilder->GetBuiltAssetsPath() + nodeTo.path);
    }
}
// --- META ---

DECLARE_CLASS(o2::SoundAssetConverter, o2__SoundAssetConverter);
// --- END META ---
