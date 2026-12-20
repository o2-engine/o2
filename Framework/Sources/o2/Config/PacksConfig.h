#pragma once
#include "o2/Utils/Serialization/Serializable.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // When a game downloads a pack: when it asks for it, or right after it starts, in the background
    enum class PackDelivery { OnDemand, Background };

    // ---------------------------------------------------------------------------------------------------
    // Settings of a pack of assets (o2::AssetsPacks): what it is for, the packs it needs and when the game
    // downloads it. Which assets are in it is said by the marks of their metas
    // ---------------------------------------------------------------------------------------------------
    class PackSettings: public ISerializable
    {
    public:
        String         name;                              // @SERIALIZABLE
        String         title;                             // What is in it, for people: the editor and the portal show it @SERIALIZABLE
        Vector<String> deps;                              // Packs its assets need: the game takes them with it, it is ready only when they are @SERIALIZABLE
        PackDelivery   delivery = PackDelivery::OnDemand; // @SERIALIZABLE

        bool operator==(const PackSettings& other) const;

        SERIALIZABLE(PackSettings);
    };

    // The packs the parts of a split need from an item on
    class PackSplitDeps: public ISerializable
    {
    public:
        int            from = 1; // Number of the first item that needs the packs, from 1 @SERIALIZABLE
        int            to = 0;   // Number of the last one; 0 - up to the end @SERIALIZABLE
        Vector<String> packs;    // @SERIALIZABLE

        bool operator==(const PackSplitDeps& other) const;

        SERIALIZABLE(PackSplitDeps);
    };

    // ---------------------------------------------------------------------------------------------------
    // A JSON data asset split into packs by the assets builder: the items of its top-level array past the
    // first `keep` go in parts of `size` items into the packs <pack>_01, <pack>_02...; in the build such
    // an item keeps only its `stub` fields and the pack of its part. An item takes the assets `assets`
    // name into its part's pack: paths in the assets with {field} for a field of the item
    // ---------------------------------------------------------------------------------------------------
    class PackSplit: public ISerializable
    {
    public:
        String                asset;    // Path of the data asset in the assets, e.g. Config/Levels.json @SERIALIZABLE
        String                array;    // Name of its top-level array @SERIALIZABLE
        int                   keep = 0; // Items that stay whole in the build @SERIALIZABLE
        int                   size = 10; // Items in a part @SERIALIZABLE
        String                pack;     // Prefix of the parts' packs @SERIALIZABLE
        Vector<String>        stub;     // Fields an item keeps in the build when its part is cut out @SERIALIZABLE
        Vector<String>        assets;   // Assets an item takes into its part: UI/Cards/{card}.png, {#2} - its number @SERIALIZABLE
        Vector<PackSplitDeps> deps;     // Packs the parts need, by the items they hold @SERIALIZABLE
        String                title;    // Title of a part; {from} and {to} - the numbers of its items @SERIALIZABLE

        bool operator==(const PackSplit& other) const;

        SERIALIZABLE(PackSplit);
    };

    // ------------------------------------------------------------------------
    // The packs of the project (ProjectSettings.json "packs"): their settings and
    // the data assets split into packs
    // ------------------------------------------------------------------------
    class PacksConfig: public ISerializable
    {
    public:
        Vector<PackSettings> packs;  // @SERIALIZABLE
        Vector<PackSplit>    splits; // @SERIALIZABLE

    public:
        // Returns the settings of the pack, null when it has none
        const PackSettings* Find(const String& name) const;

        // Returns the settings of the pack, made when it has none
        PackSettings& FindOrAdd(const String& name);

        // Reads the packs of a ProjectSettings.json; empty without the file or the section
        static PacksConfig LoadFrom(const String& projectSettingsPath);

        bool operator==(const PacksConfig& other) const;

        SERIALIZABLE(PacksConfig);
    };
}
// --- META ---

PRE_ENUM_META(o2::PackDelivery);

CLASS_BASES_META(o2::PackSettings)
{
    BASE_CLASS(o2::ISerializable);
}
END_META;
CLASS_FIELDS_META(o2::PackSettings)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(name);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(title);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(deps);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(PackDelivery::OnDemand).NAME(delivery);
}
END_META;
CLASS_METHODS_META(o2::PackSettings)
{
}
END_META;

CLASS_BASES_META(o2::PackSplitDeps)
{
    BASE_CLASS(o2::ISerializable);
}
END_META;
CLASS_FIELDS_META(o2::PackSplitDeps)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(1).NAME(from);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(0).NAME(to);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(packs);
}
END_META;
CLASS_METHODS_META(o2::PackSplitDeps)
{
}
END_META;

CLASS_BASES_META(o2::PackSplit)
{
    BASE_CLASS(o2::ISerializable);
}
END_META;
CLASS_FIELDS_META(o2::PackSplit)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(asset);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(array);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(0).NAME(keep);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(10).NAME(size);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(pack);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(stub);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(assets);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(deps);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(title);
}
END_META;
CLASS_METHODS_META(o2::PackSplit)
{
}
END_META;

CLASS_BASES_META(o2::PacksConfig)
{
    BASE_CLASS(o2::ISerializable);
}
END_META;
CLASS_FIELDS_META(o2::PacksConfig)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(packs);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(splits);
}
END_META;
CLASS_METHODS_META(o2::PacksConfig)
{

    FUNCTION().PUBLIC().SIGNATURE(const PackSettings*, Find, const String&);
    FUNCTION().PUBLIC().SIGNATURE(PackSettings&, FindOrAdd, const String&);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(PacksConfig, LoadFrom, const String&);
}
END_META;
// --- END META ---
