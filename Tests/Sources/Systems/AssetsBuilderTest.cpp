#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Assets/AssetsTree.h"
#include "o2/Render/Meshes/Mesh3DBinaryFormat.h"
#include "o2/Render/Meshes/ObjMeshFormat.h"
#include "o2/Utils/Math/Mesh3DPrimitives.h"
#include "o2/Utils/Bitmap/Bitmap.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Types/UID.h"
#include "o2AssetBuilder/AssetsBuilder.h"
#include "o2AssetBuilder/ImageCompressor.h"
#include "o2AssetBuilder/SoundEncoder.h"

#include <chrono>
#include <cmath>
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
            std::ifstream file(mRoot/"Built"/path, std::ios::binary);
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

        // A 16x8 picture with an alpha gradient and a colour under its fully transparent corner
        void WritePicture(const std::string& path, const std::string& meta)
        {
            Bitmap bitmap(PixelFormat::R8G8B8A8, Vec2I(16, 8));
            for (int y = 0; y < 8; y++)
            {
                for (int x = 0; x < 16; x++)
                {
                    UInt8* pixel = bitmap.GetData() + (y*16 + x)*4;
                    pixel[0] = (UInt8)(x*16);
                    pixel[1] = (UInt8)(y*32);
                    pixel[2] = 60;
                    pixel[3] = (UInt8)(x < 4 && y < 4 ? 0 : 255 - x*8);
                }
            }

            fs::create_directories((mRoot/"Assets"/path).parent_path());
            bitmap.Save((mRoot/"Assets"/path).generic_string(), Bitmap::ImageType::Png);
            Write(path + ".meta", meta);
        }

        bool IsWebP(const std::string& path)
        {
            std::string data = Built(path);
            return data.size() > 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0;
        }

        // The largest difference of a channel between the built image and its source
        int BuiltDifference(const std::string& path)
        {
            Bitmap source((mRoot/"Assets"/path).generic_string());
            Bitmap built;
            if (!built.Load((mRoot/"Built"/path).generic_string()) || built.GetSize() != source.GetSize())
                return 1000;

            int difference = 0;
            for (int i = 0; i < source.GetSize().x*source.GetSize().y*4; i++)
                difference = std::max(difference, std::abs((int)source.GetData()[i] - (int)built.GetData()[i]));

            return difference;
        }

        // A PCM WAV of a tone a third of a second long
        std::vector<Int16> WriteTone(const std::string& path, int channels, const std::string& meta)
        {
            const int rate = 22050, frames = rate/3;
            std::vector<Int16> samples;
            for (int i = 0; i < frames; i++)
                for (int c = 0; c < channels; c++)
                    samples.push_back((Int16)(12000.0*std::sin(i*(0.05 + 0.03*c))));

            auto u32 = [](std::string& out, UInt v) { for (int i = 0; i < 4; i++) out += (char)((v >> (i*8)) & 0xFF); };
            auto u16 = [](std::string& out, UInt v) { out += (char)(v & 0xFF); out += (char)((v >> 8) & 0xFF); };
            std::string data((const char*)samples.data(), samples.size()*2), wav = "RIFF";
            u32(wav, (UInt)(36 + data.size()));
            wav += "WAVEfmt ";
            u32(wav, 16); u16(wav, 1); u16(wav, channels); u32(wav, rate); u32(wav, rate*channels*2);
            u16(wav, channels*2); u16(wav, 16);
            wav += "data";
            u32(wav, (UInt)data.size());
            wav += data;

            fs::create_directories((mRoot/"Assets"/path).parent_path());
            std::ofstream(mRoot/"Assets"/path, std::ios::binary) << wav;
            Write(path + ".meta", meta);
            return samples;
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

TEST_F(AssetsBuilderFixture, RemovedAtlasTakesItsPagesAway)
{
    Write("UI.atlas", "{}");
    Write("UI.atlas.meta", R"({ "Type": "o2::AtlasAsset::Meta", "Value": { "mId": "a0000000000000000000000000000001" } })");
    for (int i = 0; i < 2; i++)
    {
        std::string name = "UI/icon" + std::to_string(i) + ".png";
        fs::create_directories(mRoot/"Assets/UI");
        Bitmap bitmap(PixelFormat::R8G8B8A8, Vec2I(8, 8));
        bitmap.Fill(Color4(40*i, 200, 90, 255));
        bitmap.Save((mRoot/"Assets"/name).generic_string(), Bitmap::ImageType::Png);
        Write(name + ".meta", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "b000000000000000000000000000000)" +
              std::to_string(i) + R"(", "atlasId": "a0000000000000000000000000000001" } })");
    }

    Bake();
    ASSERT_TRUE(fs::exists(mRoot/"Built/UI.atlas0.png"));

    fs::remove(mRoot/"Assets/UI.atlas");
    fs::remove(mRoot/"Assets/UI.atlas.meta");
    for (int i = 0; i < 2; i++)
        Write("UI/icon" + std::to_string(i) + ".png.meta", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "b000000000000000000000000000000)" +
              std::to_string(i) + R"(" } })");

    Bake();
    ExpectGone("UI.atlas");
    EXPECT_FALSE(fs::exists(mRoot/"Built/UI.atlas0.png"));
    EXPECT_TRUE(fs::exists(mRoot/"Built/UI/icon1.png"));
}

TEST_F(AssetsBuilderFixture, ImageStoredAsWebPOnItsPlatform)
{
    WritePicture("mac.png", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "c0000000000000000000000000000001",
        "macOS": { "Type": "o2::ImageAsset::PlatformMeta", "Value": { "fileFormat": "WebP", "lossless": true } } } })");
    WritePicture("ios.png", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "c0000000000000000000000000000002",
        "ios": { "Type": "o2::ImageAsset::PlatformMeta", "Value": { "fileFormat": "WebP" } } } })");
    Bake();

    EXPECT_TRUE(IsWebP("mac.png"));
    EXPECT_EQ(BuiltDifference("mac.png"), 0);
    EXPECT_FALSE(IsWebP("ios.png"));
    std::ifstream source(mRoot/"Assets/ios.png", std::ios::binary);
    EXPECT_EQ(Built("ios.png"), std::string(std::istreambuf_iterator<char>(source), {}));
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsBuilderFixture, ChangedImageFileFormatRebuildsTheImage)
{
    std::string png = R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "c0000000000000000000000000000003" } })";
    WritePicture("a.png", png);
    Bake();
    ASSERT_FALSE(IsWebP("a.png"));

    Write("a.png.meta", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "c0000000000000000000000000000003",
        "common": { "fileFormat": "WebP", "quality": 95 } } })");
    EXPECT_GT(Bake(), 0);
    EXPECT_TRUE(IsWebP("a.png"));
    EXPECT_LT(BuiltDifference("a.png"), 24);

    Write("a.png.meta", png);
    EXPECT_GT(Bake(), 0);
    EXPECT_FALSE(IsWebP("a.png"));
}

TEST_F(AssetsBuilderFixture, AtlasPagesStoredAsWebP)
{
    Write("UI.atlas", "{}");
    Write("UI.atlas.meta", R"({ "Type": "o2::AtlasAsset::Meta", "Value": { "mId": "a0000000000000000000000000000002",
        "common": { "maxSize": { "x": 64, "y": 64 }, "fileFormat": "WebP", "lossless": true } } })");
    WritePicture("UI/icon.png", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "b0000000000000000000000000000009",
        "atlasId": "a0000000000000000000000000000002" } })");
    Bake();

    ASSERT_TRUE(IsWebP("UI.atlas0.png"));
    Bitmap page;
    ASSERT_TRUE(page.Load((mRoot/"Built/UI.atlas0.png").generic_string()));
    EXPECT_EQ(page.GetSize(), Vec2I(64, 64));
}

TEST_F(AssetsBuilderFixture, SoundStoredAsAdpcmOnItsPlatform)
{
    for (int channels = 1; channels <= 2; channels++)
    {
        std::string path = "hit" + std::to_string(channels) + ".wav";
        auto source = WriteTone(path, channels, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d000000000000000000000000000000)" +
            std::to_string(channels) + R"(", "macOS": { "Type": "o2::SoundAsset::PlatformMeta", "Value": { "encoding": "Adpcm" } } } })");
        Bake();

        std::string built = Built(path);
        ASSERT_GT(built.size(), 40u) << path;
        EXPECT_EQ((UInt8)built[20], 0x11) << path;
        EXPECT_LT(built.size()*3, source.size()*2) << path;

        Vector<Int16> decoded;
        int decodedChannels = 0, rate = 0;
        ASSERT_TRUE(DecodeSound((mRoot/"Built"/path).generic_string(), decoded, decodedChannels, rate)) << path;
        EXPECT_EQ(decodedChannels, channels);
        EXPECT_EQ(rate, 22050);
        ASSERT_GE(decoded.Count(), (int)source.size()) << path;
        EXPECT_LT(decoded.Count(), (int)source.size() + 8*channels) << path;

        double signal = 0, noise = 0;
        for (size_t i = 0; i < source.size(); i++)
        {
            signal += (double)source[i]*source[i];
            noise += ((double)source[i] - decoded[(int)i])*((double)source[i] - decoded[(int)i]);
        }
        EXPECT_GT(10.0*std::log10(signal/std::max(noise, 1.0)), 25.0) << path;
    }
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsBuilderFixture, SoundMetaSavedBeforeSettingsIsReadAsTheSoundMeta)
{
    WriteTone("old.wav", 1, R"({ "Type": "o2::DefaultAssetMeta<o2::SoundAsset>", "Value": { "mId": "d0000000000000000000000000000010" } })");
    Bake();

    std::ifstream source(mRoot/"Assets/old.wav", std::ios::binary);
    EXPECT_EQ(Built("old.wav"), std::string(std::istreambuf_iterator<char>(source), {}));

    auto tree = mmake<AssetsTree>();
    tree->Build((mRoot/"Assets/").generic_string());
    auto info = tree->Find("old.wav");
    ASSERT_TRUE(info);
    EXPECT_TRUE(DynamicCast<SoundAsset::Meta>(info->meta));
    EXPECT_EQ(info->meta->ID(), UID("d0000000000000000000000000000010"));
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsBuilderFixture, SoundEncodedByTheConfiguredCommand)
{
    auto config = ImageCompressor::mConfig;
    bool windows = ::GetEnginePlatform() == Platform::Windows;
    ImageCompressor::mConfig.soundCommands[::GetEnginePlatform()][SoundAsset::Encoding::Mp3] =
        windows ? ">\"{output}\" echo {bitrate}" : "printf '{bitrate}' > \"{output}\"";

    WriteTone("music.flac", 2, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d0000000000000000000000000000020",
        "common": { "encoding": "Mp3", "bitrate": 96 } } })");
    Bake();
    std::string bitrate = Built("music.flac");
    bitrate.erase(bitrate.find_last_not_of(" \r\n") + 1);
    EXPECT_EQ(bitrate, "96");

    ImageCompressor::mConfig.soundCommands[::GetEnginePlatform()][SoundAsset::Encoding::Mp3] = windows ? "exit 1" : "false";
    WriteTone("other.flac", 2, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d0000000000000000000000000000021",
        "common": { "encoding": "Mp3" } } })");
    Bake();
    std::ifstream source(mRoot/"Assets/other.flac", std::ios::binary);
    EXPECT_EQ(Built("other.flac"), std::string(std::istreambuf_iterator<char>(source), {}));

    ImageCompressor::mConfig = config;
}

TEST_F(AssetsBuilderFixture, SoundStoredAsVorbisStereoOrMono)
{
    for (bool mono : { false, true })
    {
        std::string path = mono ? "music_mono.wav" : "music.wav";
        auto source = WriteTone(path, 2, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d000000000000000000000000000003)" +
            std::string(mono ? "1" : "0") + R"(", "common": { "encoding": "Vorbis", "quality": 0, "mono": )" + (mono ? "true" : "false") + " } } }");
        Bake();

        std::string built = Built(path);
        ASSERT_EQ(built.substr(0, 4), "OggS") << path;
        EXPECT_LT(built.size()*4, source.size()*2) << path;

        Vector<Int16> decoded;
        int channels = 0, rate = 0;
        ASSERT_TRUE(DecodeSound((mRoot/"Built"/path).generic_string(), decoded, channels, rate)) << path;
        EXPECT_EQ(channels, mono ? 1 : 2);
        EXPECT_EQ(rate, 22050);
        int frames = (int)source.size()/2;
        ASSERT_EQ(decoded.Count(), frames*channels) << path;

        double signal = 0, noise = 0;
        for (int i = 0; i < frames; i++)
        {
            double want = mono ? (source[i*2] + source[i*2 + 1])*0.5 : source[i*2];
            double got = decoded[i*channels];
            signal += want*want;
            noise += (want - got)*(want - got);
        }
        EXPECT_GT(10.0*std::log10(signal/std::max(noise, 1.0)), 15.0) << path;
    }

    std::string first = Built("music.wav");
    fs::remove(mRoot/"Built.json");
    Bake();
    EXPECT_EQ(Built("music.wav"), first) << "the same sound encodes to the same bytes";
}

TEST_F(AssetsBuilderFixture, SoundCommandGetsTheChannelsAndTheSmallerFileIsKept)
{
    auto config = ImageCompressor::mConfig;
    bool windows = ::GetEnginePlatform() == Platform::Windows;
    auto& command = ImageCompressor::mConfig.soundCommands[::GetEnginePlatform()][SoundAsset::Encoding::Mp3];

    command = windows ? ">\"{output}\" echo {channels}" : "printf '{channels}' > \"{output}\"";
    WriteTone("stereo.wav", 2, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d0000000000000000000000000000040",
        "common": { "encoding": "Mp3" } } })");
    WriteTone("down.wav", 2, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d0000000000000000000000000000041",
        "common": { "encoding": "Mp3", "mono": true } } })");
    Bake();
    auto said = [&](const std::string& path) { std::string s = Built(path); s.erase(s.find_last_not_of(" \r\n") + 1); return s; };
    EXPECT_EQ(said("stereo.wav"), "2");
    EXPECT_EQ(said("down.wav"), "1");

    command = windows ? ">\"{output}\" (for /l %i in (1,1,2000) do @echo 0123456789)" : "cat \"{input}\" \"{input}\" > \"{output}\"";
    WriteTone("bigger.wav", 1, R"({ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "d0000000000000000000000000000042",
        "common": { "encoding": "Mp3" } } })");
    Bake();
    std::ifstream source(mRoot/"Assets/bigger.wav", std::ios::binary);
    EXPECT_EQ(Built("bigger.wav"), std::string(std::istreambuf_iterator<char>(source), {}));

    ImageCompressor::mConfig = config;
}

TEST_F(AssetsBuilderFixture, ObjMeshStoredAsBinary)
{
    Mesh3DData box = Mesh3DPrimitives::BuildBox(Vec3F(1.0f, 2.0f, 3.0f));
    Write("Props/box.obj", ObjMeshFormat::Write(box).Data());
    Write("Props/box.obj.meta", R"({ "Type": "o2::DefaultAssetMeta<o2::Mesh3DAsset>", "Value": { "mId": "e0000000000000000000000000000001" } })");
    Bake();

    std::string built = Built("Props/box.obj");
    ASSERT_TRUE(Mesh3DBinaryFormat::IsBinary((const UInt8*)built.data(), (UInt)built.size()));

    Mesh3DData parsed, read;
    ASSERT_TRUE(ObjMeshFormat::Parse(ObjMeshFormat::Write(box), parsed));
    ASSERT_TRUE(Mesh3DBinaryFormat::Read((const UInt8*)built.data(), (UInt)built.size(), read));
    EXPECT_EQ(read.positions.Count(), parsed.positions.Count());
    EXPECT_EQ(read.indices, parsed.indices);
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsBuilderFixture, CompressedAtlasPagesFollowTheAtlas)
{
    auto atlasMeta = [](const std::string& compression) {
        return R"({ "Type": "o2::AtlasAsset::Meta", "Value": { "mId": "a0000000000000000000000000000003",
            "common": { "maxSize": { "x": 64, "y": 64 }, "compression": ")" + compression + R"(" } } })";
    };
    Write("UI.atlas", "{}");
    Write("UI.atlas.meta", atlasMeta("ASTC4x4"));
    WritePicture("UI/icon.png", R"({ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "b0000000000000000000000000000010",
        "atlasId": "a0000000000000000000000000000003" } })");
    Bake();
    ASSERT_TRUE(fs::exists(mRoot/"Built/UI.atlas0.astc"));

    Move("UI.atlas", "Moved.atlas");
    Bake();
    EXPECT_FALSE(fs::exists(mRoot/"Built/UI.atlas0.astc"));
    EXPECT_TRUE(fs::exists(mRoot/"Built/Moved.atlas0.astc"));

    Write("Moved.atlas.meta", atlasMeta("None"));
    Bake();
    EXPECT_TRUE(fs::exists(mRoot/"Built/Moved.atlas0.png"));
    EXPECT_FALSE(fs::exists(mRoot/"Built/Moved.atlas0.astc"));

    Write("Moved.atlas.meta", atlasMeta("ASTC4x4"));
    Bake();
    fs::remove(mRoot/"Assets/Moved.atlas");
    fs::remove(mRoot/"Assets/Moved.atlas.meta");
    Bake();
    EXPECT_FALSE(fs::exists(mRoot/"Built/Moved.atlas0.astc"));
    EXPECT_FALSE(fs::exists(mRoot/"Built/Moved.atlas0.png"));
}

TEST_F(AssetsBuilderFixture, FilesOfAnOlderConverterAreBuiltAgain)
{
    std::string obj = ObjMeshFormat::Write(Mesh3DPrimitives::BuildBox(Vec3F(1.0f, 1.0f, 1.0f))).Data();
    Write("box.obj", obj);
    Write("box.obj.meta", R"({ "Type": "o2::DefaultAssetMeta<o2::Mesh3DAsset>", "Value": { "mId": "e0000000000000000000000000000002" } })");
    Bake();

    // A tree and a file left by a builder before the converter's version
    String treePath = (mRoot/"Built.json").generic_string();
    DataDocument tree;
    ASSERT_TRUE(tree.LoadFromFile(treePath));
    tree.RemoveMember("convertersVersions");
    tree.SaveToFile(treePath);
    std::ofstream(mRoot/"Built/box.obj", std::ios::binary) << obj;

    EXPECT_GT(Bake(), 0);
    std::string built = Built("box.obj");
    EXPECT_TRUE(Mesh3DBinaryFormat::IsBinary((const UInt8*)built.data(), (UInt)built.size()));
    EXPECT_EQ(Bake(), 0);
}
