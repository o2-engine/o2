#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "o2/Assets/Types/Mesh3DAsset.h"
#include "o2/Render/Meshes/Mesh3DBinaryFormat.h"
#include "o2/Utils/Math/Mesh3DPrimitives.h"
#include "o2/Utils/Types/UID.h"

using namespace o2;

namespace
{
    Mesh3DData ShiftedSphere()
    {
        Mesh3DData data = Mesh3DPrimitives::BuildSphere(1.5f, 24, 16);
        for (auto& p : data.positions)
            p += Vec3F(10.0f, -3.0f, 0.25f);

        return data;
    }

    struct LoadableMesh: public Mesh3DAsset
    {
        using Mesh3DAsset::LoadData;
    };
}

TEST(Mesh3DBinaryFormat, RoundTripKeepsGeometry)
{
    Mesh3DData source = ShiftedSphere();
    Vector<UInt8> bytes = Mesh3DBinaryFormat::Write(source);
    ASSERT_TRUE(Mesh3DBinaryFormat::IsBinary(bytes.Data(), (UInt)bytes.Count()));
    EXPECT_LT(bytes.Count(), source.positions.Count()*16 + source.indices.Count()*2 + 64);

    Mesh3DData read;
    ASSERT_TRUE(Mesh3DBinaryFormat::Read(bytes.Data(), (UInt)bytes.Count(), read));
    ASSERT_EQ(read.positions.Count(), source.positions.Count());
    ASSERT_EQ(read.normals.Count(), source.normals.Count());
    ASSERT_EQ(read.uvs.Count(), source.uvs.Count());
    EXPECT_EQ(read.indices, source.indices);

    for (int i = 0; i < source.positions.Count(); i++)
    {
        EXPECT_LT((read.positions[i] - source.positions[i]).Length(), 0.0001f) << i;
        EXPECT_GT(read.normals[i].Dot(source.normals[i].Normalized()), 0.9999f) << i;
        EXPECT_LT((read.uvs[i] - source.uvs[i]).Length(), 0.0001f) << i;
    }
}

TEST(Mesh3DBinaryFormat, FarIndicesTakeFourBytes)
{
    Mesh3DData source;
    for (int i = 0; i < 70000; i++)
        source.positions.Add(Vec3F((float)i, 0.0f, 0.0f));
    source.indices = { 0, 69999, 5, 69998, 1, 2 };

    Vector<UInt8> bytes = Mesh3DBinaryFormat::Write(source);
    Mesh3DData read;
    ASSERT_TRUE(Mesh3DBinaryFormat::Read(bytes.Data(), (UInt)bytes.Count(), read));
    EXPECT_EQ(read.indices, source.indices);
    EXPECT_TRUE(read.normals.IsEmpty());
    EXPECT_TRUE(read.uvs.IsEmpty());
}

TEST(Mesh3DBinaryFormat, TruncatedDataIsRejected)
{
    Vector<UInt8> bytes = Mesh3DBinaryFormat::Write(ShiftedSphere());
    bytes.Resize(bytes.Count() - 10);

    Mesh3DData read;
    String error;
    EXPECT_FALSE(Mesh3DBinaryFormat::Read(bytes.Data(), (UInt)bytes.Count(), read, &error));
    EXPECT_FALSE(error.IsEmpty());
}

TEST(Mesh3DBinaryFormat, MeshAssetLoadsTheBinaryWhateverItsExtension)
{
    UID uid;
    uid.Randomize();
    auto path = std::filesystem::temp_directory_path()/("o2test_mesh_" + std::string((String)uid) + ".obj");
    Mesh3DData source = ShiftedSphere();
    Vector<UInt8> bytes = Mesh3DBinaryFormat::Write(source);
    std::ofstream(path, std::ios::binary).write((const char*)bytes.Data(), bytes.Count());

    LoadableMesh mesh;
    mesh.LoadData(path.generic_string().c_str());
    std::filesystem::remove(path);

    EXPECT_EQ(mesh.vertices.Count(), source.positions.Count());
    EXPECT_EQ(mesh.indices, source.indices);
}
