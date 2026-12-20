#include "o2/stdafx.h"
#include "PacksConfig.h"

#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Serialization/DataValue.h"

namespace o2
{
    bool PackSettings::operator==(const PackSettings& other) const
    {
        return name == other.name && title == other.title && deps == other.deps && delivery == other.delivery;
    }

    bool PackSplitDeps::operator==(const PackSplitDeps& other) const
    {
        return from == other.from && to == other.to && packs == other.packs;
    }

    bool PackSplit::operator==(const PackSplit& other) const
    {
        return asset == other.asset && array == other.array && keep == other.keep && size == other.size &&
            pack == other.pack && stub == other.stub && assets == other.assets && deps == other.deps && title == other.title;
    }

    const PackSettings* PacksConfig::Find(const String& name) const
    {
        for (auto& pack : packs)
        {
            if (pack.name == name)
                return &pack;
        }

        return nullptr;
    }

    PackSettings& PacksConfig::FindOrAdd(const String& name)
    {
        for (auto& pack : packs)
        {
            if (pack.name == name)
                return pack;
        }

        auto& pack = packs.Add(PackSettings());
        pack.name = name;
        return pack;
    }

    PacksConfig PacksConfig::LoadFrom(const String& projectSettingsPath)
    {
        PacksConfig config;
        if (!o2FileSystem.IsFileExist(projectSettingsPath))
            return config;

        DataDocument doc;
        if (!doc.LoadFromFile(projectSettingsPath))
            return config;

        if (auto node = doc.FindMember("packs"))
            node->Get(config);

        return config;
    }

    bool PacksConfig::operator==(const PacksConfig& other) const
    {
        return packs == other.packs && splits == other.splits;
    }
}
// --- META ---

ENUM_META(o2::PackDelivery, o2__PackDelivery)
{
    ENUM_ENTRY(Background);
    ENUM_ENTRY(OnDemand);
}
END_ENUM_META;

DECLARE_CLASS(o2::PackSettings, o2__PackSettings);

DECLARE_CLASS(o2::PackSplitDeps, o2__PackSplitDeps);

DECLARE_CLASS(o2::PackSplit, o2__PackSplit);

DECLARE_CLASS(o2::PacksConfig, o2__PacksConfig);
// --- END META ---
