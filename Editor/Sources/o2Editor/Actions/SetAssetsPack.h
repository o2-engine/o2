#pragma once

#include "o2/Assets/AssetsTree.h"
#include "o2/Utils/Serialization/Serializable.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/String.h"
#include "o2Editor/Actions/IAction.h"

using namespace o2;

namespace Editor
{
    // ------------------------------------------------------------------------------------------------------------------
    // Changes the pack marks of assets (o2::AssetsPacks): writes the metas the editor reads and the .meta files, then asks
    // for the assets rebuild, which writes Packs.json again. One action holds a whole assignment, rename or removal
    // ------------------------------------------------------------------------------------------------------------------
    class SetAssetsPackAction: public IAction
    {
    public:
        // ----------------------------------
        // Mark of one asset before and after
        // ----------------------------------
        class Change: public ISerializable
        {
        public:
            UID    id;      // Asset id @SERIALIZABLE
            String path;    // Asset path, used when the id is not found @SERIALIZABLE
            String oldPack; // Mark before: empty - inherit, "build" - the game's package, else a pack @SERIALIZABLE
            String newPack; // Mark after @SERIALIZABLE

            bool operator==(const Change& other) const { return id == other.id && path == other.path; }

            SERIALIZABLE(Change);
        };

    public:
        Vector<Change> changes; // Changed marks @SERIALIZABLE
        String         caption; // Name in the undo list @SERIALIZABLE

        Ref<AssetsTree> tree; // Tree marked, its .meta files under its assetsPath; empty - the editor's assets

    public:
        // Default constructor
        SetAssetsPackAction();

        // Constructor with the changes and the name in the undo list
        SetAssetsPackAction(const Vector<Change>& changes, const String& caption);

        // Returns name of action
        String GetName() const override;

        // Writes the new marks
        void Redo() override;

        // Writes the old marks back
        void Undo() override;

        // Returns a number that changes each time marks are written by any action
        static int GetVersion();

        // Returns the mark of the asset: empty - inherit, "build" or a pack; empty when there is no such asset
        static String GetMark(const AssetsTree& tree, const String& path);

        // Marks the asset: its meta in the tree and its .meta file. Returns false when there is no such asset
        static bool WriteMark(const AssetsTree& tree, const Ref<AssetInfo>& info, const String& mark);

        SERIALIZABLE(SetAssetsPackAction);

    protected:
        // Writes the new or the old marks, then rebuilds the editor's assets
        void Apply(bool newMarks);

        // Returns the tree marked
        const AssetsTree& GetTree() const;
    };
}
// --- META ---

CLASS_BASES_META(Editor::SetAssetsPackAction)
{
    BASE_CLASS(Editor::IAction);
}
END_META;
CLASS_FIELDS_META(Editor::SetAssetsPackAction)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(changes);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(caption);
    FIELD().PUBLIC().NAME(tree);
}
END_META;
CLASS_METHODS_META(Editor::SetAssetsPackAction)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const Vector<Change>&, const String&);
    FUNCTION().PUBLIC().SIGNATURE(String, GetName);
    FUNCTION().PUBLIC().SIGNATURE(void, Redo);
    FUNCTION().PUBLIC().SIGNATURE(void, Undo);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(int, GetVersion);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(String, GetMark, const AssetsTree&, const String&);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(bool, WriteMark, const AssetsTree&, const Ref<AssetInfo>&, const String&);
    FUNCTION().PROTECTED().SIGNATURE(void, Apply, bool);
    FUNCTION().PROTECTED().SIGNATURE(const AssetsTree&, GetTree);
}
END_META;

CLASS_BASES_META(Editor::SetAssetsPackAction::Change)
{
    BASE_CLASS(o2::ISerializable);
}
END_META;
CLASS_FIELDS_META(Editor::SetAssetsPackAction::Change)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(id);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(path);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(oldPack);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(newPack);
}
END_META;
CLASS_METHODS_META(Editor::SetAssetsPackAction::Change)
{
}
END_META;
// --- END META ---
