#include "o2Editor/stdafx.h"
#include "PacksModel.h"

#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/Meta.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/Utils/FileSystem/FileSystem.h"

namespace Editor
{
    namespace
    {
        void CollectFileSizes(const String& rootPath, Map<String, UInt64>& sizes)
        {
            if (!o2FileSystem.IsFolderExist(rootPath))
                return;

            FolderInfo root = o2FileSystem.GetFolderInfo(rootPath);
            root.ClampPathNames();

            Function<void(const FolderInfo&)> walk = [&](const FolderInfo& folder)
            {
                for (auto& file : folder.files)
                    sizes[file.path] = file.size > 0 ? (UInt64)file.size : 0;

                for (auto& sub : folder.folders)
                    walk(sub);
            };
            walk(root);
        }

        String ParentPath(const String& path)
        {
            int slash = path.FindLast("/");
            return slash < 0 ? String() : path.SubStr(0, slash);
        }

        Vector<Ref<AssetInfo>> SortedChildren(const Vector<Ref<AssetInfo>>& infos)
        {
            return infos.FindAll([](const Ref<AssetInfo>& x) { return x && x->meta; })
                .Sorted([](const Ref<AssetInfo>& a, const Ref<AssetInfo>& b)
                        {
                            bool aFolder = a->meta->GetAssetType() == &TypeOf(FolderAsset);
                            bool bFolder = b->meta->GetAssetType() == &TypeOf(FolderAsset);
                            if (aFolder != bFolder)
                                return aFolder;

                            return a->path.ToLowerCase() < b->path.ToLowerCase();
                        });
        }
    }

    void PacksModel::Refresh(const AssetsTree& tree, const String& builtDataPath, const String& packsIndexPath,
                             const PacksConfig& config /*= PacksConfig()*/)
    {
        mAssets.Clear();
        mPacks.Clear();
        mConfig = config;
        mLayout = AssetsPacksLayout::Make(tree, config, tree.assetsPath);

        Map<String, UInt64> sourceSizes;
        CollectFileSizes(tree.assetsPath, sourceSizes);

        Function<void(const Vector<Ref<AssetInfo>>&, int)> walk = [&](const Vector<Ref<AssetInfo>>& infos, int parent)
        {
            for (auto& info : SortedChildren(infos))
            {
                Asset asset;
                asset.path = info->path;
                asset.mark = info->meta->GetPack();
                asset.pack = mLayout.GetEffectivePack(tree, info->path);
                asset.claimed = asset.mark.IsEmpty() && mLayout.claims.ContainsKey(info->path);
                asset.folder = info->meta->GetAssetType() == &TypeOf(FolderAsset);
                asset.icon = info->meta->GetAssetType()->InvokeStatic<String>("GetEditorIcon");
                asset.parent = parent;
                if (!asset.folder)
                    sourceSizes.TryGetValue(info->path, asset.size);

                int index = mAssets.Count();
                mAssets.Add(asset);
                walk(info->GetChildren(), index);
            }
        };
        walk(tree.rootAssets, -1);

        Vector<String> names = CollectPackNames(tree);
        for (auto& [name, info] : mLayout.packs)
        {
            if (info.split.IsEmpty() && !names.Contains(name))
                names.Add(name);
        }

        names.RemoveAll([&](const String& name)
                        {
                            AssetsPackInfo info;
                            return mLayout.packs.TryGetValue(name, info) && !info.split.IsEmpty();
                        });

        mEmptyPacks.RemoveAll([&](const String& name) { return names.Contains(name) || mLayout.packs.ContainsKey(name); });
        names.Add(mEmptyPacks);
        names.Sort([](const String& a, const String& b) { return a < b; });

        mPacks.Add(Pack());
        for (auto& name : names)
        {
            Pack pack;
            pack.name = name;
            mPacks.Add(pack);
        }

        for (auto& split : mLayout.splits)
        {
            for (auto& part : split.parts)
            {
                Pack pack;
                pack.name = part.pack;
                pack.split = split.rule.asset;
                pack.splitArray = split.rule.array;
                pack.from = part.from;
                pack.to = part.from + part.count - 1;
                pack.claims = part.assets.Count();
                mPacks.Add(pack);
            }
        }

        for (auto& pack : mPacks)
        {
            AssetsPackInfo info;
            if (mLayout.packs.TryGetValue(pack.name, info))
            {
                pack.title = info.title;
                pack.deps = info.deps;
                pack.background = info.delivery == PackDelivery::Background;
            }

            if (auto settings = config.Find(pack.name))
                pack.ownDeps = settings->deps.FindAll([&](const String& x) { return pack.deps.Contains(x); });
        }

        for (auto& pack : mPacks)
        {
            for (auto& dep : pack.deps)
            {
                if (auto needed = FindPackRef(dep))
                    needed->neededBy.Add(pack.name);
            }
        }

        for (auto& asset : mAssets)
        {
            if (!asset.folder)
            {
                if (auto pack = FindPackRef(asset.pack))
                {
                    pack->assets++;
                    pack->sourceSize += asset.size;
                }
            }

            if (!asset.mark.IsEmpty())
            {
                if (auto pack = FindPackRef(asset.mark == AssetsPacks::buildPack ? String() : asset.mark))
                    pack->marks++;
            }
        }

        Map<String, String> packByFile;
        DataDocument index;
        if (o2FileSystem.IsFileExist(packsIndexPath) && index.LoadFromFile(packsIndexPath))
        {
            if (auto packs = index.FindMember("packs"))
            {
                for (auto it = packs->BeginMember(); it != packs->EndMember(); ++it)
                {
                    String name = it->name.GetString();
                    if (auto files = it->value.FindMember("files"))
                    {
                        for (auto& file : *files)
                            packByFile[String(file.GetString())] = name;
                    }
                }
            }
        }

        Map<String, UInt64> builtSizes;
        CollectFileSizes(builtDataPath, builtSizes);
        for (auto& [path, size] : builtSizes)
        {
            String packName;
            packByFile.TryGetValue("Data/" + path, packName);

            // A pack of an older Packs.json, renamed or removed since: its files are counted after the rebuild
            if (auto pack = FindPackRef(packName))
            {
                pack->builtSize += size;
                pack->builtFiles++;
            }
        }
    }

    void PacksModel::AddEmptyPack(const String& name)
    {
        if (!mEmptyPacks.Contains(name) && !FindPack(name))
            mEmptyPacks.Add(name);
    }

    void PacksModel::RenameEmptyPack(const String& from, const String& to)
    {
        int idx = mEmptyPacks.IndexOf(from);
        if (idx >= 0)
            mEmptyPacks[idx] = to;
    }

    void PacksModel::RemoveEmptyPack(const String& name)
    {
        mEmptyPacks.Remove(name);
    }

    const Vector<String>& PacksModel::GetEmptyPacks() const
    {
        return mEmptyPacks;
    }

    const Vector<PacksModel::Pack>& PacksModel::GetPacks() const
    {
        return mPacks;
    }

    const PacksConfig& PacksModel::GetConfig() const
    {
        return mConfig;
    }

    const Vector<String>& PacksModel::GetWarnings() const
    {
        return mLayout.warnings;
    }

    Vector<String> PacksModel::GetAllDeps(const String& pack) const
    {
        return mLayout.GetAllDeps(pack);
    }

    String PacksModel::CheckDep(const String& pack, const String& dep) const
    {
        if (dep.IsEmpty() || dep == AssetsPacks::buildPack)
            return "The build is always there";

        if (dep == pack)
            return "A pack can't need itself";

        auto info = FindPack(pack);
        if (!info || pack.IsEmpty())
            return "The build needs no packs";

        if (!FindPack(dep))
            return "No pack " + dep;

        if (info->deps.Contains(dep))
            return pack + " needs " + dep + " already";

        if (GetAllDeps(dep).Contains(pack))
            return dep + " needs " + pack + " already: that would be a loop";

        return String();
    }

    const PacksModel::Pack* PacksModel::FindPack(const String& name) const
    {
        for (auto& pack : mPacks)
        {
            if (pack.name == name)
                return &pack;
        }

        return nullptr;
    }

    PacksModel::Pack* PacksModel::FindPackRef(const String& name)
    {
        for (auto& pack : mPacks)
        {
            if (pack.name == name)
                return &pack;
        }

        return nullptr;
    }

    Vector<String> PacksModel::GetPackNames(bool withSplits /*= true*/) const
    {
        Vector<String> res;
        for (auto& pack : mPacks)
        {
            if (!pack.name.IsEmpty() && (withSplits || pack.split.IsEmpty()))
                res.Add(pack.name);
        }

        for (auto& name : mEmptyPacks)
        {
            if (!res.Contains(name))
                res.Add(name);
        }

        return res;
    }

    Vector<PacksModel::Row> PacksModel::GetRows(const String& pack, const String& filter /*= String()*/,
                                                RowsView view /*= RowsView::Tree*/, RowsSort sort /*= RowsSort::Name*/) const
    {
        struct Item
        {
            Row         row;
            int         parent = -1;
            Vector<int> children;
        };

        Vector<Item> items;
        Vector<int> itemOf;
        itemOf.Resize(mAssets.Count());

        for (int i = 0; i < mAssets.Count(); i++)
        {
            auto& asset = mAssets[i];
            itemOf[i] = -1;

            // The root of the assets is the build: its assets in a pack are exceptions of the build. An exception is
            // shown, the assets inside it are not
            int parentItem = asset.parent >= 0 ? itemOf[asset.parent] : -1;
            bool parentShown = asset.parent >= 0 ? parentItem >= 0 && items[parentItem].row.kind != RowKind::Exception :
                pack.IsEmpty();

            Item item;
            item.row.path = asset.path;
            item.row.icon = asset.icon;
            item.row.folder = asset.folder;
            item.row.sourceSize = asset.size;

            if (asset.pack == pack)
            {
                bool marked = !asset.mark.IsEmpty() && (asset.mark == pack || (pack.IsEmpty() && asset.mark == AssetsPacks::buildPack));
                item.row.kind = marked ? RowKind::Marked : asset.claimed ? RowKind::Claimed : RowKind::Inherited;
                item.parent = parentShown ? parentItem : -1;
            }
            else if (parentShown)
            {
                item.row.kind = RowKind::Exception;
                item.row.pack = asset.pack;
                item.row.sourceSize = 0;
                item.parent = parentItem;
            }
            else
                continue;

            itemOf[i] = items.Count();
            if (item.parent >= 0)
                items[item.parent].children.Add(items.Count());

            items.Add(item);
        }

        for (int i = items.Count() - 1; i >= 0; i--)
        {
            if (items[i].parent >= 0 && items[i].row.kind != RowKind::Exception)
                items[items[i].parent].row.sourceSize += items[i].row.sourceSize;
        }

        auto bySize = [&](int a, int b)
        {
            if (items[a].row.sourceSize != items[b].row.sourceSize)
                return items[a].row.sourceSize > items[b].row.sourceSize;

            return a < b;
        };

        Vector<Row> rows;
        String lowerFilter = filter.ToLowerCase();
        if (!lowerFilter.IsEmpty() || view == RowsView::List)
        {
            Vector<int> flat;
            for (int i = 0; i < items.Count(); i++)
            {
                auto& row = items[i].row;
                if (view == RowsView::List && (row.folder || row.kind == RowKind::Exception))
                    continue;

                if (!lowerFilter.IsEmpty() && !row.path.ToLowerCase().Contains(lowerFilter))
                    continue;

                flat.Add(i);
            }

            if (sort == RowsSort::Size)
                flat.Sort(bySize);
            else if (view == RowsView::List)
                flat.Sort([&](int a, int b) { return items[a].row.path.ToLowerCase() < items[b].row.path.ToLowerCase(); });

            for (int i : flat)
                rows.Add(items[i].row);

            return rows;
        }

        Vector<int> roots;
        for (int i = 0; i < items.Count(); i++)
        {
            if (items[i].parent < 0)
                roots.Add(i);
        }

        Function<void(Vector<int>, int)> add = [&](Vector<int> level, int depth)
        {
            if (sort == RowsSort::Size)
                level.Sort(bySize);

            for (int i : level)
            {
                Row row = items[i].row;
                row.depth = depth;
                rows.Add(row);
                add(items[i].children, depth + 1);
            }
        };
        add(roots, 0);

        return rows;
    }

    Vector<String> PacksModel::CollectPackNames(const AssetsTree& tree)
    {
        Vector<String> names;
        for (auto& weak : tree.allAssets)
        {
            auto info = weak.Lock();
            if (!info || !info->meta)
                continue;

            const String& mark = info->meta->GetPack();
            if (!mark.IsEmpty() && mark != AssetsPacks::buildPack && !names.Contains(mark))
                names.Add(mark);
        }

        names.Sort([](const String& a, const String& b) { return a < b; });
        return names;
    }

    Ref<SetAssetsPackAction> PacksModel::MakeAssign(const AssetsTree& tree, const Vector<String>& paths, const String& mark)
    {
        Vector<SetAssetsPackAction::Change> changes;
        for (auto& path : paths)
        {
            auto info = tree.Find(path);
            if (!info || !info->meta || info->meta->GetPack() == mark)
                continue;

            SetAssetsPackAction::Change change;
            change.id = info->meta->ID();
            change.path = path;
            change.oldPack = info->meta->GetPack();
            change.newPack = mark;
            changes.Add(change);
        }

        if (changes.IsEmpty())
            return nullptr;

        String caption = mark.IsEmpty() ? String("Inherit pack") :
            mark == AssetsPacks::buildPack ? String("Keep in build") : "Assign to pack " + mark;

        return mmake<SetAssetsPackAction>(changes, caption);
    }

    Ref<SetAssetsPackAction> PacksModel::MakeRename(const AssetsTree& tree, const String& from, const String& to)
    {
        Vector<String> paths;
        for (auto& weak : tree.allAssets)
        {
            auto info = weak.Lock();
            if (info && info->meta && info->meta->GetPack() == from)
                paths.Add(info->path);
        }

        auto action = from.IsEmpty() || from == AssetsPacks::buildPack ? nullptr : MakeAssign(tree, paths, to);
        if (action)
            action->caption = "Rename pack " + from + " to " + to;

        return action;
    }

    Ref<SetAssetsPackAction> PacksModel::MakeRemove(const AssetsTree& tree, const String& name)
    {
        auto action = MakeRename(tree, name, String());
        if (action)
            action->caption = "Remove pack " + name;

        return action;
    }

    Ref<IAction> PacksModel::MakeRenamePack(const AssetsTree& tree, const PacksConfig& config, const String& from,
                                            const String& to)
    {
        auto marks = MakeRename(tree, from, to);
        auto settings = MakeSettings(config, RenamedIn(config, from, to), "Rename pack " + from + " to " + to);
        if (!settings)
            return marks;

        settings->marks = marks;
        return settings;
    }

    Ref<IAction> PacksModel::MakeRemovePack(const AssetsTree& tree, const PacksConfig& config, const String& name)
    {
        auto marks = MakeRemove(tree, name);
        auto settings = MakeSettings(config, RemovedFrom(config, name), "Remove pack " + name);
        if (!settings)
            return marks;

        settings->marks = marks;
        return settings;
    }

    Ref<SetPacksSettingsAction> PacksModel::MakeSetTitle(const PacksConfig& config, const String& pack, const String& title)
    {
        PacksConfig after = config;
        after.FindOrAdd(pack).title = title;
        DropEmptySettings(after, pack);
        return MakeSettings(config, after, "Set the title of pack " + pack);
    }

    Ref<SetPacksSettingsAction> PacksModel::MakeSetBackground(const PacksConfig& config, const String& pack, bool background)
    {
        PacksConfig after = config;
        after.FindOrAdd(pack).delivery = background ? PackDelivery::Background : PackDelivery::OnDemand;
        DropEmptySettings(after, pack);
        return MakeSettings(config, after, background ? "Download pack " + pack + " in the background" :
                            "Download pack " + pack + " on demand");
    }

    Ref<SetPacksSettingsAction> PacksModel::MakeAddDep(const PacksConfig& config, const String& pack, const String& dep)
    {
        PacksConfig after = config;
        auto& settings = after.FindOrAdd(pack);
        if (!settings.deps.Contains(dep))
            settings.deps.Add(dep);

        return MakeSettings(config, after, "Pack " + pack + " needs " + dep);
    }

    Ref<SetPacksSettingsAction> PacksModel::MakeRemoveDep(const PacksConfig& config, const String& pack, const String& dep)
    {
        PacksConfig after = config;
        after.FindOrAdd(pack).deps.Remove(dep);
        DropEmptySettings(after, pack);
        return MakeSettings(config, after, "Pack " + pack + " doesn't need " + dep);
    }

    PacksConfig PacksModel::RenamedIn(const PacksConfig& config, const String& from, const String& to)
    {
        PacksConfig res = config;
        auto rename = [&](Vector<String>& names)
        {
            for (auto& name : names)
            {
                if (name == from)
                    name = to;
            }
        };

        for (auto& settings : res.packs)
        {
            if (settings.name == from)
                settings.name = to;

            rename(settings.deps);
        }

        for (auto& split : res.splits)
        {
            for (auto& deps : split.deps)
                rename(deps.packs);
        }

        return res;
    }

    PacksConfig PacksModel::RemovedFrom(const PacksConfig& config, const String& name)
    {
        PacksConfig res = config;
        res.packs.RemoveAll([&](const PackSettings& x) { return x.name == name; });
        for (auto& settings : res.packs)
            settings.deps.Remove(name);

        for (auto& split : res.splits)
        {
            for (auto& deps : split.deps)
                deps.packs.Remove(name);

            split.deps.RemoveAll([](const PackSplitDeps& x) { return x.packs.IsEmpty(); });
        }

        return res;
    }

    Ref<SetPacksSettingsAction> PacksModel::MakeSettings(const PacksConfig& before, const PacksConfig& after,
                                                         const String& caption)
    {
        if (before == after)
            return nullptr;

        return mmake<SetPacksSettingsAction>(before, after, caption);
    }

    void PacksModel::DropEmptySettings(PacksConfig& config, const String& pack)
    {
        config.packs.RemoveAll([&](const PackSettings& x)
                               {
                                   return x.name == pack && x.title.IsEmpty() && x.deps.IsEmpty() &&
                                       x.delivery == PackDelivery::OnDemand;
                               });
    }

    PacksModel::Choices PacksModel::GetChoices(const AssetsTree& tree, const Vector<String>& paths, const Vector<String>& packs)
    {
        Choices res;

        Vector<String> marks;
        String inherited;
        bool sameInherited = true;
        for (auto& path : paths)
        {
            auto info = tree.Find(path);
            if (!info || !info->meta)
                continue;

            String parent = ParentPath(path);
            String parentPack = parent.IsEmpty() ? String() : AssetsPacks::GetEffectivePack(tree, parent);
            if (marks.IsEmpty())
                inherited = parentPack;
            else if (parentPack != inherited)
                sameInherited = false;

            marks.Add(info->meta->GetPack());
        }

        bool sameMarks = !marks.IsEmpty() && marks.All([&](const String& x) { return x == marks[0]; });
        if (!sameMarks)
            res.items.Add({ WString("Different"), String(), ChoiceKind::Different });

        WString inheritCaption = sameInherited ? WString("Inherit (" + GetUnitCaption(inherited) + ")") : WString("Inherit");
        res.items.Add({ inheritCaption, String(), ChoiceKind::Mark });
        res.items.Add({ WString("Build"), AssetsPacks::buildPack, ChoiceKind::Mark });

        Vector<String> names = packs;
        if (sameMarks && !marks[0].IsEmpty() && marks[0] != AssetsPacks::buildPack && !names.Contains(marks[0]))
            names.Add(marks[0]);

        names.Sort([](const String& a, const String& b) { return a < b; });
        for (auto& name : names)
        {
            if (!res.items.Contains([&](const Choice& x) { return x.kind == ChoiceKind::Mark && x.mark == name; }))
                res.items.Add({ WString(name), name, ChoiceKind::Mark });
        }

        res.items.Add({ WString("New pack..."), String(), ChoiceKind::NewPack });

        if (!sameMarks)
            res.selected = 0;
        else
            res.selected = res.items.IndexOf([&](const Choice& x) { return x.kind == ChoiceKind::Mark && x.mark == marks[0]; });

        return res;
    }

    String PacksModel::CheckPackName(const String& name, const Vector<String>& packs)
    {
        if (!AssetsPacks::IsValidPackName(name))
            return "A pack name is up to 64 of a-z, 0-9, _ and -, from a letter or a digit, and not \"build\"";

        if (packs.Contains(name))
            return "Pack " + name + " exists";

        return String();
    }

    String PacksModel::GetUnitCaption(const String& pack)
    {
        return pack.IsEmpty() ? String("Build") : pack;
    }
}
// --- META ---

ENUM_META(Editor::PacksModel::RowKind, Editor__PacksModel__RowKind)
{
    ENUM_ENTRY(Claimed);
    ENUM_ENTRY(Exception);
    ENUM_ENTRY(Inherited);
    ENUM_ENTRY(Marked);
}
END_ENUM_META;

ENUM_META(Editor::PacksModel::RowsView, Editor__PacksModel__RowsView)
{
    ENUM_ENTRY(List);
    ENUM_ENTRY(Tree);
}
END_ENUM_META;

ENUM_META(Editor::PacksModel::RowsSort, Editor__PacksModel__RowsSort)
{
    ENUM_ENTRY(Name);
    ENUM_ENTRY(Size);
}
END_ENUM_META;

ENUM_META(Editor::PacksModel::ChoiceKind, Editor__PacksModel__ChoiceKind)
{
    ENUM_ENTRY(Different);
    ENUM_ENTRY(Mark);
    ENUM_ENTRY(NewPack);
}
END_ENUM_META;
// --- END META ---
