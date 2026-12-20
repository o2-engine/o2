#include "o2/stdafx.h"
#include "AssetsPacks.h"

#include "o2/Assets/Meta.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Serialization/DataValue.h"

namespace o2
{
    const String AssetsPacks::buildPack = "build";
    const String AssetsPacks::partsSuffix = ".parts";

    namespace
    {
        void WalkBuiltFiles(const String& builtAssetsPath, const Function<void(const String&)>& onFile)
        {
            if (!o2FileSystem.IsFolderExist(builtAssetsPath))
                return;

            FolderInfo root = o2FileSystem.GetFolderInfo(builtAssetsPath);
            root.ClampPathNames();

            Function<void(const FolderInfo&)> walk = [&](const FolderInfo& folder)
            {
                for (auto& file : folder.files)
                    onFile(file.path);

                for (auto& sub : folder.folders)
                    walk(sub);
            };
            walk(root);
        }

        String OwnMark(const AssetsTree& tree, const String& path)
        {
            WeakRef<AssetInfo> found;
            if (tree.allAssetsByPath.TryGetValue(path, found))
            {
                if (auto info = found.Lock(); info && info->meta)
                    return info->meta->GetPack();
            }

            return String();
        }

        String InheritedPack(const AssetsTree& tree, const String& path)
        {
            String current = path;
            while (!current.IsEmpty())
            {
                String mark = OwnMark(tree, current);
                if (!mark.IsEmpty())
                    return mark == AssetsPacks::buildPack ? String() : mark;

                int slash = current.FindLast("/");
                current = slash < 0 ? String() : current.SubStr(0, slash);
            }

            return String();
        }

        // The template with {field} put in from the item, {#} - its number from 1, {#3} - padded to 3 digits; empty when
        // the item has no such field
        String FillTemplate(const String& pattern, const DataValue& item, int number)
        {
            String res;
            int at = 0;
            while (at < pattern.Length())
            {
                int open = pattern.Find("{", at);
                if (open < 0)
                {
                    res += pattern.SubStr(at);
                    break;
                }

                int close = pattern.Find("}", open);
                if (close < 0)
                    return String();

                res += pattern.SubStr(at, open);
                String field = pattern.SubStr(open + 1, close);
                if (field.StartsWith("#"))
                {
                    String digits = (String)number;
                    int width = field.Length() > 1 ? (int)field.SubStr(1) : 0;
                    while (digits.Length() < width)
                        digits = "0" + digits;

                    res += digits;
                    at = close + 1;
                    continue;
                }

                auto value = item.IsObject() ? item.FindMember(field.Data()) : nullptr;
                if (!value || value->IsNull() || value->IsObject() || value->IsArray())
                    return String();

                res += value->IsString() ? String(value->GetString()) : (String)(int)(*value);
                at = close + 1;
            }

            return res;
        }

        String PartNumber(int number, int total)
        {
            String digits = (String)number;
            int width = total >= 100 ? 3 : 2;
            while (digits.Length() < width)
                digits = "0" + digits;

            return digits;
        }

        const AssetsPackInfo* FindPack(const Map<String, AssetsPackInfo>& packs, const String& name)
        {
            return packs.ContainsKey(name) ? &packs.Get(name) : nullptr;
        }

        void AddUnique(Vector<String>& list, const String& value)
        {
            if (!list.Contains(value))
                list.Add(value);
        }

        void WriteIfChanged(const String& path, const String& text, Vector<String>& written)
        {
            if (o2FileSystem.IsFileExist(path) && o2FileSystem.ReadFile(path) == text)
                return;

            o2FileSystem.FolderCreate(o2FileSystem.GetParentPath(path));
            o2FileSystem.WriteFile(path, text);
            written.Add(path);
        }
    }

    bool AssetsPacks::IsValidPackName(const String& name)
    {
        if (name.IsEmpty() || name.Length() > 64 || name == buildPack)
            return false;

        for (int i = 0; i < name.Length(); i++)
        {
            char c = name[i];
            bool letter = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            if (!letter && (i == 0 || (c != '_' && c != '-')))
                return false;
        }

        return true;
    }

    String AssetsPacks::GetEffectivePack(const AssetsTree& tree, const String& path)
    {
        return InheritedPack(tree, path);
    }

    Ref<AssetInfo> AssetsPacks::FindFileOwner(const AssetsTree& tree, const String& relativePath)
    {
        for (int length = relativePath.Length(); length > 0; length--)
        {
            WeakRef<AssetInfo> found;
            if (tree.allAssetsByPath.TryGetValue(relativePath.SubStr(0, length), found))
            {
                if (auto info = found.Lock())
                    return info;
            }
        }

        return nullptr;
    }

    Map<String, Vector<String>> AssetsPacks::CollectPackFiles(const AssetsTree& tree, const String& builtAssetsPath)
    {
        return AssetsPacksLayout().CollectPackFiles(tree, builtAssetsPath);
    }

    String AssetsPacks::MakePacksIndex(const Map<String, Vector<String>>& packFiles)
    {
        return AssetsPacksLayout().MakePacksIndex(packFiles);
    }

    String AssetsPacks::GetPacksIndexPath(const String& builtAssetsTreePath)
    {
        int slash = builtAssetsTreePath.FindLast("/");
        String folder = slash < 0 ? String() : builtAssetsTreePath.SubStr(0, slash + 1);
        String name = builtAssetsTreePath.SubStr(slash + 1);
        if (name.EndsWith(".json"))
            name = name.SubStr(0, name.Length() - 5);

        if (name.EndsWith("Data"))
            name = name.SubStr(0, name.Length() - 4);

        return folder + name + "Packs.json";
    }

    String AssetsPacks::GetProjectSettingsPath(const String& assetsPath)
    {
        String path = assetsPath;
        while (path.EndsWith("/"))
            path = path.SubStr(0, path.Length() - 1);

        int slash = path.FindLast("/");
        return (slash < 0 ? String() : path.SubStr(0, slash + 1)) + "ProjectSettings.json";
    }

    bool AssetsPacks::WritePacksIndex(const AssetsTree& tree, const String& builtAssetsPath, const String& builtAssetsTreePath)
    {
        return AssetsPacksLayout().WritePacksIndex(tree, builtAssetsPath, builtAssetsTreePath);
    }

    AssetsPacksLayout AssetsPacksLayout::Make(const AssetsTree& tree, const PacksConfig& config, const String& sourceAssetsPath)
    {
        AssetsPacksLayout res;

        for (auto& weak : tree.allAssets)
        {
            auto info = weak.Lock();
            if (!info || !info->meta)
                continue;

            const String& mark = info->meta->GetPack();
            if (mark.IsEmpty() || mark == AssetsPacks::buildPack)
                continue;

            auto& pack = res.packs[mark];
            pack.name = mark;
            pack.marked = true;
        }

        for (auto& settings : config.packs)
        {
            if (!AssetsPacks::IsValidPackName(settings.name))
            {
                res.warnings.Add("Pack settings of a wrong name: \"" + settings.name + "\"");
                continue;
            }

            auto& pack = res.packs[settings.name];
            pack.name = settings.name;
            pack.title = settings.title;
            pack.delivery = settings.delivery;
            for (auto& dep : settings.deps)
                AddUnique(pack.deps, dep);
        }

        for (auto& rule : config.splits)
        {
            auto& split = res.splits.Add(AssetsPackSplit());
            split.rule = rule;

            DataDocument doc;
            const DataValue* items = nullptr;
            if (rule.size < 1 || rule.keep < 0)
                split.error = "a part must hold an item at least";
            else if (!AssetsPacks::IsValidPackName(rule.pack + "_01"))
                split.error = "\"" + rule.pack + "\" makes no pack names";
            else if (!tree.allAssetsByPath.ContainsKey(rule.asset))
                split.error = "no asset " + rule.asset;
            else if (!doc.LoadFromFile(sourceAssetsPath + rule.asset) || !doc.IsObject())
                split.error = rule.asset + " is not a JSON object";
            else if (!(items = doc.FindMember(rule.array.Data())) || !items->IsArray())
                split.error = rule.asset + " has no array \"" + rule.array + "\"";

            if (!split.error.IsEmpty())
            {
                res.warnings.Add("Split of " + rule.asset + ": " + split.error);
                continue;
            }

            split.items = items->GetElementsCount();

            Vector<int> starts;
            for (int start = rule.keep; start < split.items; start += rule.size)
                starts.Add(start);

            if (starts.Count() > 1 && split.items - starts.Last() < rule.size/2.0f)
                starts.PopBack();

            Vector<String> kept;
            for (int i = 0; i < Math::Min(rule.keep, split.items); i++)
            {
                for (auto& pattern : rule.assets)
                {
                    String path = FillTemplate(pattern, items->GetElement(i), i + 1);
                    if (!path.IsEmpty())
                        AddUnique(kept, path);
                }
            }

            for (int p = 0; p < starts.Count(); p++)
            {
                auto& part = split.parts.Add(AssetsPackPart());
                part.from = starts[p] + 1;
                int end = p + 1 < starts.Count() ? starts[p + 1] : split.items;
                part.count = end - starts[p];
                part.pack = rule.pack + "_" + PartNumber(p + 1, starts.Count());
                int to = part.from + part.count - 1;

                String title = rule.title.IsEmpty() ? rule.array + " {from}-{to}" : rule.title;
                part.title = title.ReplacedAll("{from}", (String)part.from).ReplacedAll("{to}", (String)to);

                for (auto& dep : rule.deps)
                {
                    if (dep.from <= to && (dep.to <= 0 || dep.to >= part.from))
                    {
                        for (auto& name : dep.packs)
                            AddUnique(part.deps, name);
                    }
                }

                for (int i = starts[p]; i < end; i++)
                {
                    for (auto& pattern : rule.assets)
                    {
                        String path = FillTemplate(pattern, items->GetElement(i), i + 1);
                        if (path.IsEmpty() || kept.Contains(path) || res.claims.ContainsKey(path))
                            continue;

                        if (!tree.allAssetsByPath.ContainsKey(path))
                            continue;

                        res.claims[path] = part.pack;
                        part.assets.Add(path);
                    }
                }

                part.file = rule.asset + AssetsPacks::partsSuffix + "/" + part.pack + ".json";
                res.parts[part.file] = part.pack;

                auto& pack = res.packs[part.pack];
                pack.name = part.pack;
                pack.split = rule.asset;
                if (pack.title.IsEmpty())
                    pack.title = part.title;

                for (auto& dep : part.deps)
                    AddUnique(pack.deps, dep);
            }
        }

        for (auto& [name, pack] : res.packs)
        {
            Vector<String> known;
            for (auto& dep : pack.deps)
            {
                if (dep == name)
                    continue;

                if (!res.packs.ContainsKey(dep))
                {
                    res.warnings.Add("Pack " + name + " needs " + dep + ", which no asset is marked with nor is set");
                    continue;
                }

                known.Add(dep);
            }
            pack.deps = known;
        }

        for (auto& [name, pack] : res.packs)
        {
            Vector<String> stack = { name };
            Function<bool(const String&)> reaches = [&](const String& from) -> bool
            {
                auto info = FindPack(res.packs, from);
                if (!info)
                    return false;

                for (auto& dep : info->deps)
                {
                    if (dep == name)
                        return true;

                    if (stack.Contains(dep))
                        continue;

                    stack.Add(dep);
                    if (reaches(dep))
                        return true;
                }

                return false;
            };

            if (reaches(name))
                res.warnings.Add("Pack " + name + " needs itself through its deps");
        }

        return res;
    }

    String AssetsPacksLayout::GetEffectivePack(const AssetsTree& tree, const String& path) const
    {
        String mark = OwnMark(tree, path);
        if (!mark.IsEmpty())
            return mark == AssetsPacks::buildPack ? String() : mark;

        String claim;
        if (claims.TryGetValue(path, claim))
            return claim;

        return InheritedPack(tree, path);
    }

    Vector<String> AssetsPacksLayout::GetAllDeps(const String& pack) const
    {
        Vector<String> res;
        Vector<String> queue = { pack };
        for (int i = 0; i < queue.Count(); i++)
        {
            auto info = FindPack(packs, queue[i]);
            if (!info)
                continue;

            for (auto& dep : info->deps)
            {
                if (dep != pack && !res.Contains(dep))
                {
                    res.Add(dep);
                    queue.Add(dep);
                }
            }
        }

        return res;
    }

    Map<String, Vector<String>> AssetsPacksLayout::CollectPackFiles(const AssetsTree& tree, const String& builtAssetsPath) const
    {
        Map<String, Vector<String>> res;
        Map<String, String> packByAsset;
        WalkBuiltFiles(builtAssetsPath, [&](const String& file)
        {
            String pack;
            if (!parts.TryGetValue(file, pack))
            {
                auto owner = AssetsPacks::FindFileOwner(tree, file);
                if (!owner)
                    return;

                if (!packByAsset.TryGetValue(owner->path, pack))
                {
                    pack = GetEffectivePack(tree, owner->path);
                    packByAsset[owner->path] = pack;
                }
            }

            if (!pack.IsEmpty())
                res[pack].Add("Data/" + file);
        });

        for (auto& [name, files] : res)
            files.Sort([](const String& a, const String& b) { return a < b; });

        return res;
    }

    String AssetsPacksLayout::MakePacksIndex(const Map<String, Vector<String>>& packFiles) const
    {
        auto quote = [](const String& s)
        {
            String res = "\"";
            for (int i = 0; i < s.Length(); i++)
            {
                char c = s[i];
                if (c == '"' || c == '\\')
                    res += '\\';
                res += c;
            }
            return res + "\"";
        };

        Vector<String> names;
        for (auto& [name, files] : packFiles)
            names.Add(name);

        for (auto& [name, pack] : packs)
            AddUnique(names, name);

        names.Sort([](const String& a, const String& b) { return a < b; });

        String res = "{\n  \"format\": 1,\n  \"packs\": {";
        for (int i = 0; i < names.Count(); i++)
        {
            res += String(i == 0 ? "\n" : ",\n") + "    " + quote(names[i]) + ": {";

            if (auto info = FindPack(packs, names[i]))
            {
                if (!info->title.IsEmpty())
                    res += " \"title\": " + quote(info->title) + ",";

                if (!info->deps.IsEmpty())
                {
                    res += " \"deps\": [";
                    for (int j = 0; j < info->deps.Count(); j++)
                        res += String(j == 0 ? "" : ", ") + quote(info->deps[j]);
                    res += "],";
                }

                if (info->delivery == PackDelivery::Background)
                    res += " \"delivery\": \"background\",";

                if (!info->split.IsEmpty())
                    res += " \"split\": " + quote(info->split) + ",";
            }

            res += " \"files\": [";
            static const Vector<String> none;
            auto& list = packFiles.ContainsKey(names[i]) ? packFiles.Get(names[i]) : none;
            for (int j = 0; j < list.Count(); j++)
                res += String(j == 0 ? "\n" : ",\n") + "      " + quote(list[j]);
            res += list.IsEmpty() ? "] }" : "\n    ] }";
        }
        res += names.IsEmpty() ? "}\n}\n" : "\n  }\n}\n";
        return res;
    }

    Vector<String> AssetsPacksLayout::WriteSplits(const String& sourceAssetsPath, const String& builtAssetsPath) const
    {
        Vector<String> written;
        Map<String, Vector<const AssetsPackSplit*>> byAsset;
        for (auto& split : splits)
        {
            if (split.error.IsEmpty())
                byAsset[split.rule.asset].Add(&split);
        }

        for (auto& [asset, assetSplits] : byAsset)
        {
            DataDocument doc;
            if (!doc.LoadFromFile(sourceAssetsPath + asset))
                continue;

            auto& index = doc.FindMember("packParts") ? doc.GetMember("packParts") : doc.AddMember("packParts");
            index.SetObject();

            Vector<String> partFiles;
            for (auto split : assetSplits)
            {
                auto& items = doc.GetMember(split->rule.array.Data());
                auto& entry = index.AddMember(split->rule.array.Data());
                entry.SetObject();
                entry.AddMember("keep") = split->rule.keep;
                entry.AddMember("size") = split->rule.size;
                auto& list = entry.AddMember("parts");
                list.SetArray();

                for (auto& part : split->parts)
                {
                    DataDocument partDoc;
                    partDoc.SetObject();
                    partDoc.AddMember("pack") = part.pack;
                    partDoc.AddMember("from") = part.from;
                    auto& partItems = partDoc.AddMember("items");
                    partItems.SetArray();

                    for (int i = part.from - 1; i < part.from - 1 + part.count; i++)
                    {
                        auto& item = items.GetElement(i);
                        DataValue copy(item, partDoc);
                        partItems.AddElement(copy);

                        DataValue stub(doc);
                        stub.SetObject();
                        for (auto& field : split->rule.stub)
                        {
                            if (auto value = item.IsObject() ? item.FindMember(field.Data()) : nullptr)
                            {
                                DataValue fieldValue(*value, doc);
                                stub.AddMember(field.Data()) = fieldValue;
                            }
                        }
                        stub.AddMember("pack") = part.pack;
                        item = stub;
                    }

                    WriteIfChanged(builtAssetsPath + part.file, partDoc.SaveAsCompactString(), written);
                    partFiles.Add(part.file);

                    auto& partEntry = list.AddElement();
                    partEntry.SetObject();
                    partEntry.AddMember("pack") = part.pack;
                    partEntry.AddMember("from") = part.from;
                    partEntry.AddMember("count") = part.count;
                }
            }

            WriteIfChanged(builtAssetsPath + asset, doc.SaveAsCompactString(), written);

            String folder = builtAssetsPath + asset + AssetsPacks::partsSuffix;
            if (o2FileSystem.IsFolderExist(folder))
            {
                for (auto& file : o2FileSystem.GetFolderInfo(folder).files)
                {
                    String relative = asset + AssetsPacks::partsSuffix + "/" + o2FileSystem.GetPathWithoutDirectories(file.path);
                    if (!partFiles.Contains(relative))
                        o2FileSystem.FileDelete(builtAssetsPath + relative);
                }
            }
        }

        return written;
    }

    bool AssetsPacksLayout::WritePacksIndex(const AssetsTree& tree, const String& builtAssetsPath, const String& builtAssetsTreePath) const
    {
        String path = AssetsPacks::GetPacksIndexPath(builtAssetsTreePath);
        String text = MakePacksIndex(CollectPackFiles(tree, builtAssetsPath));
        if (o2FileSystem.IsFileExist(path) && o2FileSystem.ReadFile(path) == text)
            return false;

        o2FileSystem.WriteFile(path, text);
        return true;
    }
}
