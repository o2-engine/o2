#pragma once

#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/AssetsTree.h"
#include "o2/Config/PacksConfig.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/String.h"
#include "o2Editor/Actions/SetAssetsPack.h"
#include "o2Editor/Actions/SetPacksSettings.h"

using namespace o2;

namespace Editor
{
    // ------------------------------------------------------------------------------------------------------------------
    // What the Packs window and the pack mark of the Properties show, apart from their widgets: the packs of an assets
    // tree and the build with their counts, sizes, deps and splits, the assets of each, and the actions that change the
    // marks and the packs' settings
    // ------------------------------------------------------------------------------------------------------------------
    class PacksModel
    {
    public:
        // -------------------------------------------
        // A pack, or the build when the name is empty
        // -------------------------------------------
        struct Pack
        {
            String name;           // Pack name; empty - the build
            int    assets = 0;     // Assets in it, folders aside
            int    marks = 0;      // Assets marked with it; for the build the ones marked "build"
            UInt64 sourceSize = 0; // Size of the source files of its assets
            UInt64 builtSize = 0;  // Size of its built files: the ones Packs.json lists for it; for the build the rest of Data
            int    builtFiles = 0; // Count of its built files

            String         title;              // What it is for: its settings', else its split part's
            Vector<String> deps;               // Packs it needs: its settings' and its split rule's
            Vector<String> ownDeps;            // Of them the ones its settings name: they can be taken away
            Vector<String> neededBy;           // Packs needing it
            bool           background = false; // The game downloads it after the start by itself

            String split;      // Data asset it is a part of, empty for a pack of marks
            String splitArray; // Array of the asset it holds items of
            int    from = 0;   // Number of its first item, from 1
            int    to = 0;     // Number of its last item
            int    claims = 0; // Assets its items take into it

            bool operator==(const Pack& other) const { return name == other.name; }
        };

        // How an asset stands in the tree of a pack: marked with it, inside a folder marked with it, taken by the items of
        // a split part, or inside a folder of it but going elsewhere
        enum class RowKind { Marked, Inherited, Claimed, Exception };

        // How the assets of a pack are listed: as the tree of the assets or as a flat list of its files
        enum class RowsView { Tree, List };

        // Order of the assets: by name, folders first, or by size, the biggest first
        enum class RowsSort { Name, Size };

        // ------------------------------
        // An asset in the tree of a pack
        // ------------------------------
        struct Row
        {
            String  path;                      // Asset path
            String  icon;                      // Editor icon of its type
            int     depth = 0;                 // Level in the tree; a root (0) is shown with its whole path
            RowKind kind = RowKind::Inherited; // How it is in the pack
            bool    folder = false;            // Is it a folder
            String  pack;                      // Where an exception goes instead: a pack, empty - the build
            UInt64  sourceSize = 0;            // Size of its source file; of a folder the sum of its assets in the pack

            bool operator==(const Row& other) const { return path == other.path && kind == other.kind; }
        };

        // Kind of an item of the pack mark drop-down: a mark to set, a new pack to name, or the marks of the assets differ
        enum class ChoiceKind { Mark, NewPack, Different };

        // -----------------------------------------
        // An item of the drop-down of the pack mark
        // -----------------------------------------
        struct Choice
        {
            WString    caption;                // Text of the item
            String     mark;                   // Mark it sets: empty - inherit, "build", or a pack
            ChoiceKind kind = ChoiceKind::Mark; // What the item does
        };

        // -------------------------------------------------
        // Items of the drop-down of the pack mark of assets
        // -------------------------------------------------
        struct Choices
        {
            Vector<Choice> items;        // Items in their order
            int            selected = -1; // Item of the marks of the assets
        };

    public:
        // Reads the packs of the tree: the marks of its metas and the settings and splits of the config, the source sizes
        // under its assetsPath, the built sizes of the files under builtDataPath by the Packs.json at packsIndexPath
        void Refresh(const AssetsTree& tree, const String& builtDataPath, const String& packsIndexPath,
                     const PacksConfig& config = PacksConfig());

        // Lists a pack no asset is marked with yet; a refresh drops it from the empty ones once something is marked with it
        void AddEmptyPack(const String& name);

        // Renames a listed pack no asset is marked with
        void RenameEmptyPack(const String& from, const String& to);

        // Unlists a pack no asset is marked with
        void RemoveEmptyPack(const String& name);

        // Returns the packs no asset is marked with, listed by AddEmptyPack
        const Vector<String>& GetEmptyPacks() const;

        // Returns the build, the packs of marks and settings by name, then the parts of the splits in their order
        const Vector<Pack>& GetPacks() const;

        // Returns the settings the packs were read with
        const PacksConfig& GetConfig() const;

        // Returns what is wrong in the packs: deps of unknown packs, loops, splits that failed
        const Vector<String>& GetWarnings() const;

        // Returns the packs the pack needs, theirs too, nearest first
        Vector<String> GetAllDeps(const String& pack) const;

        // Returns why the pack can't need the other one: itself, the build, an unknown pack, a loop; empty when it can
        String CheckDep(const String& pack, const String& dep) const;

        // Returns the pack by name, the build for the empty name; null when there is none
        const Pack* FindPack(const String& name) const;

        // Returns the names of the listed packs, without the build; the split parts too when asked
        Vector<String> GetPackNames(bool withSplits = true) const;

        // Returns the assets of the pack (empty - the build). As a tree: a marked one, everything inside it and the
        // exceptions inside it; as a list: its files with their paths. A filter keeps the rows whose path has it, flat
        Vector<Row> GetRows(const String& pack, const String& filter = String(), RowsView view = RowsView::Tree,
                            RowsSort sort = RowsSort::Name) const;

        // Returns the names of the packs the metas of the tree are marked with, sorted
        static Vector<String> CollectPackNames(const AssetsTree& tree);

        // Returns the action marking the assets: empty - inherit, "build", or a pack; null when nothing changes
        static Ref<SetAssetsPackAction> MakeAssign(const AssetsTree& tree, const Vector<String>& paths, const String& mark);

        // Returns the action moving every mark of a pack to another name; null when nothing is marked with it
        static Ref<SetAssetsPackAction> MakeRename(const AssetsTree& tree, const String& from, const String& to);

        // Returns the action putting every mark of a pack back to inherit; null when nothing is marked with it
        static Ref<SetAssetsPackAction> MakeRemove(const AssetsTree& tree, const String& name);

        // Returns the action renaming the pack: its marks, its settings and the deps naming it; null when nothing changes
        static Ref<IAction> MakeRenamePack(const AssetsTree& tree, const PacksConfig& config, const String& from,
                                           const String& to);

        // Returns the action removing the pack: its marks go back to inherit, its settings and the deps naming it go away
        static Ref<IAction> MakeRemovePack(const AssetsTree& tree, const PacksConfig& config, const String& name);

        // Returns the action setting the title of the pack; null when it is so already
        static Ref<SetPacksSettingsAction> MakeSetTitle(const PacksConfig& config, const String& pack, const String& title);

        // Returns the action making the pack download in the background or on demand; null when it is so already
        static Ref<SetPacksSettingsAction> MakeSetBackground(const PacksConfig& config, const String& pack, bool background);

        // Returns the action making the pack need another one; null when its settings name it already
        static Ref<SetPacksSettingsAction> MakeAddDep(const PacksConfig& config, const String& pack, const String& dep);

        // Returns the action taking a dep of the pack's settings away; null when they don't name it
        static Ref<SetPacksSettingsAction> MakeRemoveDep(const PacksConfig& config, const String& pack, const String& dep);

        // Returns the settings with the pack renamed: its own and every dep naming it
        static PacksConfig RenamedIn(const PacksConfig& config, const String& from, const String& to);

        // Returns the settings without the pack: its own and every dep naming it
        static PacksConfig RemovedFrom(const PacksConfig& config, const String& name);

        // Returns the items of the pack mark drop-down for the assets: Inherit with what it inherits, Build, the packs
        // and New pack; the selected one is their mark, a Different item first when their marks differ
        static Choices GetChoices(const AssetsTree& tree, const Vector<String>& paths, const Vector<String>& packs);

        // Returns why the name can't be a new pack name (the format, a pack listed), empty when it can
        static String CheckPackName(const String& name, const Vector<String>& packs);

        // Returns the name of a unit to show: "Build" for the build, else the pack name
        static String GetUnitCaption(const String& pack);

    protected:
        // -----------------------------------
        // An asset of the tree, in tree order
        // -----------------------------------
        struct Asset
        {
            String path;           // Asset path
            String icon;           // Editor icon of its type
            String mark;           // Its own mark
            String pack;           // Effective pack, empty - the build
            bool   claimed = false; // Is it in its pack because the items of a split part take it
            bool   folder = false; // Is it a folder
            int    parent = -1;    // Index of its folder, -1 at the root
            UInt64 size = 0;       // Size of its source file
        };

        Vector<Asset>     mAssets;     // Assets of the tree, folders before files, by name
        Vector<Pack>      mPacks;      // The build and the packs
        Vector<String>    mEmptyPacks; // Packs listed without marks
        PacksConfig       mConfig;     // Settings the packs were read with
        AssetsPacksLayout mLayout;     // Where the marks, the settings and the splits put every asset

    protected:
        // Returns the pack by name, the build for the empty name; null when there is none
        Pack* FindPackRef(const String& name);

        // Returns the action changing the settings with the caption; null when they stay the same
        static Ref<SetPacksSettingsAction> MakeSettings(const PacksConfig& before, const PacksConfig& after,
                                                        const String& caption);

        // Drops the settings of the pack when they say nothing but its name
        static void DropEmptySettings(PacksConfig& config, const String& pack);
    };
}
// --- META ---

PRE_ENUM_META(Editor::PacksModel::RowKind);

PRE_ENUM_META(Editor::PacksModel::RowsView);

PRE_ENUM_META(Editor::PacksModel::RowsSort);

PRE_ENUM_META(Editor::PacksModel::ChoiceKind);
// --- END META ---
