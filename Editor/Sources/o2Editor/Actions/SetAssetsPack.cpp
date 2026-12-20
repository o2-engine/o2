#include "o2Editor/stdafx.h"
#include "SetAssetsPack.h"

#include "o2/Assets/Assets.h"
#include "o2/Assets/Meta.h"
#include "o2Editor/Actions/AssetsTrash.h"

namespace Editor
{
    namespace
    {
        int gVersion = 0;
    }

    SetAssetsPackAction::SetAssetsPackAction()
    {}

    SetAssetsPackAction::SetAssetsPackAction(const Vector<Change>& changes, const String& caption):
        changes(changes), caption(caption)
    {}

    String SetAssetsPackAction::GetName() const
    {
        return caption.IsEmpty() ? String("Set pack") : caption;
    }

    void SetAssetsPackAction::Redo()
    {
        Apply(true);
    }

    void SetAssetsPackAction::Undo()
    {
        Apply(false);
    }

    int SetAssetsPackAction::GetVersion()
    {
        return gVersion;
    }

    String SetAssetsPackAction::GetMark(const AssetsTree& tree, const String& path)
    {
        auto info = tree.Find(path);
        return info && info->meta ? info->meta->GetPack() : String();
    }

    bool SetAssetsPackAction::WriteMark(const AssetsTree& tree, const Ref<AssetInfo>& info, const String& mark)
    {
        if (!info || !info->meta)
            return false;

        info->meta->SetPack(mark);

        // The file is edited in place: the rest of the meta stays as the editor wrote it
        String metaPath = tree.assetsPath + info->path + ".meta";
        DataDocument data;
        if (data.LoadFromFile(metaPath) && data.IsObject() && data.FindMember("Value"))
        {
            auto& value = data["Value"];
            if (mark.IsEmpty())
            {
                if (value.FindMember("mPack"))
                    value.RemoveMember("mPack");
            }
            else
                value["mPack"] = mark;
        }
        else
            data.Set(info->meta);

        return data.SaveToFile(metaPath);
    }

    void SetAssetsPackAction::Apply(bool newMarks)
    {
        const AssetsTree& target = GetTree();
        for (auto& change : changes)
        {
            auto info = change.id != UID::empty ? target.Find(change.id) : Ref<AssetInfo>();
            if (!info)
                info = target.Find(change.path);

            WriteMark(target, info, newMarks ? change.newPack : change.oldPack);
        }

        gVersion++;

        if (!tree)
            AssetsTrash::NotifyAssetsChanged();
    }

    const AssetsTree& SetAssetsPackAction::GetTree() const
    {
        return tree ? *tree : o2Assets.GetAssetsTree();
    }
}
// --- META ---

DECLARE_CLASS(Editor::SetAssetsPackAction, Editor__SetAssetsPackAction);

DECLARE_CLASS(Editor::SetAssetsPackAction::Change, Editor__SetAssetsPackAction__Change);
// --- END META ---
