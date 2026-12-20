#include "o2/stdafx.h"
#include "Mesh3DAssetConverter.h"

#include "o2/Assets/Types/Mesh3DAsset.h"
#include "o2/Render/Meshes/Mesh3DBinaryFormat.h"
#include "o2/Render/Meshes/ObjMeshFormat.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/FileSystem/File.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2AssetBuilder/AssetsBuilder.h"

namespace o2
{
    int Mesh3DAssetConverter::GetVersion() const
    {
        return 1;
    }

    Vector<const Type*> Mesh3DAssetConverter::GetProcessingAssetsTypes() const
    {
        Vector<const Type*> res;
        res.Add(&TypeOf(Mesh3DAsset));
        return res;
    }

    void Mesh3DAssetConverter::ConvertAsset(const AssetInfo& node)
    {
        String sourceAssetPath = mAssetsBuilder->GetSourceAssetsPath() + node.path;
        String builtAssetPath = mAssetsBuilder->GetBuiltAssetsPath() + node.path;

        if (o2FileSystem.GetFileExtension(node.path).ToLowerCase() == "obj")
        {
            Mesh3DData data;
            String error;
            if (ObjMeshFormat::Parse(o2FileSystem.ReadFile(sourceAssetPath), data, &error))
            {
                Vector<UInt8> bytes = Mesh3DBinaryFormat::Write(data);
                o2FileSystem.FileDelete(builtAssetPath);
                o2FileSystem.FolderCreate(o2FileSystem.ExtractPathStr(builtAssetPath));
                OutFile file(builtAssetPath);
                if (file.IsOpened())
                {
                    file.WriteData(bytes.Data(), (UInt)bytes.Count());
                    return;
                }

                error = "can't write " + builtAssetPath;
            }

            mAssetsBuilder->mLog->Warning("Can't store mesh " + node.path + " as binary, the source is copied: " + error);
        }

        o2FileSystem.FileCopy(sourceAssetPath, builtAssetPath);
    }

    void Mesh3DAssetConverter::RemoveAsset(const AssetInfo& node)
    {
        o2FileSystem.FileDelete(mAssetsBuilder->GetBuiltAssetsPath() + node.path);
    }

    void Mesh3DAssetConverter::MoveAsset(const AssetInfo& nodeFrom, const AssetInfo& nodeTo)
    {
        o2FileSystem.FileMove(mAssetsBuilder->GetBuiltAssetsPath() + nodeFrom.path,
                              mAssetsBuilder->GetBuiltAssetsPath() + nodeTo.path);
    }
}
// --- META ---

DECLARE_CLASS(o2::Mesh3DAssetConverter, o2__Mesh3DAssetConverter);
// --- END META ---
