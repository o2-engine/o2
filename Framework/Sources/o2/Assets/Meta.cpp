#include "o2/stdafx.h"
#include "Meta.h"

#include "o2/Assets/Asset.h"

namespace o2
{
    AssetMeta::AssetMeta() :
        mId(0)
    {}

    AssetMeta::~AssetMeta()
    {}

    const Type* AssetMeta::GetAssetType() const
    {
        return &TypeOf(Asset);
    }

    bool AssetMeta::IsEqual(AssetMeta* other) const
    {
        return GetAssetType() == other->GetAssetType() && mId == other->mId && mPack == other->mPack;
    }

    const String& AssetMeta::GetPack() const
    {
        return mPack;
    }

    void AssetMeta::SetPack(const String& pack)
    {
        mPack = pack;
    }

    const UID& AssetMeta::ID() const
    {
        return mId;
    }
}
// --- META ---

DECLARE_CLASS(o2::AssetMeta, o2__AssetMeta);
// --- END META ---
