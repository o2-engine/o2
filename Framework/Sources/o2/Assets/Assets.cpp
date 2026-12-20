#include "o2/stdafx.h"
#include "Assets.h"

#include "o2/Assets/Asset.h"
#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/Types/BinaryAsset.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/Config/ProjectConfig.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Jobs/JobSystem.h"
#include "o2/Utils/Serialization/DataValue.h"
#include "o2/EngineSettings.h"

#include <atomic>
#include <chrono>
#include <thread>

namespace o2
{
    // Set true to dump loaded assets tree hierarchy on every reload.
    static constexpr bool kDebugLogAssetsTreeHierarchy = false;

    DECLARE_SINGLETON(Assets);

    Assets::Assets(RefCounter* refCounter):
        Singleton<Assets>(refCounter)
    {
        mReady = true;
        
        mLog = mmake<LogStream>("Assets");
        o2Debug.GetLog()->BindStream(mLog);

        LoadAssetsTree();

        mSpineManager = mmake<SpineManager>();
    }

    Assets::~Assets()
    {
        mReady = false;
        
        mCachedAssets.Clear();
        mCachedAssetsByPath.Clear();
        mCachedAssetsByUID.Clear();
        mAssetsTrees.Clear();
        mMainAssetsTree = nullptr;

        SpineManager::DestroySingleton(mSpineManager);
    }

    String Assets::GetAssetsPath() const
    {
        return ::GetAssetsPath();
    }

    String Assets::GetBuiltAssetsPath() const
    {
        return ::GetBuiltAssetsPath();
    }

    const String& Assets::GetAssetPath(const UID& id) const
    {
        if (auto cached = FindAssetCache(id))
            return cached->GetPath();

        return GetAssetInfo(id).path;
    }

    const UID& Assets::GetAssetId(const String& path) const
    {
        if (auto cached = FindAssetCache(path))
            return cached->GetUID();

        auto& info = GetAssetInfo(path);
        return info.meta ? info.meta->ID() : UID::empty;
    }

    const AssetInfo& Assets::GetAssetInfo(const UID& id) const
    {
        for (auto& tree : mAssetsTrees)
        {
            if (auto res = tree->Find(id))
                return *res;
        }

        return AssetInfo::empty;
    }

    const AssetInfo& Assets::GetAssetInfo(const String& path) const
    {
        for (auto& tree : mAssetsTrees)
        {
            if (auto res = tree->Find(path))
                return *res;
        }

        return AssetInfo::empty;
    }

    const Map<String, const Type*> Assets::GetAssetsExtensionsTypes()
    {
        static Map<String, const Type*> assetTypes;
        if (assetTypes.IsEmpty())
        {
            auto derivedAssetTypes = TypeOf(Asset).GetDerivedTypes();

            for (auto& type : derivedAssetTypes)
            {
                Vector<String> extensions = type->InvokeStatic<Vector<String>>("GetFileExtensions");

                for (const auto& ext : extensions)
                {
                    if (assetTypes.ContainsKey(ext))
                    {
                        o2Debug.LogWarning("Assets extensions duplicating: " + ext + ", at " + assetTypes[ext]->GetName() +
                                           " and " + type->GetName());
                        continue;
                    }

                    assetTypes.Add(ext, type);
                }
            }
        }

        return assetTypes;
    }

    const Type* Assets::GetStdAssetType()
    {
        return &TypeOf(BinaryAsset);
    }

    const Type* Assets::GetAssetTypeByExtension(const String& extension)
    {
        if (GetAssetsExtensionsTypes().ContainsKey(extension))
            return GetAssetsExtensionsTypes().Get(extension);

        return GetStdAssetType();
    }

    AssetRef<Asset> Assets::GetAssetRef(const String& path)
    {
        auto cached = FindAssetCache(path);

        if (!cached)
        {
            auto& assetInfo = GetAssetInfo(path);
            if (!assetInfo.IsValid() || IsPendingPath(assetInfo.path))
                return AssetRef<Asset>();

            auto type = assetInfo.meta->GetAssetType();
            auto asset = DynamicCast<Asset>(type->CreateSampleRef());
            asset->Load(assetInfo);

            cached = FindAssetCache(asset->GetUID());
        }

        return cached;
    }

    AssetRef<Asset> Assets::GetAssetRef(const UID& id)
    {
        auto cached = FindAssetCache(id);

        if (!cached)
        {
            auto& assetInfo = GetAssetInfo(id);
            if (!assetInfo.IsValid())
            {
                o2Debug.LogError("Can't load asset by id - " + (String)id);
                return AssetRef<Asset>();
            }

            if (IsPendingPath(assetInfo.path))
                return AssetRef<Asset>();

            auto asset = DynamicCast<Asset>(assetInfo.meta->GetAssetType()->CreateSampleRef());
            asset->Load(assetInfo);

            cached = FindAssetCache(id);
        }

        return cached;
    }

    bool Assets::IsAssetPending(const UID& id) const
    {
        auto& info = GetAssetInfo(id);
        return info.IsValid() && IsPendingPath(info.path);
    }

    bool Assets::IsAssetPending(const String& path) const
    {
        auto& info = GetAssetInfo(path);
        return info.IsValid() && IsPendingPath(info.path);
    }

    void Assets::OnContentChanged()
    {
        mContentVersion++;
        mPackFilesRead = false;
    }

    int Assets::GetContentVersion() const
    {
        return mContentVersion;
    }

    bool Assets::IsPendingPath(const String& path) const
    {
        if (!mPackFilesRead)
        {
            mPackFilesRead = true;
            mPackFiles.Clear();

            String indexPath = AssetsPacks::GetPacksIndexPath(::GetBuiltAssetsTreePath());
            DataDocument index;
            if (o2FileSystem.IsFileExist(indexPath) && index.LoadFromFile(indexPath))
            {
                if (auto packs = index.FindMember("packs"); packs && packs->IsObject())
                {
                    for (auto it = packs->BeginMember(); it != packs->EndMember(); ++it)
                    {
                        if (auto files = it->value.FindMember("files"); files && files->IsArray())
                        {
                            for (auto& file : *files)
                            {
                                String name = file;
                                if (name.StartsWith("Data/"))
                                    mPackFiles.Add(name.SubStr(5));
                            }
                        }
                    }
                }
            }

            mPackFiles.Sort([](const String& a, const String& b) { return a < b; });
        }

        if (mPackFiles.IsEmpty() || path.IsEmpty())
            return false;

        int low = 0, high = mPackFiles.Count();
        while (low < high)
        {
            int middle = (low + high)/2;
            if (mPackFiles[middle] < path)
                low = middle + 1;
            else
                high = middle;
        }

        for (int i = low; i < mPackFiles.Count() && mPackFiles[i].StartsWith(path); i++)
        {
            if (mPackFiles[i].SubStr(path.Length()).StartsWith(AssetsPacks::partsSuffix + "/"))
                continue;

            return !o2FileSystem.IsFileExist(GetBuiltAssetsPath() + mPackFiles[i]);
        }

        return false;
    }

    bool Assets::IsAssetExist(const String& path) const
    {
        return GetAssetInfo(path).meta->ID() != UID::empty;
    }

    bool Assets::IsAssetExist(const UID& id) const
    {
        return GetAssetInfo(id).meta->ID() != UID::empty;
    }

    bool Assets::RemoveAsset(const AssetRef<Asset>& asset)
    {
        return RemoveAsset(asset->GetUID());
    }

    bool Assets::RemoveAsset(const String& path)
    {
        return RemoveAsset(GetAssetInfo(path));
    }

    bool Assets::RemoveAsset(const UID& id)
    {
        return RemoveAsset(GetAssetInfo(id));
    }

    bool Assets::RemoveAsset(const AssetInfo& info)
    {
        if (info.meta == nullptr)
        {
            mLog->Error("Can't remove asset '" + info.path + "' - asset isn't exist");
            return false;
        }

        o2FileSystem.FileDelete(GetAssetsPath() + info.path + ".meta");

        if (info.meta->GetAssetType() == &TypeOf(FolderAsset))
            o2FileSystem.FolderRemove(GetAssetsPath() + info.path);
        else
            o2FileSystem.FileDelete(GetAssetsPath() + info.path);

        return true;
    }

    bool Assets::CopyAsset(const AssetRef<Asset>& asset, const String& dest)
    {
        return CopyAsset(asset->GetUID(), dest);
    }

    bool Assets::CopyAsset(const String& path, const String& dest)
    {
        return CopyAsset(GetAssetInfo(path), dest);
    }

    bool Assets::CopyAsset(const UID& id, const String& dest)
    {
        return CopyAsset(GetAssetInfo(id), dest);
    }

    bool Assets::CopyAsset(const AssetInfo& info, const String& dest)
    {
        if (info.meta == nullptr)
        {
            mLog->Error("Can't copy asset '" + info.path + "' - asset isn't exist");
            return false;
        }

        if (IsAssetExist(dest) != 0)
        {
            mLog->Error("Can't copy asset '" + info.path + "' to new path '" + dest + "' - another asset exist in target path");
            return false;
        }

        if (info.meta->GetAssetType() == &TypeOf(FolderAsset))
        {
            o2FileSystem.FolderCreate(GetAssetsPath() + dest);
            AssetRef<FolderAsset> folderAsset(info.path);

            for (auto& inInfo : folderAsset->GetChildrenAssets())
                CopyAsset(inInfo, dest + o2FileSystem.GetPathWithoutDirectories(inInfo->GetPath()));
        }
        else o2FileSystem.FileCopy(GetAssetsPath() + info.path, GetAssetsPath() + dest);

        return true;
    }

    bool Assets::MoveAsset(const AssetRef<Asset>& asset, const String& newPath)
    {
        return MoveAsset(asset->GetUID(), newPath);
    }

    bool Assets::MoveAsset(const String& path, const String& newPath)
    {
        return MoveAsset(GetAssetInfo(path), newPath);
    }

    bool Assets::MoveAsset(const UID& id, const String& newPath)
    {
        return MoveAsset(GetAssetInfo(id), newPath);
    }

    bool Assets::MoveAsset(const AssetInfo& info, const String& newPath)
    {
        if (info.meta == nullptr)
        {
            mLog->Error("Can't remove asset '" + info.path + "' - asset isn't exist");
            return false;
        }

        if (GetAssetId(newPath) != UID::empty)
        {
            mLog->Error("Can't remove asset '" + info.path + "' to '" + newPath + "' - another asset exist in target path");
            return false;
        }

        o2FileSystem.FileMove(GetAssetsPath() + info.path + ".meta", GetAssetsPath() + newPath + ".meta");

        if (info.meta->GetAssetType() == &TypeOf(FolderAsset))
            o2FileSystem.FileMove(GetAssetsPath() + info.path, GetAssetsPath() + newPath);
        else
            o2FileSystem.FileMove(GetAssetsPath() + info.path, GetAssetsPath() + newPath);

        return true;
    }

    bool Assets::MoveAssets(const Vector<UID>& assets, const String& destPath)
    {
        bool res = true;
        for (auto& id : assets)
        {
            auto& info = GetAssetInfo(id);
            if (!o2Assets.MoveAsset(id, destPath + "/" + o2FileSystem.GetPathWithoutDirectories(info.path)))
                res = false;
        }

        return res;
    }

    bool Assets::RenameAsset(const AssetRef<Asset>& asset, const String& newName)
    {
        return RenameAsset(GetAssetInfo(asset->GetUID()), newName);
    }

    bool Assets::RenameAsset(const String& path, const String& newName)
    {
        return RenameAsset(GetAssetInfo(path), newName);
    }

    bool Assets::RenameAsset(const UID& id, const String& newName)
    {
        return RenameAsset(GetAssetInfo(id), newName);
    }

    bool Assets::RenameAsset(const AssetInfo& info, const String& newName)
    {
        if (info.meta == nullptr)
        {
            mLog->Error("Can't rename asset by path (" + info.path + ") - asset isn't exist");
            return false;
        }

        String parentFolder = o2FileSystem.GetParentPath(info.path);
        String newFullName = parentFolder + "/" + newName;

        if (GetAssetId(newFullName) != UID::empty)
        {
            mLog->Error("Can't rename asset by path (" + info.path + ") \nto (" + newName + ")\n - another asset exist in target path");
            return false;
        }

        o2FileSystem.Rename(GetAssetsPath() + info.path + ".meta", GetAssetsPath() + newFullName + ".meta");
        o2FileSystem.Rename(GetAssetsPath() + info.path, GetAssetsPath() + newFullName);

        return true;
    }

    const Vector<Ref<AssetsTree>>& Assets::GetAssetsTrees() const
    {
        return mAssetsTrees;
    }

    const AssetsTree& Assets::GetAssetsTree() const
    {
        return *mMainAssetsTree;
    }

    const Vector<AssetRef<Asset>>& Assets::GetCachedAssets() const
    {
        return mCachedAssets;
    }

    String Assets::MakeUniqueAssetName(const String& path)
    {
        if (!IsAssetExist(path))
            return path;

        String extension = o2FileSystem.GetFileExtension(path);
        String withoutExtension = o2FileSystem.GetFileNameWithoutExtension(path);

        if (withoutExtension.EndsWith("copy"))
        {
            if (extension.IsEmpty())
                return MakeUniqueAssetName(withoutExtension.SubStr(0, withoutExtension.FindLast("copy")) + "copy 1");
            else
                return MakeUniqueAssetName(withoutExtension.SubStr(0, withoutExtension.FindLast("copy")) + "copy 1." + extension);
        }

        int copyPos = withoutExtension.FindLast("copy");
        if (copyPos >= 0)
        {
            String end = withoutExtension.SubStr(copyPos + 4).Trimed(" ");
            int endNum = (int)end;

            if (endNum > 0)
            {
                if (extension.IsEmpty())
                    return MakeUniqueAssetName(withoutExtension.SubStr(0, copyPos) + "copy " + (String)(endNum + 1));
                else
                    return MakeUniqueAssetName(withoutExtension.SubStr(0, copyPos) + "copy " + (String)(endNum + 1) + "." + extension);
            }
        }

        if (extension.IsEmpty())
            return MakeUniqueAssetName(path + " copy");

        return MakeUniqueAssetName(withoutExtension + " copy." + extension);
    }

    void Assets::LoadAssetsTree()
    {
        PROFILE_SAMPLE_FUNC();

        mAssetsTrees.Clear();

        mMainAssetsTree = mmake<AssetsTree>();
        auto editorAssetsTree = mmake<AssetsTree>();

        editorAssetsTree->DeserializeFromString(o2FileSystem.ReadFile(::GetEditorBuiltAssetsTreePath()));

        {
            String _mainData = o2FileSystem.ReadFile(::GetBuiltAssetsTreePath());
            DataDocument _doc;
            _doc.LoadFromData(_mainData);
            mMainAssetsTree->Deserialize(_doc);
        }

        mMainAssetsTree->assetsPath = ::GetAssetsPath();
        mMainAssetsTree->builtAssetsPath = ::GetBuiltAssetsPath();

        mAssetsTrees.Add(mMainAssetsTree);
        mAssetsTrees.Add(editorAssetsTree);
    }

    void Assets::CheckAssetsUnload()
    {
        return;

        const bool checkDuplications = false;
        if (checkDuplications)
        {
            for (int i = 0; i < mCachedAssets.Count(); i++)
            {
                auto cache = mCachedAssets[i];
                for (int j = i + 1; j < mCachedAssets.Count(); j++)
                {
                    auto otherCache = mCachedAssets[j];

                    if (!cache->GetPath().IsEmpty() && cache->GetPath() == otherCache->GetPath())
                        o2Debug.LogError("Duplicate asset path \"" + cache->GetPath() + "\"");

                    if (cache->GetUID() == otherCache->GetUID())
                        o2Debug.LogError("Duplicate asset UID \"" + cache->GetPath() + "\" - " + cache->GetUID().ToString());

                    if (cache == otherCache)
                        o2Debug.LogError("Duplicate asset cache");
                }
            }
        }

//         auto cachedAssets = mCachedAssets;
//         for (auto& cached : cachedAssets)
//         {
//             if (cached->referencesCount <= 0)
//                 delete cached->asset;
//         }
    }

    AssetRef<Asset> Assets::FindAssetCache(const String& path) const
    {
        AssetRef<Asset> res;
        mCachedAssetsByPath.TryGetValue(path, res);
        return res;
    }

    AssetRef<Asset> Assets::FindAssetCache(const UID& id) const
    {
        AssetRef<Asset> res;
        mCachedAssetsByUID.TryGetValue(id, res);
        return res;
    }

    void Assets::ClearAssetsCache()
    {
        mCachedAssets.Clear();
        mCachedAssetsByPath.Clear();
        mCachedAssetsByUID.Clear();
        mAssetsTrees.Clear();
    }

    AssetRef<Asset> Assets::AddAssetCache(Asset* asset)
    {
        if (!mReady)
            return nullptr;
        
        AssetRef<Asset> assetRef(asset);
        mCachedAssets.Add(assetRef);

        if constexpr (IS_EDITOR)
        {
            if (mCachedAssetsByUID.ContainsKey(asset->GetUID()))
                mLog->Error("Duplicated asset cache id: " + (String)asset->GetUID() + " - \"" + asset->GetPath() + "\"");

            if (!asset->GetPath().IsEmpty() && mCachedAssetsByPath.ContainsKey(asset->GetPath()))
                mLog->Error("Duplicated asset cache path: \"" + asset->GetPath() + "\"");
        }

        mCachedAssetsByPath[asset->GetPath()] = assetRef;
        mCachedAssetsByUID[asset->GetUID()] = assetRef;

        return assetRef;
    }

    void Assets::RemoveAssetCache(Asset* asset)
    {
        if (!mReady)
            return;
        
        auto fnd = mCachedAssetsByUID.find(asset->GetUID());
        if (fnd != mCachedAssetsByUID.end())
            mCachedAssetsByUID.erase(fnd);

        auto fnd2 = mCachedAssetsByPath.find(asset->GetPath());
        if (fnd2 != mCachedAssetsByPath.end())
            mCachedAssetsByPath.erase(fnd2);

        mCachedAssets.RemoveFirst([=](const AssetRef<Asset>& x) { return x == asset; });
    }

    AssetRef<Asset> Assets::UpdateAssetCache(Asset* asset, const String& oldPath, const UID& oldUID)
    {
        if (!mReady)
            return nullptr;
        
        AssetRef<Asset> cached;

        auto fnd = mCachedAssetsByUID.find(oldUID);
        if (fnd != mCachedAssetsByUID.end())
        {
            cached = fnd->second;
            mCachedAssetsByUID.erase(fnd);
        }

        auto fnd2 = mCachedAssetsByPath.find(oldPath);
        if (fnd2 != mCachedAssetsByPath.end())
        {
            mCachedAssetsByPath.erase(fnd2);
        }

        if (cached)
        {
            if (mCachedAssetsByUID.ContainsKey(asset->GetUID()))
                mLog->Error("Duplicated asset cache id: " + (String)asset->GetUID() + " - \"" + asset->GetPath() + "\"");

            mCachedAssetsByUID[asset->GetUID()] = cached;
            mCachedAssetsByPath[asset->GetPath()] = cached;
        }
        else
        {
            o2Debug.LogError("Can't find asset cache: " + (String)asset->GetUID() + " - \"" + asset->GetPath() + "\"");
        }

        return cached;
    }

#if IS_EDITOR
#if !PLATFORM_WASM
    static String AssetsBuilderCommand(const Assets& assets, bool resetCache)
    {
#if PLATFORM_WINDOWS
        String assetsBuilderPath = "AssetsBuilder.exe";
        String platform = "Windows";
#elif PLATFORM_LINUX
        String assetsBuilderPath = "./AssetsBuilder";
        String platform = "Linux";
#elif PLATFORM_MAC
        String assetsBuilderPath = "./AssetsBuilder";
        String platform = "Mac";
#endif

        auto quote = [](const String& s) { return String("\"") + s + "\""; };

        String command = assetsBuilderPath +
            " -platform " + platform +
            " -source " + quote(assets.GetAssetsPath()) +
            " -target " + quote(assets.GetBuiltAssetsPath()) +
            " -target-tree " + quote(::GetBuiltAssetsTreePath()) +
            " -compressor-config " + quote(String(GetEditorAssetsPath()) + "../../CompressToolsConfig.json");

        if (resetCache)
            command += " -forcible true";

        return command;
    }

    static std::atomic<bool> gBuilderRunning { false }; // A background builder process runs
    static bool gBackgroundRebuild = false;             // A background rebuild is not applied yet (main thread)
    static bool gBackgroundRebuildAgain = false;        // Asked again meanwhile
    static bool gBackgroundRebuildReset = false;        // The next pass resets the cache
#endif

    void Assets::RebuildAssets(bool resetCache /*= false*/)
    {
#if PLATFORM_WASM
        // The builder runs in-process over MEMFS (implemented next to the web
        // editor entry point, so the framework doesn't depend on AssetsBuildTool)
        extern void o2_WasmRebuildAssets(bool forcible);
        o2_WasmRebuildAssets(resetCache);
#else
        // One builder at a time over the same folders
        while (gBuilderRunning.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(2));

        int res = system(AssetsBuilderCommand(*this, resetCache).Data());
        if (res != 0)
            o2Debug.LogError("AssetsBuilder failed with exit code " + (String)res);
#endif

        auto changedAssetsUIDs = ReloadAssetsTree();

        onAssetsRebuilt(changedAssetsUIDs);
    }

    void Assets::RebuildAssetsInBackground(bool resetCache /*= false*/)
    {
#if PLATFORM_WASM
        RebuildAssets(resetCache);
#else
        if (gBackgroundRebuild)
        {
            gBackgroundRebuildAgain = true;
            gBackgroundRebuildReset |= resetCache;
            return;
        }

        gBackgroundRebuild = true;
        gBuilderRunning = true;
        String command = AssetsBuilderCommand(*this, resetCache);
        o2Jobs.Schedule([command]()
        {
            int res = system(command.Data());
            gBuilderRunning = false;

            o2Jobs.Schedule([res]()
            {
                gBackgroundRebuild = false;
                if (!Assets::IsSingletonInitialzed())
                    return;

                if (res != 0)
                    o2Debug.LogError("AssetsBuilder failed with exit code " + (String)res);

                auto changedAssetsUIDs = o2Assets.ReloadAssetsTree();
                o2Assets.onAssetsRebuilt(changedAssetsUIDs);

                if (gBackgroundRebuildAgain)
                {
                    gBackgroundRebuildAgain = false;
                    bool reset = gBackgroundRebuildReset;
                    gBackgroundRebuildReset = false;
                    o2Assets.RebuildAssetsInBackground(reset);
                }
            }, JobPriority::Normal, JobThread::Main);
        }, JobPriority::Low, JobThread::Any);
#endif
    }

    bool Assets::IsRebuildingAssets() const
    {
#if PLATFORM_WASM
        return false;
#else
        return gBackgroundRebuild;
#endif
    }
#endif

    void Assets::ForgetCachedAssets(const Vector<UID>& ids)
    {
        for (auto& id : ids)
        {
            AssetRef<Asset> cached;
            if (mCachedAssetsByUID.TryGetValue(id, cached) && cached)
                RemoveAssetCache(cached.Get());
        }
    }

    bool Assets::IsAssetCached(const UID& id) const
    {
        return mCachedAssetsByUID.ContainsKey(id);
    }

    void Assets::RefreshCachedAssetsInfo(const Ref<AssetsTree>& tree)
    {
        if (!tree)
            return;

        auto cachedSnapshot = mCachedAssets;
        for (auto& cached : cachedSnapshot)
        {
            if (!cached)
                continue;

            WeakRef<AssetInfo> currentWeak;
            if (!tree->allAssetsByUID.TryGetValue(cached->GetUID(), currentWeak))
                continue;

            auto currentInfo = currentWeak.Lock();
            if (!currentInfo)
                continue;

            String oldPath = cached->mInfo.path;
            cached->mInfo = *currentInfo;

            if (oldPath != cached->mInfo.path)
            {
                mCachedAssetsByPath.Remove(oldPath);
                mCachedAssetsByPath[cached->mInfo.path] = cached;
            }
        }
    }

    Vector<UID> Assets::ReloadAssetsTree()
    {
        Ref<AssetsTree> newBuiltAssetsTree = mmake<AssetsTree>();
        newBuiltAssetsTree->DeserializeFromString(o2FileSystem.ReadFile(::GetBuiltAssetsTreePath()));

        Vector<UID> changedAssetsUIDs;

        Function<void(Ref<AssetInfo> oldParent, Vector<Ref<AssetInfo>>& oldInfos, Ref<AssetInfo> newParent, Vector<Ref<AssetInfo>>& newInfos)> processFolder =
            [&processFolder, this, &changedAssetsUIDs]
        (Ref<AssetInfo> oldParent, Vector<Ref<AssetInfo>>& oldInfos, Ref<AssetInfo> newParent, Vector<Ref<AssetInfo>>& newInfos)
        {
            auto oldInfosCopy = oldInfos;
            oldInfos.Clear();

            auto copyNewInfos = newInfos;
            for (auto& newAssetInfo : copyNewInfos)
            {
                if (!newAssetInfo->meta)
                {
                    o2Debug.LogWarning("Built asset without meta skipped: " + newAssetInfo->path);
                    newInfos.Remove(newAssetInfo);
                    continue;
                }

                Ref<AssetInfo> oldAssetInfo = mMainAssetsTree->allAssetsByUID[newAssetInfo->meta->ID()].Lock();

                if (oldAssetInfo)
                {
                    oldInfos.Add(oldAssetInfo);
                    if (oldParent)
                        oldAssetInfo->parent = Ref(oldParent);

                    if (newAssetInfo->editTime != oldAssetInfo->editTime || !newAssetInfo->meta->IsEqual(oldAssetInfo->meta.Get()))
                        changedAssetsUIDs.Add(newAssetInfo->meta->ID());

                    oldAssetInfo->path = newAssetInfo->path;

                    oldInfosCopy.Remove(oldAssetInfo);
                }
                else
                {
                    AssetRef<Asset> cachedAsset;
                    if (mCachedAssetsByUID.TryGetValue(newAssetInfo->meta->ID(), cachedAsset))
                    {
                        oldAssetInfo = cachedAsset->mInfo.CloneAsRef<AssetInfo>();
                        oldAssetInfo->RemoveAllChildren();
                        oldAssetInfo->path = newAssetInfo->path;
                    }
                    else
                    {
                        oldAssetInfo = newAssetInfo;
                        newInfos.Remove(newAssetInfo);
                    }

                    changedAssetsUIDs.Add(newAssetInfo->meta->ID());

                    oldInfos.Add(oldAssetInfo);
                    if (oldParent)
                        oldAssetInfo->parent = Ref(oldParent);
                }

                if (newAssetInfo->meta->GetAssetType() == &TypeOf(FolderAsset))
                {
                    // A new folder taken over as it is would be both lists at once, and clearing one would drop its children
                    if (oldAssetInfo == newAssetInfo)
                    {
                        auto newChildren = newAssetInfo->mChildren;
                        processFolder(oldAssetInfo, oldAssetInfo->mChildren, newAssetInfo, newChildren);
                    }
                    else
                        processFolder(oldAssetInfo, oldAssetInfo->mChildren, newAssetInfo, newAssetInfo->mChildren);
                }
            }
        };

        processFolder(nullptr, mMainAssetsTree->rootAssets, nullptr, newBuiltAssetsTree->rootAssets);

        auto oldAllAssets = mMainAssetsTree->allAssets;
        mMainAssetsTree->allAssets.Clear();
        mMainAssetsTree->allAssetsByPath.Clear();
        mMainAssetsTree->allAssetsByUID.Clear();

        for (auto& asset : mMainAssetsTree->rootAssets)
            asset->SetTree(mMainAssetsTree);

        for (auto& info : oldAllAssets)
        {
            auto infoRef = info.Lock();
            if (!infoRef)
                continue;

            if (!mMainAssetsTree->allAssetsByUID.ContainsKey(infoRef->meta->ID()))
            {
                changedAssetsUIDs.Add(infoRef->meta->ID());

                infoRef->mChildren.Clear();
                infoRef->parent = nullptr;
            }
        }

        RefreshCachedAssetsInfo(mMainAssetsTree);

        if constexpr (kDebugLogAssetsTreeHierarchy)
        {
            o2Debug.Log("Assets tree hierarchy (" + (String)mMainAssetsTree->rootAssets.Count() + " root nodes, " +
                        (String)mMainAssetsTree->allAssetsByUID.Count() + " total):");

            Function<void(const Ref<AssetInfo>&, int)> dumpNode =
                [&dumpNode](const Ref<AssetInfo>& node, int depth)
            {
                if (!node)
                    return;

                String indent;
                for (int i = 0; i < depth; i++)
                    indent += "  ";

                String typeName = node->meta ? node->meta->GetAssetType()->GetName() : String("<no meta>");
                String uid = node->meta ? (String)node->meta->ID() : String("<no id>");
                o2Debug.Log(indent + "- " + node->path + "  [" + typeName + ", " + uid + "]");

                for (auto& child : node->mChildren)
                    dumpNode(child, depth + 1);
            };

            for (auto& root : mMainAssetsTree->rootAssets)
                dumpNode(root, 0);
        }

        return changedAssetsUIDs;
    }
}
