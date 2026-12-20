#pragma once

#include "o2/Assets/AssetsTree.h"
#include "o2/Config/PacksConfig.h"
#include "o2/Utils/Types/Containers/Map.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // A part of a split data asset: the items it holds and the pack they go to
    struct AssetsPackPart
    {
        String         pack;
        String         title;
        int            from = 0;  // Number of its first item, from 1
        int            count = 0;
        Vector<String> deps;      // Packs its items need, by the split's rule
        Vector<String> assets;    // Assets its items take into its pack
        String         file;      // Its built file, from the built data folder
    };

    // A data asset split into packs: where its rule cut it
    struct AssetsPackSplit
    {
        PackSplit              rule;
        int                    items = 0; // In its array
        Vector<AssetsPackPart> parts;
        String                 error;     // Why it is not split: no asset, not JSON, no array
    };

    // A pack as the project has it: its marks, its settings and the splits together
    struct AssetsPackInfo
    {
        String         name;
        String         title;
        Vector<String> deps;
        PackDelivery   delivery = PackDelivery::OnDemand;
        String         split;   // The data asset it is a part of, empty for a pack of marks
        bool           marked = false;
    };

    // ------------------------------------------------------------------------------------------------------
    // Packs of assets: parts of the content a game downloads after it is installed (o2libs Packs). An
    // asset's meta marks its pack; a folder's mark holds for everything inside it unless a mark below
    // says otherwise. A data asset split into packs (PackSplit) puts its parts into packs of their own and
    // takes the assets its items name along. Everything unmarked goes into the game's package (the build)
    // ------------------------------------------------------------------------------------------------------
    class AssetsPacks
    {
    public:
        static const String buildPack; // The mark that keeps an asset in the game's package whatever its folders say
        static const String partsSuffix; // Of the folder of a split asset's parts next to its built file

    public:
        // Returns true for a name a pack may have: [a-z0-9][a-z0-9_-]{0,63}, not "build"
        static bool IsValidPackName(const String& name);

        // Returns the pack of the asset at the path by the marks: its own, else the nearest marked folder's above; empty - the build
        static String GetEffectivePack(const AssetsTree& tree, const String& path);

        // Returns the asset a built file belongs to: the one at its path, else the longest asset path it starts with (atlas pages)
        static Ref<AssetInfo> FindFileOwner(const AssetsTree& tree, const String& relativePath);

        // Returns the files of every pack under the built assets folder, as paths from the platform root ("Data/...")
        static Map<String, Vector<String>> CollectPackFiles(const AssetsTree& tree, const String& builtAssetsPath);

        // Returns the text of Packs.json for the pack files
        static String MakePacksIndex(const Map<String, Vector<String>>& packFiles);

        // Returns the path of the packs index next to the built assets tree: Data.json - Packs.json, EditorData.json -
        // EditorPacks.json, so the trees built into one folder keep theirs
        static String GetPacksIndexPath(const String& builtAssetsTreePath);

        // Returns the path of the project's ProjectSettings.json for its assets folder: the folder above it
        static String GetProjectSettingsPath(const String& assetsPath);

        // Writes Packs.json for the built tree and folder when its content changes; returns true when written
        static bool WritePacksIndex(const AssetsTree& tree, const String& builtAssetsPath, const String& builtAssetsTreePath);
    };

    // ------------------------------------------------------------------------------------------------------
    // Where every asset of a project goes: the marks of the metas, the packs' settings and the split data
    // assets together. The assets builder, the editor and the tests make it the same way
    // ------------------------------------------------------------------------------------------------------
    class AssetsPacksLayout
    {
    public:
        Map<String, AssetsPackInfo> packs;    // Every pack: marked, set or split
        Vector<AssetsPackSplit>     splits;
        Map<String, String>         claims;   // Asset path -> the pack of the part whose items name it
        Map<String, String>         parts;    // Built file of a part, from the data folder -> its pack
        Vector<String>              warnings; // Unknown packs among the deps, loops, splits that failed

    public:
        // Makes the layout of the tree: its marks, the config and the source files of its split assets
        static AssetsPacksLayout Make(const AssetsTree& tree, const PacksConfig& config, const String& sourceAssetsPath);

        // Returns the pack of the asset: its own mark, else the part that takes it, else its folders' marks; empty - the build
        String GetEffectivePack(const AssetsTree& tree, const String& path) const;

        // Returns the packs the pack needs, theirs too, nearest first, without itself
        Vector<String> GetAllDeps(const String& pack) const;

        // Returns the files of every pack under the built assets folder, as paths from the platform root ("Data/...")
        Map<String, Vector<String>> CollectPackFiles(const AssetsTree& tree, const String& builtAssetsPath) const;

        // Returns the text of Packs.json: the files of the packs and their deps, delivery and titles
        String MakePacksIndex(const Map<String, Vector<String>>& packFiles) const;

        // Writes the built files of the split assets from their sources: the build's one with the stubs and the
        // parts; removes the parts no rule makes any more. Returns the files written
        Vector<String> WriteSplits(const String& sourceAssetsPath, const String& builtAssetsPath) const;

        // Writes Packs.json when its content changes; returns true when written
        bool WritePacksIndex(const AssetsTree& tree, const String& builtAssetsPath, const String& builtAssetsTreePath) const;
    };
}
