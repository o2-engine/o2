#pragma once

#include "o2/Assets/Asset.h"
#include "o2/Assets/AssetInfo.h"
#include "o2/Assets/AssetsTree.h"
#include "o2/Utils/Types/String.h"
#include "o2AssetBuilder/Converters/StdAssetConverter.h"

namespace o2
{
    class FolderInfo;
    class IAssetConverter;

    // -------------
    // Asset builder
    // -------------
    class AssetsBuilder
    {
    public:
        // Default constructor
        AssetsBuilder();

        // Destructor
        ~AssetsBuilder();

        // Builds asset from assets path to dataAssetsPath. Removes all built assets if forcible is true
        const Vector<UID>& BuildAssets(Platform platform, const String& assetsPath, const String& dataAssetsPath, 
                                       const String& dataAssetsTreePath, const String& compressorConfig, bool forcible = false);

        // Returns source assets path in building
        const String& GetSourceAssetsPath() const;

        // Returns built assets path in building
        const String& GetBuiltAssetsPath() const;

        // Returns current platform
        Platform GetPlatform() const;

    protected:
        Ref<LogStream> mLog; // Asset builder log stream

        Platform mPlatform; // Current platform

        String          mSourceAssetsPath; // Source assets path
        Ref<AssetsTree> mSourceAssetsTree; // Source assets tree

        String          mBuiltAssetsPath;     // Built assets path
        String          mBuiltAssetsTreePath; // Built assets tree data path
        Ref<AssetsTree> mBuiltAssetsTree;     // Built assets tree

        Vector<UID> mModifiedAssets; // Modified assets infos

        Map<const Type*, IAssetConverter*> mAssetConverters;   // Assets converters by type
        StdAssetConverter                  mStdAssetConverter; // Standard assets converter

    protected:
        // Initializes converters
        void InitializeConverters();

        // Removes all built assets
        void RemoveBuiltAssets();

        // Searching and removing assets
        void ProcessRemovedAssets();

        // Builds new folders and updates the moved ones, parents first
        void ProcessFolders();

        // Searches modified and moved files
        void ProcessModifiedAssets();

        // Searches new files
        void ProcessNewAssets();

        // Returns true when the asset is a folder
        bool IsFolder(const Ref<AssetInfo>& info) const;

        // Brings a built asset to its source when the source was modified or moved
        void UpdateBuiltAsset(const Ref<AssetInfo>& sourceAssetInfo, const Ref<AssetInfo>& builtAssetInfo);

        // Builds an asset that isn't in the built tree yet
        void BuildNewAsset(const Ref<AssetInfo>& sourceAssetInfo);

        // Launches converters post process
        void ConvertersPostProcess();

        // Writes the split data assets and Packs.json; restores the built file of an asset split no more
        void ProcessPacks();
        
        // Processes folder for missing metas
        void ProcessMissingMetasCreation(FolderInfo& folder);
        
        // Generates meta information file for asset
        void GenerateMeta(const Type& assetType, const String& metaFullPath);

        // Returns assets converter by asset type
        IAssetConverter* GetAssetConverter(const Type* assetType);

        // Returns true when the built files of the converter were made by another version of it
        bool IsBuiltByAnotherVersion(IAssetConverter* converter) const;

        friend class AtlasAssetConverter;
        friend class ImageAssetConverter;
        friend class SoundAssetConverter;
        friend class Mesh3DAssetConverter;
        friend class VectorImageAssetConverter;
        friend class VectorFontAssetConverter;
    };
}
