#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Assets/AssetsContent.h"
#include "o2/Utils/Serialization/JsonDataFormat.h"
#include "o2/Utils/Types/UID.h"

#include <filesystem>
#include <fstream>

using namespace o2;
namespace fs = std::filesystem;

namespace
{
    class AssetsContentFixture : public ::testing::Test
    {
    protected:
        fs::path mDir;
        String   mRoot;
        String   mOut;

        const String mLevels = "Data/Levels/Part02/Levels.json";

        void SetUp() override
        {
            UID uid;
            uid.Randomize();
            mDir = fs::temp_directory_path()/("o2test_content_" + std::string((String)uid));
            mRoot = String((mDir/"Android").generic_string().c_str());
            mOut = String((mDir/"out").generic_string().c_str());
        }

        void TearDown() override
        {
            fs::remove_all(mDir);
        }

        void Put(const String& path, const String& data)
        {
            fs::path file = mDir/"Android"/path.Data();
            fs::create_directories(file.parent_path());
            std::ofstream(file, std::ios::binary) << data.Data();
        }

        String Read(const String& path)
        {
            std::ifstream in(path.Data(), std::ios::binary);
            return String(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
        }

        void PutRoot(const String& packs)
        {
            String levels;
            for (int i = 0; i < 40; i++)
                levels += "levels";

            Put("Data.json", "{\"tree\":1}");
            Put("Packs.json", packs);
            Put("Data/Main.scn", "scene");
            Put(mLevels, levels);
            Put("Data/UI/a.png", "picture");
            Put("Data/.DS_Store", "junk");
            Put("FrameworkData/f.txt", "fw");
            Put("FrameworkData.json", "{}");
        }

        DataDocument Files(const Vector<std::pair<String, String>>& units)
        {
            DataDocument doc;
            doc.SetObject();
            for (auto& [unit, text] : units)
            {
                DataDocument list;
                EXPECT_TRUE(list.LoadFromData(text));
                doc.AddMember(unit.Data()) = static_cast<const DataValue&>(list);
            }
            return doc;
        }
    };

    String Entry(const String& data)
    {
        return "[" + (String)data.Length() + ", \"" + Sha256Hex(data) + "\"]";
    }

    Map<String, ContentFile> Index(const Vector<std::pair<String, String>>& files)
    {
        Map<String, ContentFile> out;
        for (auto& [path, data] : files)
            out[path] = ContentFile{ (UInt64)data.Length(), Sha256Hex(data) };
        return out;
    }
}

TEST(AssetsContent, Hashes)
{
    EXPECT_EQ(Fnv1a64(String()), "cbf29ce484222325");
    EXPECT_EQ(Fnv1a64(String("a")), "af63dc4c8601ec8c");
    EXPECT_EQ(Fnv1a64(String("foobar")), "85944171f73967e8");

    EXPECT_EQ(Sha256Hex(String()), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(Sha256Hex(String("abc")), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(Sha256Hex(String(std::string(55, 'a'))), "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    EXPECT_EQ(Sha256Hex(String(std::string(56, 'a'))), "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    EXPECT_EQ(Sha256Hex(String(std::string(64, 'a'))), "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    EXPECT_EQ(Sha256Hex(String(std::string(119, 'a'))), "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb");
    EXPECT_EQ(Sha256Hex(String(std::string(1000003, 'a'))), "cf5f310cac13bb0f1de288d09940e8ee441e8d5d88b0fd4ec6021c405fda8c8c");
}

TEST_F(AssetsContentFixture, BaseIsTheIndexAndAnArchivePerPack)
{
    PutRoot("{ \"format\": 1, \"packs\": {"
            " \"levels_02\": { \"title\": \" Levels 14-21 \", \"deps\": [\"meta_only\", \"nope\", \"levels_02\"],"
            "                  \"delivery\": \"background\", \"files\": [\"" + mLevels + "\"] },"
            " \"meta_only\": { \"title\": \"Nothing in it\", \"files\": [] } } }");

    DataDocument index;
    String error;
    ASSERT_TRUE(AssetsContent::Package(mRoot, mOut, "Android", index, error)) << error;

    EXPECT_EQ(String(index["base"].GetString()), Fnv1a64(String("{\"tree\":1}")));
    EXPECT_EQ(String(index["platform"].GetString()), "Android");

    Vector<String> paths;
    for (auto it = index["files"].BeginMember(); it != index["files"].EndMember(); ++it)
        paths.Add(it->name.GetString());
    EXPECT_EQ(paths, Vector<String>({ "Data.json", mLevels, "Data/Main.scn", "Data/UI/a.png", "Packs.json" }));
    EXPECT_EQ((int)index["files"]["Data/Main.scn"].GetElement(0), 5);
    EXPECT_EQ(String(index["files"]["Data/Main.scn"].GetElement(1).GetString()), Sha256Hex(String("scene")));

    ASSERT_EQ(index["packs"].GetMembersCount(), 1);
    auto& pack = index["packs"]["levels_02"];
    String bytes = Read(mOut + "/" + pack["id"].GetString() + ".o2pack");
    EXPECT_EQ(String(pack["id"].GetString()), Sha256Hex(bytes).SubStr(0, 32));
    EXPECT_EQ(String(pack["hash"].GetString()), Fnv1a64(bytes));
    EXPECT_EQ((int)pack["size"], bytes.Length());
    EXPECT_EQ(String(pack["title"].GetString()), "Levels 14-21");
    EXPECT_EQ(String(pack["delivery"].GetString()), "background");
    EXPECT_EQ(pack.FindMember("deps"), nullptr);
    ASSERT_EQ(pack["files"].GetElementsCount(), 1);
    EXPECT_EQ(String(pack["files"].GetElement(0).GetString()), mLevels);

    ContentArchive archive;
    ASSERT_TRUE(archive.Read(bytes, &error)) << error;
    EXPECT_EQ(archive.unit, "levels_02");
    EXPECT_EQ(archive.kind, "base");
    ASSERT_EQ(archive.files.Count(), 1);
    EXPECT_EQ(archive.files[0].data, Read(mRoot + "/" + mLevels));

    String written;
    WriteJsonCompact(written, index);
    EXPECT_EQ(Read(mOut + "/index.json"), written);
}

TEST_F(AssetsContentFixture, PacksJsonThatCanNotBeTheContent)
{
    auto fails = [&](const String& packs, const String& why)
    {
        PutRoot(packs);
        DataDocument index;
        String error;
        EXPECT_FALSE(AssetsContent::Package(mRoot, mOut, "Android", index, error)) << packs;
        EXPECT_TRUE(error.Contains(why)) << error;
    };

    fails("{ \"format\": 2, \"packs\": {} }", "unknown format");
    fails("{ \"format\": 1, \"packs\": { \"Bad\": { \"files\": [\"Data/Main.scn\"] } } }", "not a pack name");
    fails("{ \"format\": 1, \"packs\": { \"build\": { \"files\": [\"Data/Main.scn\"] } } }", "not a pack name");
    fails("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data.json\"] } } }", "build's");
    fails("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data/nope\"] } } }", "not built");
    fails("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data/Main.scn\"] }, \"b\": { \"files\": [\"Data/Main.scn\"] } } }",
          "two packs");
    fails("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data/Main.scn\"], \"title\": 5 } } }", "not text");
    fails("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data/Main.scn\"], \"deps\": \"b\" } } }", "not a list");
    fails("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data/Main.scn\"], \"delivery\": \"later\" } } }", "background");
}

TEST_F(AssetsContentFixture, DepsAreOnlyOtherPacksWithFiles)
{
    PutRoot("{ \"format\": 1, \"packs\": { \"a\": { \"files\": [\"Data/Main.scn\"] },"
            " \"b\": { \"files\": [\"Data/UI/a.png\"], \"deps\": [\"a\", \"a\", \"b\", \"c\"] } } }");

    DataDocument index;
    String error;
    ASSERT_TRUE(AssetsContent::Package(mRoot, mOut, "Android", index, error)) << error;
    EXPECT_EQ(index["packs"]["a"].FindMember("deps"), nullptr);
    ASSERT_EQ(index["packs"]["b"]["deps"].GetElementsCount(), 1);
    EXPECT_EQ(String(index["packs"]["b"]["deps"].GetElement(0).GetString()), "a");
}

TEST_F(AssetsContentFixture, PatchPlan)
{
    auto base = Files({ { "build", "{ \"Data.json\": " + Entry("{1}") + ", \"Packs.json\": " + Entry("{p}") +
                                   ", \"Data/Main.scn\": " + Entry("scene") + ", \"Data/Old.png\": " + Entry("old") +
                                   ", \"Data/Kept.png\": " + Entry("kept") + " }" },
                        { "lv2", "{ \"Data/L2.json\": " + Entry("l2") + ", \"Data/L2b.json\": " + Entry("l2b") + " }" } });

    auto y = Index({ { "Data.json", "{1}" }, { "Packs.json", "{p2}" }, { "Data/Main.scn", "scene2" }, { "Data/Kept.png", "kept" },
                     { "Data/L2.json", "l2" }, { "Data/L2b.json", "l2b" }, { "Data/L2c.json", "l2c" }, { "Data/L3.json", "l3" } });

    Map<String, Vector<String>> packs = { { "lv2", { "Data/L2.json", "Data/L2c.json" } }, { "lv3", { "Data/L3.json" } } };

    DataDocument plan;
    String error;
    ASSERT_TRUE(AssetsContent::PlanPatch(base, y, packs, plan, error)) << error;

    Vector<String> got;
    for (auto& change : plan)
    {
        auto from = change.FindMember("from");
        got.Add(String(change["path"].GetString()) + " " + change["unit"].GetString() + " " + change["change"].GetString() +
                (from ? " " + String(from->GetString()) : String()));
    }
    EXPECT_EQ(got, Vector<String>({ "Data.json build kept", "Data/L2b.json build moved lv2", "Data/L2c.json lv2 added",
                                    "Data/L3.json build added", "Data/Main.scn build changed", "Packs.json build changed",
                                    "Data/Old.png build removed" }));

    auto same = Index({ { "Data.json", "{1}" }, { "Packs.json", "{p}" }, { "Data/Main.scn", "scene" }, { "Data/Old.png", "old" },
                        { "Data/Kept.png", "kept" }, { "Data/L2.json", "l2" }, { "Data/L2b.json", "l2b" } });
    ASSERT_TRUE(AssetsContent::PlanPatch(base, same, { { "lv2", { "Data/L2.json", "Data/L2b.json" } } }, plan, error)) << error;
    EXPECT_EQ(plan.GetElementsCount(), 0);
}

TEST_F(AssetsContentFixture, PatchArchivesCarryTheChangedFiles)
{
    PutRoot("{ \"format\": 1, \"packs\": { \"levels_02\": { \"files\": [\"" + mLevels + "\"] } } }");

    DataDocument index;
    String error;
    ASSERT_TRUE(AssetsContent::Package(mRoot, mOut, "Android", index, error)) << error;

    DataDocument base;
    base.SetObject();
    auto& build = base.AddMember("build");
    build.SetObject();
    auto& levels = base.AddMember("levels_02");
    levels.SetObject();
    for (auto it = index["files"].BeginMember(); it != index["files"].EndMember(); ++it)
        (String(it->name.GetString()) == mLevels ? levels : build).AddMember(it->name.GetString()) = it->value;

    Put("Data/Main.scn", "scene v2");
    Put(mLevels, "levels v2");
    fs::remove(mDir/"Android"/"Data/UI/a.png");

    DataDocument result;
    ASSERT_TRUE(AssetsContent::MakePatch(mRoot, base, mOut + "/patch", result, error)) << error;
    ASSERT_EQ(result["plan"].GetElementsCount(), 4);
    ASSERT_EQ(result["parts"].GetMembersCount(), 2);

    auto& buildPart = result["parts"]["build"];
    EXPECT_EQ((int)buildPart["files"], 2);
    EXPECT_EQ((int)buildPart["removed"], 1);

    ContentArchive archive;
    ASSERT_TRUE(archive.Read(Read(mOut + "/patch/" + buildPart["id"].GetString() + ".o2pack"), &error)) << error;
    EXPECT_EQ(archive.kind, "patch");
    ASSERT_EQ(archive.files.Count(), 2);
    EXPECT_EQ(archive.files[0].path, "Data.json");
    EXPECT_EQ(archive.files[1].data, "scene v2");
    EXPECT_EQ(archive.removed, Vector<String>({ "Data/UI/a.png" }));

    ASSERT_TRUE(archive.Read(Read(mOut + "/patch/" + result["parts"]["levels_02"]["id"].GetString() + ".o2pack"), &error)) << error;
    ASSERT_EQ(archive.files.Count(), 1);
    EXPECT_EQ(archive.files[0].data, "levels v2");

    Put("Data/Main.scn", "scene v3");
    DataDocument parts;
    EXPECT_FALSE(AssetsContent::WritePatch(result["plan"], mRoot, mOut + "/again", parts, error));
    EXPECT_TRUE(error.Contains("changed while the patch was made")) << error;
}

TEST(AssetsContent, ArchiveRoundTrip)
{
    ContentArchive archive;
    archive.unit = "build";
    archive.kind = "patch";
    archive.files.Add(ContentArchive::File{ "Data/a.txt", String(std::string(4000, 'x')) });
    archive.files.Add(ContentArchive::File{ "Data/b.bin", "\x01\x02" });
    archive.removed.Add("Data/old.png");

    ContentArchive read;
    String error;
    ASSERT_TRUE(read.Read(archive.Write(), &error)) << error;
    EXPECT_EQ(read.unit, "build");
    EXPECT_EQ(read.kind, "patch");
    ASSERT_EQ(read.files.Count(), 2);
    EXPECT_EQ(read.files[0].data, archive.files[0].data);
    EXPECT_EQ(read.files[1].data, archive.files[1].data);
    EXPECT_EQ(read.removed, archive.removed);

    EXPECT_FALSE(read.Read("O2PK", &error));
    EXPECT_FALSE(read.Read(String("XXXX") + archive.Write().SubStr(4), &error));
}
