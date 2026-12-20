#include "o2/stdafx.h"
#include "AssetsBuilder.h"

#include "o2/Assets/Assets.h"
#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/Types/AtlasAsset.h"
#include "o2/Assets/Types/DataAsset.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/Assets/Types/SceneAsset.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/System/Time/Timer.h"
#include "o2AssetBuilder/Converters/StdAssetConverter.h"
#include "o2AssetBuilder/ImageCompressor.h"

namespace o2
{
    AssetsBuilder::AssetsBuilder()
    {
        srand((UInt)time(NULL));

        mLog = mmake<LogStream>("Assets builder");
        o2Debug.GetLog()->BindStream(mLog);

        InitializeConverters();
    }

    AssetsBuilder::~AssetsBuilder()
    {
    }

    const Vector<UID>& AssetsBuilder::BuildAssets(Platform platform, const String& assetsPath, const String& builtAssetsPath,
                                                  const String& dataAssetsTreePath, const String& compressorConfig, bool forcible /*= false*/)
    {
        mPlatform = platform;
        mSourceAssetsPath = assetsPath;
        mBuiltAssetsPath = builtAssetsPath;
        mBuiltAssetsTreePath = dataAssetsTreePath;

        ImageCompressor::LoadConfig(compressorConfig);

        mLog->Out("Started assets building from: " + mSourceAssetsPath + " to: " + mBuiltAssetsPath);

        Timer timer;

        if (forcible)
            RemoveBuiltAssets();

        FolderInfo folderInfo = o2FileSystem.GetFolderInfo(mSourceAssetsPath);
        folderInfo.ClampPathNames();

        ProcessMissingMetasCreation(folderInfo);

        mSourceAssetsTree = mmake<AssetsTree>();
        mSourceAssetsTree->assetsPath = assetsPath;
        mSourceAssetsTree->log = mLog;
        mSourceAssetsTree->Build(folderInfo);

        DataDocument builtAssetsTreeDoc;
        builtAssetsTreeDoc.LoadFromFile(mBuiltAssetsTreePath);

        mBuiltAssetsTree = mmake<AssetsTree>();
        mBuiltAssetsTree->Deserialize(builtAssetsTreeDoc);

        mBuiltAssetsTree->log = mLog;

        // A file needs its folder in the built tree, and a new file may stand where a moved one was
        ProcessRemovedAssets();
        ProcessFolders();
        ProcessModifiedAssets();
        ProcessNewAssets();
        ConvertersPostProcess();

        if (!mModifiedAssets.IsEmpty())
        {
            for (auto it = mAssetConverters.Begin(); it != mAssetConverters.End(); ++it)
                mBuiltAssetsTree->convertersVersions[it->second->GetType().GetName()] = it->second->GetVersion();

            mBuiltAssetsTree->assetsPath = mSourceAssetsPath;
            mBuiltAssetsTree->builtAssetsPath = mBuiltAssetsPath;
            o2FileSystem.WriteFile(mBuiltAssetsTreePath, mBuiltAssetsTree->SerializeToString());
        }

        ProcessPacks();

        mLog->Out("Assets builder: Completed. Source: " + mSourceAssetsPath + ", Target: " + mBuiltAssetsPath + ", Time: " + (String)timer.GetDeltaTime() + " seconds");

        return mModifiedAssets;
    }

    void AssetsBuilder::ProcessPacks()
    {
        String settingsPath = AssetsPacks::GetProjectSettingsPath(mSourceAssetsPath);
        auto layout = AssetsPacksLayout::Make(*mBuiltAssetsTree, PacksConfig::LoadFrom(settingsPath), mSourceAssetsPath);
        for (auto& warning : layout.warnings)
            mLog->Warning("Packs: " + warning);

        String indexPath = AssetsPacks::GetPacksIndexPath(mBuiltAssetsTreePath);
        DataDocument previous;
        if (o2FileSystem.IsFileExist(indexPath) && previous.LoadFromFile(indexPath))
        {
            Vector<String> wasSplit;
            if (auto packs = previous.FindMember("packs"); packs && packs->IsObject())
            {
                for (auto it = packs->BeginMember(); it != packs->EndMember(); ++it)
                {
                    if (auto split = it->value.FindMember("split"); split && split->IsString())
                    {
                        String asset = split->GetString();
                        if (!wasSplit.Contains(asset))
                            wasSplit.Add(asset);
                    }
                }
            }

            for (auto& asset : wasSplit)
            {
                bool stillSplit = layout.splits.Any([&](const AssetsPackSplit& s) { return s.rule.asset == asset && s.error.IsEmpty(); });
                if (stillSplit)
                    continue;

                o2FileSystem.FolderRemove(mBuiltAssetsPath + asset + AssetsPacks::partsSuffix);
                if (o2FileSystem.IsFileExist(mSourceAssetsPath + asset))
                    StdAssetConverter::CopyBuilt(mSourceAssetsPath + asset, mBuiltAssetsPath + asset);

                mLog->Out("Packs: " + asset + " is not split any more");
            }
        }

        for (auto& file : layout.WriteSplits(mSourceAssetsPath, mBuiltAssetsPath))
            mLog->Out("Packs: split written " + file);

        if (layout.WritePacksIndex(*mBuiltAssetsTree, mBuiltAssetsPath, mBuiltAssetsTreePath))
            mLog->Out("Packs index written: " + indexPath);
    }

    const String& AssetsBuilder::GetSourceAssetsPath() const
    {
        return mSourceAssetsPath;
    }

    const String& AssetsBuilder::GetBuiltAssetsPath() const
    {
        return mBuiltAssetsPath;
    }

    Platform AssetsBuilder::GetPlatform() const
    {
        return mPlatform;
    }

    void AssetsBuilder::InitializeConverters()
    {
        auto converterTypes = TypeOf(IAssetConverter).GetDerivedTypes();
        for (auto converterType : converterTypes)
        {
            IAssetConverter* converter = (IAssetConverter*)converterType->CreateSample();
            converter->SetAssetsBuilder(this);
            auto availableAssetTypes = converter->GetProcessingAssetsTypes();
            for (auto tp : availableAssetTypes)
                mAssetConverters.Add(tp, converter);
        }

        mStdAssetConverter.SetAssetsBuilder(this);
    }

    void AssetsBuilder::RemoveBuiltAssets()
    {
        o2FileSystem.FileDelete(mBuiltAssetsTreePath);
        o2FileSystem.FolderRemove(mBuiltAssetsPath);
        o2FileSystem.FolderCreate(mBuiltAssetsPath);
    }

    void AssetsBuilder::ProcessMissingMetasCreation(FolderInfo& folder)
    {
        for (auto fileInfo : folder.files)
        {
            if (fileInfo.path.EndsWith(".meta"))
            {
                String metaFullPath = mSourceAssetsPath + fileInfo.path;
                String assetForMeta = o2FileSystem.GetFileNameWithoutExtension(metaFullPath);
                bool isExistAssetForMeta = o2FileSystem.IsFileExist(assetForMeta) || o2FileSystem.IsFolderExist(assetForMeta);
                if (!isExistAssetForMeta)
                {
                    mLog->Warning("Missing asset for meta: " + fileInfo.path + " - removing meta");
                    o2FileSystem.FileDelete(metaFullPath);
                }
            }
            else
            {
                String assetFullPath = mSourceAssetsPath + fileInfo.path;
                String metaFullPath = assetFullPath + ".meta";
                bool isExistMetaForAsset = o2FileSystem.IsFileExist(metaFullPath);
                if (!isExistMetaForAsset)
                {
                    auto assetType = Assets::GetAssetTypeByExtension(o2FileSystem.GetFileExtension(fileInfo.path));
                    GenerateMeta(*assetType, metaFullPath);
                }
            }
        }

        for (auto subFolder : folder.folders)
        {
            String subFolderPath = subFolder.path;
            subFolderPath.Erase(subFolderPath.Length() - 1);

            String folderFullPath = mSourceAssetsPath + subFolderPath;

            String metaFullPath = folderFullPath + ".meta";
            bool isExistMetaForFolder = o2FileSystem.IsFileExist(metaFullPath);
            if (!isExistMetaForFolder)
            {
                auto& assetType = TypeOf(FolderAsset);
                GenerateMeta(assetType, metaFullPath);
            }

            ProcessMissingMetasCreation(subFolder);
        }
    }

    void AssetsBuilder::ProcessRemovedAssets()
    {
        const Type* folderTypeId = &TypeOf(FolderAsset);

        mBuiltAssetsTree->SortAssetsInverse();

        // Folder removal mutates the tree, so iterate a snapshot.
        auto builtAssets = mBuiltAssetsTree->allAssets;

        // in first pass processing files, in second - folders
        for (int pass = 0; pass < 2; pass++)
        {
            for (auto& builtAssetInfoWeak : builtAssets)
            {
                auto builtAssetInfo = builtAssetInfoWeak.Lock();
                if (!builtAssetInfo)
                    continue;

                bool isFolder = builtAssetInfo->meta->GetAssetType() == folderTypeId;
                bool skip = pass == 0 ? isFolder : !isFolder;
                if (skip)
                    continue;

                auto fnd = mSourceAssetsTree->allAssetsByUID.find(builtAssetInfo->meta->ID());
                bool needRemove = fnd == mSourceAssetsTree->allAssetsByUID.end();

                if (!needRemove)
                    continue;

                GetAssetConverter(builtAssetInfo->meta->GetAssetType())->RemoveAsset(*builtAssetInfo);

                mModifiedAssets.Add(builtAssetInfo->meta->ID());

                mLog->OutStr("Removed asset: " + builtAssetInfo->path);

                // Remove descendant indices with the folder.
                mBuiltAssetsTree->RemoveAsset(builtAssetInfo);
            }
        }
    }

    void AssetsBuilder::ProcessFolders()
    {
        // Sorted by path length: a parent goes before its children
        mSourceAssetsTree->SortAssets();

        for (auto& sourceAssetInfoWeak : mSourceAssetsTree->allAssets)
        {
            auto sourceAssetInfo = sourceAssetInfoWeak.Lock();
            if (!IsFolder(sourceAssetInfo))
                continue;

            if (auto builtAssetInfo = mBuiltAssetsTree->Find(sourceAssetInfo->meta->ID()))
                UpdateBuiltAsset(sourceAssetInfo, builtAssetInfo);
            else
                BuildNewAsset(sourceAssetInfo);
        }
    }

    void AssetsBuilder::ProcessModifiedAssets()
    {
        for (auto& sourceAssetInfoWeak : mSourceAssetsTree->allAssets)
        {
            auto sourceAssetInfo = sourceAssetInfoWeak.Lock();
            if (!sourceAssetInfo->meta || IsFolder(sourceAssetInfo))
                continue;

            if (auto builtAssetInfo = mBuiltAssetsTree->Find(sourceAssetInfo->meta->ID()))
                UpdateBuiltAsset(sourceAssetInfo, builtAssetInfo);
        }
    }

    void AssetsBuilder::ProcessNewAssets()
    {
        for (auto& sourceAssetInfoWeak : mSourceAssetsTree->allAssets)
        {
            auto sourceAssetInfo = sourceAssetInfoWeak.Lock();
            if (!sourceAssetInfo->meta || IsFolder(sourceAssetInfo))
                continue;

            if (!mBuiltAssetsTree->Find(sourceAssetInfo->meta->ID()))
                BuildNewAsset(sourceAssetInfo);
        }
    }

    bool AssetsBuilder::IsFolder(const Ref<AssetInfo>& info) const
    {
        return info->meta && info->meta->GetAssetType() == &TypeOf(FolderAsset);
    }

    void AssetsBuilder::UpdateBuiltAsset(const Ref<AssetInfo>& sourceAssetInfo, const Ref<AssetInfo>& builtAssetInfo)
    {
        bool isMoved = sourceAssetInfo->path != builtAssetInfo->path;
        auto converter = GetAssetConverter(sourceAssetInfo->meta->GetAssetType());
        bool isModified = sourceAssetInfo->editTime != builtAssetInfo->editTime ||
            !sourceAssetInfo->meta->IsEqual(builtAssetInfo->meta.Get()) || IsBuiltByAnotherVersion(converter);

        if (!isMoved && !isModified)
            return;

        if (isMoved)
        {
            if (isModified)
            {
                GetAssetConverter(builtAssetInfo->meta->GetAssetType())->RemoveAsset(*builtAssetInfo);
                mLog->Out("Modified and moved to " + sourceAssetInfo->path + " asset: " + builtAssetInfo->path);
            }
            else
            {
                converter->MoveAsset(*builtAssetInfo, *sourceAssetInfo);
                mLog->Out("Moved asset from " + builtAssetInfo->path + " to " + sourceAssetInfo->path);
            }

            // The files of a moved folder leave the tree with it and are built again as new ones
            mBuiltAssetsTree->RemoveAsset(builtAssetInfo);
        }
        else
            mLog->Out("Modified asset: " + sourceAssetInfo->path);

        if (isModified)
            converter->ConvertAsset(*sourceAssetInfo);

        builtAssetInfo->path = sourceAssetInfo->path;
        builtAssetInfo->editTime = sourceAssetInfo->editTime;
        builtAssetInfo->meta = sourceAssetInfo->meta->CloneAsRef<AssetMeta>();

        mModifiedAssets.Add(sourceAssetInfo->meta->ID());

        if (isMoved)
            mBuiltAssetsTree->AddAsset(builtAssetInfo);
    }

    bool AssetsBuilder::IsBuiltByAnotherVersion(IAssetConverter* converter) const
    {
        int version = 0;
        mBuiltAssetsTree->convertersVersions.TryGetValue(converter->GetType().GetName(), version);
        return version != converter->GetVersion();
    }

    void AssetsBuilder::BuildNewAsset(const Ref<AssetInfo>& sourceAssetInfo)
    {
        GetAssetConverter(sourceAssetInfo->meta->GetAssetType())->ConvertAsset(*sourceAssetInfo);

        mModifiedAssets.Add(sourceAssetInfo->meta->ID());

        mLog->Out("New asset: " + sourceAssetInfo->path);

        Ref<AssetInfo> newBuiltAsset = mmake<AssetInfo>();
        newBuiltAsset->path = sourceAssetInfo->path;
        newBuiltAsset->editTime = sourceAssetInfo->editTime;
        newBuiltAsset->meta = sourceAssetInfo->meta->CloneAsRef<AssetMeta>();

        mBuiltAssetsTree->AddAsset(newBuiltAsset);
    }

    void AssetsBuilder::ConvertersPostProcess()
    {
        for (auto it = mAssetConverters.Begin(); it != mAssetConverters.End(); ++it)
            mModifiedAssets.Add(it->second->AssetsPostProcess());

        mModifiedAssets.Add(mStdAssetConverter.AssetsPostProcess());
    }

    void AssetsBuilder::GenerateMeta(const Type& assetType, const String& metaFullPath)
    {
        auto assetTypeSample = (Asset*)assetType.CreateSample();
        auto assetTypeSampleMeta = assetTypeSample->GetMeta();

        DataDocument metaData;
        metaData = assetTypeSampleMeta;
        metaData["Value"]["mId"] = UID();

        metaData.SaveToFile(metaFullPath);

        delete assetTypeSample;
    }

    IAssetConverter* AssetsBuilder::GetAssetConverter(const Type* assetType)
    {
        if (mAssetConverters.ContainsKey(assetType))
            return mAssetConverters[assetType];

        return &mStdAssetConverter;
    }
}
