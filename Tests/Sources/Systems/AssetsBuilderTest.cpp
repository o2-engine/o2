#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Assets/AssetsTree.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Types/UID.h"
#include "o2AssetBuilder/AssetsBuilder.h"

#include <chrono>
#include <filesystem>
#include <fstream>

using namespace o2;
namespace fs = std::filesystem;

namespace
{
    // A folder of source assets baked step by step, as a project is after every pull
    class AssetsBuilderFixture : public ::testing::Test
    {
    protected:
        fs::path           mRoot;
        fs::file_time_type mWriteTime = fs::file_time_type::clock::now() - std::chrono::hours(1);

        void SetUp() override
        {
            UID uid;
            uid.Randomize();
            mRoot = fs::temp_directory_path()/("o2test_bake_" + std::string((String)uid));
            fs::create_directories(mRoot/"Assets");
            fs::create_directories(mRoot/"Built");
        }

        void TearDown() override
        {
            fs::remove_all(mRoot);
        }

        void Write(const std::string& path, const std::string& text)
        {
            fs::path file = mRoot/"Assets"/path;
            fs::create_directories(file.parent_path());
            std::ofstream(file) << text;

            // Edit times are kept in seconds
            mWriteTime += std::chrono::seconds(2);
            fs::last_write_time(file, mWriteTime);
        }

        // Moves an asset together with its meta
        void Move(const std::string& from, const std::string& to)
        {
            fs::path assets = mRoot/"Assets";
            fs::create_directories((assets/to).parent_path());
            fs::rename(assets/from, assets/to);
            fs::rename(assets/(from + ".meta"), assets/(to + ".meta"));
        }

        // Returns the count of assets the bake touched
        int Bake()
        {
            AssetsBuilder builder;
            return builder.BuildAssets(Platform::Mac, (mRoot/"Assets/").generic_string(), (mRoot/"Built/").generic_string(),
                                       (mRoot/"Built.json").generic_string(), "").Count();
        }

        std::string Built(const std::string& path)
        {
            std::ifstream file(mRoot/"Built"/path);
            return std::string(std::istreambuf_iterator<char>(file), {});
        }

        bool IsInTree(const std::string& path)
        {
            auto tree = mmake<AssetsTree>();
            tree->DeserializeFromString(o2FileSystem.ReadFile((mRoot/"Built.json").generic_string()));
            return (bool)tree->Find(path);
        }

        void ExpectBuilt(const std::string& path, const std::string& text)
        {
            EXPECT_EQ(Built(path), text) << path;
            EXPECT_TRUE(IsInTree(path)) << path;
        }

        void ExpectGone(const std::string& path)
        {
            EXPECT_FALSE(fs::exists(mRoot/"Built"/path)) << path;
            EXPECT_FALSE(IsInTree(path)) << path;
        }
    };
}

TEST_F(AssetsBuilderFixture, RenamedFolderKeepsItsFilesAndTakesANewOne)
{
    Write("Old/a.bin", "a");
    Write("Old/Sub/b.bin", "b");
    Bake();

    Move("Old", "Renamed");
    Write("Renamed/c.bin", "c");
    Bake();

    ExpectBuilt("Renamed/a.bin", "a");
    ExpectBuilt("Renamed/Sub/b.bin", "b");
    ExpectBuilt("Renamed/c.bin", "c");
    ExpectGone("Old");
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsBuilderFixture, FileMovedIntoANewFolder)
{
    Write("a.bin", "a");
    Write("b.bin", "b");
    Bake();

    Move("a.bin", "Fresh/a.bin");
    Move("b.bin", "Fresh/Deep/b.bin");
    Write("Fresh/Deep/b.bin", "b2");
    Bake();

    ExpectBuilt("Fresh/a.bin", "a");
    ExpectBuilt("Fresh/Deep/b.bin", "b2");
    ExpectGone("a.bin");
    ExpectGone("b.bin");
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsBuilderFixture, NewFileInThePlaceOfAMovedOne)
{
    Write("a.bin", "old");
    Bake();

    Move("a.bin", "b.bin");
    Write("a.bin", "new");
    Bake();

    ExpectBuilt("a.bin", "new");
    ExpectBuilt("b.bin", "old");
    EXPECT_EQ(Bake(), 0);
}
