#pragma once

#include "IAssetConverter.h"

namespace o2
{
    // ---------------------------------------------------------------------------------------
    // Sound asset converter. Stores the sound in its platform encoding, or the source when it is smaller
    // ---------------------------------------------------------------------------------------
    class SoundAssetConverter: public IAssetConverter
    {
    public:
        // Returns vector of processing assets types
        Vector<const Type*> GetProcessingAssetsTypes() const override;

        // Returns the version of the built files: 1 - Vorbis, mono, the source kept when it is smaller
        int GetVersion() const override;

        // Converts sound
        void ConvertAsset(const AssetInfo& node) override;

        // Removes sound
        void RemoveAsset(const AssetInfo& node) override;

        // Moves sound to new path
        void MoveAsset(const AssetInfo& nodeFrom, const AssetInfo& nodeTo) override;

        IOBJECT(SoundAssetConverter);
    };
}
// --- META ---

CLASS_BASES_META(o2::SoundAssetConverter)
{
    BASE_CLASS(o2::IAssetConverter);
}
END_META;
CLASS_FIELDS_META(o2::SoundAssetConverter)
{
}
END_META;
CLASS_METHODS_META(o2::SoundAssetConverter)
{

    FUNCTION().PUBLIC().SIGNATURE(Vector<const Type*>, GetProcessingAssetsTypes);
    FUNCTION().PUBLIC().SIGNATURE(void, ConvertAsset, const AssetInfo&);
    FUNCTION().PUBLIC().SIGNATURE(void, RemoveAsset, const AssetInfo&);
    FUNCTION().PUBLIC().SIGNATURE(void, MoveAsset, const AssetInfo&, const AssetInfo&);
}
END_META;
// --- END META ---
