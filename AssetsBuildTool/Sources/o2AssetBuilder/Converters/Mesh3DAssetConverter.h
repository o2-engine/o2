#pragma once

#include "IAssetConverter.h"

namespace o2
{
    // ---------------------------------------------------------------------------
    // 3D mesh asset converter. Stores OBJ meshes in the compact binary format
    // ---------------------------------------------------------------------------
    class Mesh3DAssetConverter: public IAssetConverter
    {
    public:
        // Returns vector of processing assets types
        Vector<const Type*> GetProcessingAssetsTypes() const override;

        // Converts mesh
        void ConvertAsset(const AssetInfo& node) override;

        // Removes mesh
        void RemoveAsset(const AssetInfo& node) override;

        // Moves mesh to new path
        void MoveAsset(const AssetInfo& nodeFrom, const AssetInfo& nodeTo) override;

        // Returns the version of the built files

        int GetVersion() const override;


        IOBJECT(Mesh3DAssetConverter);
    };
}
// --- META ---

CLASS_BASES_META(o2::Mesh3DAssetConverter)
{
    BASE_CLASS(o2::IAssetConverter);
}
END_META;
CLASS_FIELDS_META(o2::Mesh3DAssetConverter)
{
}
END_META;
CLASS_METHODS_META(o2::Mesh3DAssetConverter)
{

    FUNCTION().PUBLIC().SIGNATURE(Vector<const Type*>, GetProcessingAssetsTypes);
    FUNCTION().PUBLIC().SIGNATURE(void, ConvertAsset, const AssetInfo&);
    FUNCTION().PUBLIC().SIGNATURE(void, RemoveAsset, const AssetInfo&);
    FUNCTION().PUBLIC().SIGNATURE(void, MoveAsset, const AssetInfo&, const AssetInfo&);
    FUNCTION().PUBLIC().SIGNATURE(int, GetVersion);
}
END_META;
// --- END META ---
