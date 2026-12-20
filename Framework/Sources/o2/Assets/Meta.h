#pragma once

#include "o2/Utils/Types/UID.h"
#include "o2/Utils/Serialization/Serializable.h"

namespace o2
{
    // --------------------------------------
    // Basic asset meta information interface
    // --------------------------------------
    class AssetMeta : public ISerializable, public RefCounterable, public ICloneableRef
    {
    public:
        // Default constructor
        AssetMeta();

        // Virtual destructor
        virtual ~AssetMeta();

        // Returns asset id
        const UID& ID() const;

        // Returns asset type id
        virtual const Type* GetAssetType() const;

        // Returns true if other meta is equal to this
        virtual bool IsEqual(AssetMeta* other) const;

        // Returns the pack the asset is marked with: empty - the one of its folder, "build" - the game's package
        const String& GetPack() const;

        // Marks the asset with a pack: empty - the one of its folder, "build" - the game's package
        void SetPack(const String& pack);

        SERIALIZABLE(AssetMeta);
        CLONEABLE_REF(AssetMeta);

    private:
        UID    mId;               // Id of asset @SERIALIZABLE
        String mPack = String();  // Pack mark: empty - the folder's, "build" - the game's package, else a downloaded pack @SERIALIZABLE

        friend class Asset;
    };
    
    // -----------------------------------------------
    // Asset meta specialization. Use it as base class
    // -----------------------------------------------
    template<typename T>
    class DefaultAssetMeta : public AssetMeta
    {
    public:
        // Returns asset type id
        const Type* GetAssetType() const override { return &TypeOf(T); }

        SERIALIZABLE(DefaultAssetMeta<T>);
        CLONEABLE_REF(DefaultAssetMeta<T>);
    };
}
// --- META ---

CLASS_BASES_META(o2::AssetMeta)
{
    BASE_CLASS(o2::ISerializable);
    BASE_CLASS(o2::RefCounterable);
    BASE_CLASS(o2::ICloneableRef);
}
END_META;
CLASS_FIELDS_META(o2::AssetMeta)
{
    FIELD().PRIVATE().SERIALIZABLE_ATTRIBUTE().NAME(mId);
    FIELD().PRIVATE().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(String()).NAME(mPack);
}
END_META;
CLASS_METHODS_META(o2::AssetMeta)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().SIGNATURE(const UID&, ID);
    FUNCTION().PUBLIC().SIGNATURE(const Type*, GetAssetType);
    FUNCTION().PUBLIC().SIGNATURE(bool, IsEqual, AssetMeta*);
    FUNCTION().PUBLIC().SIGNATURE(const String&, GetPack);
    FUNCTION().PUBLIC().SIGNATURE(void, SetPack, const String&);
}
END_META;

META_TEMPLATES(typename T)
CLASS_BASES_META(o2::DefaultAssetMeta<T>)
{
    BASE_CLASS(o2::AssetMeta);
}
END_META;
META_TEMPLATES(typename T)
CLASS_FIELDS_META(o2::DefaultAssetMeta<T>)
{
}
END_META;
META_TEMPLATES(typename T)
CLASS_METHODS_META(o2::DefaultAssetMeta<T>)
{

    FUNCTION().PUBLIC().SIGNATURE(const Type*, GetAssetType);
}
END_META;
// --- END META ---
