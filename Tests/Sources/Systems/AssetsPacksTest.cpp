#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Assets/AssetRef.h"
#include "o2/Assets/Assets.h"
#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/AssetsTree.h"
#include "o2/Assets/Meta.h"
#include "o2/Assets/Types/DataAsset.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/EngineSettings.h"
#include "o2/Utils/FileSystem/File.h"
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
    class AssetsPacksFixture : public ::testing::Test
    {
    protected:
        fs::path           mRoot;
        fs::file_time_type mWriteTime = fs::file_time_type::clock::now() - std::chrono::hours(1);

        void SetUp() override
        {
            UID uid;
            uid.Randomize();
            mRoot = fs::temp_directory_path()/("o2test_packs_" + std::string((String)uid));
            fs::create_directories(mRoot/"Assets");
            fs::create_directories(mRoot/"Built/Data");
        }

        void TearDown() override
        {
            fs::remove_all(mRoot);
        }

        void WriteFile(const fs::path& file, const std::string& text)
        {
            fs::create_directories(file.parent_path());
            std::ofstream(file, std::ios::binary) << text;
            mWriteTime += std::chrono::seconds(2);
            fs::last_write_time(file, mWriteTime);
        }

        void Write(const std::string& path, const std::string& text)
        {
            WriteFile(mRoot/"Assets"/path, text);
        }

        // A folder with its meta: the mark is the folder's pack
        void Folder(const std::string& path, const std::string& pack)
        {
            fs::create_directories(mRoot/"Assets"/path);
            UID uid;
            uid.Randomize();
            std::string packField = pack.empty() ? "" : ", \"mPack\": \"" + pack + "\"";
            WriteFile(mRoot/"Assets"/(path + ".meta"), "{ \"Type\": \"o2::DefaultAssetMeta<o2::FolderAsset>\", \"Value\": { \"mId\": \"" +
                      std::string((String)uid) + "\"" + packField + " } }");
        }

        // Sets the pack mark of an asset's meta the builder made
        void Mark(const std::string& path, const std::string& pack)
        {
            fs::path metaPath = mRoot/"Assets"/(path + ".meta");
            DataDocument meta;
            meta.LoadFromFile(metaPath.generic_string());
            meta["Value"]["mPack"] = String(pack.c_str());
            WriteFile(metaPath, std::string(meta.SaveAsString().Data()));
        }

        int Bake()
        {
            AssetsBuilder builder;
            return builder.BuildAssets(Platform::Mac, (mRoot/"Assets/").generic_string(), (mRoot/"Built/Data/").generic_string(),
                                       (mRoot/"Built/Data.json").generic_string(), "").Count();
        }

        Ref<AssetsTree> BuiltTree()
        {
            auto tree = mmake<AssetsTree>();
            tree->DeserializeFromString(o2FileSystem.ReadFile((mRoot/"Built/Data.json").generic_string()));
            return tree;
        }

        DataDocument PacksIndex()
        {
            DataDocument doc;
            doc.LoadFromFile((mRoot/"Built/Packs.json").generic_string());
            return doc;
        }

        Vector<String> PackFiles(const String& pack)
        {
            Vector<String> res;
            auto doc = PacksIndex();
            if (auto packs = doc.FindMember("packs"))
            {
                if (auto node = packs->FindMember(pack.Data()))
                {
                    for (auto& file : (*node)["files"])
                        res.Add(String(file.GetString()));
                }
            }
            return res;
        }
    };
}

TEST(AssetsPacks, PackNames)
{
    EXPECT_TRUE(AssetsPacks::IsValidPackName("levels_02"));
    EXPECT_TRUE(AssetsPacks::IsValidPackName("a-b"));
    EXPECT_FALSE(AssetsPacks::IsValidPackName(""));
    EXPECT_FALSE(AssetsPacks::IsValidPackName("build"));
    EXPECT_FALSE(AssetsPacks::IsValidPackName("Levels"));
    EXPECT_FALSE(AssetsPacks::IsValidPackName("_x"));
    EXPECT_FALSE(AssetsPacks::IsValidPackName("a/b"));
}

// The editor's assets build into the same platform folder as the game's: each tree keeps its own index
TEST(AssetsPacks, EveryBuiltTreeHasItsOwnIndex)
{
    EXPECT_EQ(AssetsPacks::GetPacksIndexPath("BuiltAssets/Mac/Data.json"), "BuiltAssets/Mac/Packs.json");
    EXPECT_EQ(AssetsPacks::GetPacksIndexPath("BuiltAssets/Mac/EditorData.json"), "BuiltAssets/Mac/EditorPacks.json");
    EXPECT_EQ(AssetsPacks::GetPacksIndexPath("Tree.json"), "TreePacks.json");
}

TEST_F(AssetsPacksFixture, FolderMarkHoldsForEverythingInsideUnlessMarkedBelow)
{
    Folder("Levels", "levels");
    Folder("Levels/Part02", "levels_02");
    Folder("Levels/Kept", "build");
    Write("Levels/a.bin", "a");
    Write("Levels/Part02/b.bin", "b");
    Write("Levels/Part02/c.bin", "c");
    Write("Levels/Kept/d.bin", "d");
    Write("root.bin", "r");
    Bake();

    Mark("Levels/Part02/c.bin", "build");
    Bake();

    auto tree = BuiltTree();
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/a.bin"), "levels");
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/Part02/b.bin"), "levels_02");
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/Part02/c.bin"), "");
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/Kept/d.bin"), "");
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "root.bin"), "");

    EXPECT_EQ(PackFiles("levels"), Vector<String>({ "Data/Levels/a.bin" }));
    EXPECT_EQ(PackFiles("levels_02"), Vector<String>({ "Data/Levels/Part02/b.bin" }));
    EXPECT_EQ(PacksIndex()["packs"].GetMembersCount(), 2);
}

// The editor's assets bake into the same platform folder after the game's: the game's packs index stays
TEST_F(AssetsPacksFixture, AnotherTreeInTheFolderKeepsThePacksIndex)
{
    Folder("Levels", "levels");
    Write("Levels/a.bin", "a");
    Bake();
    ASSERT_EQ(PackFiles("levels"), Vector<String>({ "Data/Levels/a.bin" }));

    fs::create_directories(mRoot/"EditorAssets");
    WriteFile(mRoot/"EditorAssets/icon.bin", "i");
    AssetsBuilder builder;
    builder.BuildAssets(Platform::Mac, (mRoot/"EditorAssets/").generic_string(), (mRoot/"Built/EditorData/").generic_string(),
                        (mRoot/"Built/EditorData.json").generic_string(), "");

    EXPECT_EQ(PackFiles("levels"), Vector<String>({ "Data/Levels/a.bin" }));
}

TEST_F(AssetsPacksFixture, ChangedMarkRebuildsTheIndex)
{
    Folder("Levels", "");
    Write("Levels/a.bin", "a");
    Bake();
    EXPECT_EQ(PacksIndex()["packs"].GetMembersCount(), 0);

    Mark("Levels", "late");
    EXPECT_GT(Bake(), 0);
    EXPECT_EQ(PackFiles("late"), Vector<String>({ "Data/Levels/a.bin" }));
    EXPECT_EQ(Bake(), 0);
}

TEST_F(AssetsPacksFixture, ExtraBuiltFilesBelongToTheAssetTheyStartWith)
{
    Folder("UI", "ui");
    Write("UI/Cards.bin", "x");
    Bake();
    WriteFile(mRoot/"Built/Data/UI/Cards.bin0.png", "page");

    auto tree = BuiltTree();
    auto owner = AssetsPacks::FindFileOwner(*tree, "UI/Cards.bin0.png");
    ASSERT_TRUE(owner);
    EXPECT_EQ(owner->path, "UI/Cards.bin");

    auto files = AssetsPacks::CollectPackFiles(*tree, (mRoot/"Built/Data/").generic_string());
    EXPECT_EQ(files["ui"], Vector<String>({ "Data/UI/Cards.bin", "Data/UI/Cards.bin0.png" }));
}

TEST_F(AssetsPacksFixture, EmptyMarkIsNotWrittenToTheMeta)
{
    Write("a.bin", "a");
    Bake();
    String meta = o2FileSystem.ReadFile((mRoot/"Assets/a.bin.meta").generic_string());
    EXPECT_EQ(meta.Find("mPack"), -1) << meta;
}

TEST_F(AssetsPacksFixture, ReadRedirectsGoToTheirTargetsOrHideTheFile)
{
    WriteFile(mRoot/"base.txt", "base");
    WriteFile(mRoot/"patch.txt", "patched");
    String base = (mRoot/"base.txt").generic_string(), patch = (mRoot/"patch.txt").generic_string();
    String gone = (mRoot/"gone.txt").generic_string();
    WriteFile(mRoot/"gone.txt", "here");

    FileSystem::SetReadRedirects("test", { { base, patch }, { gone, String() } });
    EXPECT_EQ(o2FileSystem.ReadFile(base), "patched");
    EXPECT_TRUE(o2FileSystem.IsFileExist(base));
    EXPECT_EQ(o2FileSystem.GetFileInfo(base).size, 7);
    EXPECT_FALSE(o2FileSystem.IsFileExist(gone));
    EXPECT_EQ(o2FileSystem.ReadFile(gone), "");
    EXPECT_FALSE(InFile(gone).IsOpened());

    FileSystem::SetReadRedirects("other", { { gone, patch } });
    EXPECT_EQ(o2FileSystem.ReadFile(base), "patched");

    FileSystem::ClearReadRedirects("test");
    EXPECT_EQ(o2FileSystem.ReadFile(base), "base");
    EXPECT_EQ(o2FileSystem.ReadFile(gone), "patched");

    FileSystem::ClearReadRedirects("other");
    EXPECT_EQ(o2FileSystem.ReadFile(gone), "here");
}

namespace
{
    class AssetsPacksSplitFixture : public AssetsPacksFixture
    {
    protected:
        void Settings(const std::string& packsJson)
        {
            WriteFile(mRoot/"ProjectSettings.json", "{ \"packs\": " + packsJson + " }");
        }

        // A data asset of `count` levels { name, card, n }, and a card file for each
        void Levels(int count)
        {
            std::string items;
            for (int i = 1; i <= count; i++)
            {
                std::string n = std::to_string(i);
                items += (i > 1 ? ",\n" : "") + std::string("    { \"name\": \"L") + n + "\", \"card\": \"c" + n + "\", \"n\": " + n + " }";
                Write("Cards/c" + n + ".bin", "card " + n);
            }

            Write("Config/Levels.json", "{\n  \"keepMe\": 1,\n  \"levels\": [\n" + items + "\n  ]\n}\n");
        }

        std::string LevelsRule(int keep, int size, const std::string& extra = "")
        {
            return "{ \"asset\": \"Config/Levels.json\", \"array\": \"levels\", \"keep\": " + std::to_string(keep) +
                ", \"size\": " + std::to_string(size) + ", \"pack\": \"levels\", \"stub\": [\"name\", \"card\"]," +
                " \"assets\": [\"Cards/{card}.bin\"], \"title\": \"Levels {from}-{to}\"" + extra + " }";
        }

        DataDocument Built(const std::string& path)
        {
            DataDocument doc;
            doc.LoadFromFile((mRoot/"Built/Data"/path).generic_string());
            return doc;
        }

        DataValue* Pack(DataDocument& index, const char* name)
        {
            auto packs = index.FindMember("packs");
            return packs ? packs->FindMember(name) : nullptr;
        }
    };
}

TEST_F(AssetsPacksSplitFixture, PackSettingsGoToTheIndex)
{
    Folder("Props", "props");
    Folder("Base", "base");
    Write("Props/a.bin", "a");
    Write("Base/b.bin", "b");
    Settings("{ \"packs\": [ { \"name\": \"props\", \"title\": \"Props of the forest\", \"deps\": [\"base\", \"nowhere\"],"
             " \"delivery\": \"Background\" }, { \"name\": \"empty\" } ] }");
    Bake();

    auto index = PacksIndex();
    auto props = Pack(index, "props");
    ASSERT_TRUE(props);
    EXPECT_EQ(String((*props)["title"].GetString()), "Props of the forest");
    ASSERT_TRUE(props->FindMember("deps"));
    EXPECT_EQ((*props)["deps"].GetElementsCount(), 1);
    EXPECT_EQ(String((*props)["deps"][0].GetString()), "base");
    EXPECT_EQ(String((*props)["delivery"].GetString()), "background");
    EXPECT_EQ(PackFiles("props"), Vector<String>({ "Data/Props/a.bin" }));

    auto base = Pack(index, "base");
    ASSERT_TRUE(base);
    EXPECT_FALSE(base->FindMember("deps"));
    EXPECT_FALSE(base->FindMember("delivery"));

    auto empty = Pack(index, "empty");
    ASSERT_TRUE(empty);
    EXPECT_EQ((*empty)["files"].GetElementsCount(), 0);

    auto tree = BuiltTree();
    auto layout = AssetsPacksLayout::Make(*tree, PacksConfig::LoadFrom((mRoot/"ProjectSettings.json").generic_string()),
                                          (mRoot/"Assets/").generic_string());
    EXPECT_TRUE(layout.warnings.Any([](const String& w) { return w.Contains("nowhere"); }));
}

TEST_F(AssetsPacksSplitFixture, DepsAreFollowedThroughAndLoopsReported)
{
    Folder("A", "a");
    Folder("B", "b");
    Folder("C", "c");
    Write("A/x.bin", "x");
    Write("B/y.bin", "y");
    Write("C/z.bin", "z");
    Settings("{ \"packs\": [ { \"name\": \"a\", \"deps\": [\"b\"] }, { \"name\": \"b\", \"deps\": [\"c\"] },"
             " { \"name\": \"c\", \"deps\": [\"a\"] } ] }");
    Bake();

    auto tree = BuiltTree();
    auto layout = AssetsPacksLayout::Make(*tree, PacksConfig::LoadFrom((mRoot/"ProjectSettings.json").generic_string()),
                                          (mRoot/"Assets/").generic_string());
    EXPECT_EQ(layout.GetAllDeps("a"), Vector<String>({ "b", "c" }));
    EXPECT_TRUE(layout.warnings.Any([](const String& w) { return w.Contains("needs itself"); }));
}

TEST_F(AssetsPacksSplitFixture, SplitCutsTheArrayIntoPacksWithTheAssetsItsItemsName)
{
    Levels(23);
    Write("Cards/c1.bin", "card 1");
    Folder("Props", "props_a");
    Write("Props/p.bin", "p");
    Folder("More", "props_b");
    Write("More/q.bin", "q");
    Folder("Other", "props_c");
    Write("Other/r.bin", "r");
    Settings("{ \"packs\": [ { \"name\": \"props_b\", \"deps\": [\"props_a\"] } ], \"splits\": [ " +
             LevelsRule(3, 10, ", \"deps\": [ { \"from\": 12, \"packs\": [\"props_a\"] }, { \"from\": 20, \"packs\": [\"props_b\"] },"
                                " { \"from\": 4, \"to\": 11, \"packs\": [\"props_c\"] } ]") +
             " ] }");
    Bake();

    auto main = Built("Config/Levels.json");
    ASSERT_TRUE(main.IsObject());
    EXPECT_EQ((int)main["keepMe"], 1);
    auto& levels = main["levels"];
    ASSERT_EQ(levels.GetElementsCount(), 23);
    EXPECT_EQ((int)levels[2]["n"], 3);
    EXPECT_FALSE(levels[3].FindMember("n"));
    EXPECT_EQ(String(levels[3]["name"].GetString()), "L4");
    EXPECT_EQ(String(levels[3]["card"].GetString()), "c4");
    EXPECT_EQ(String(levels[3]["pack"].GetString()), "levels_01");
    EXPECT_EQ(String(levels[22]["pack"].GetString()), "levels_02");

    auto& parts = main["packParts"]["levels"];
    EXPECT_EQ((int)parts["keep"], 3);
    EXPECT_EQ((int)parts["size"], 10);
    ASSERT_EQ(parts["parts"].GetElementsCount(), 2);
    EXPECT_EQ(String(parts["parts"][1]["pack"].GetString()), "levels_02");
    EXPECT_EQ((int)parts["parts"][1]["from"], 14);
    EXPECT_EQ((int)parts["parts"][1]["count"], 10);

    auto part = Built("Config/Levels.json.parts/levels_02.json");
    EXPECT_EQ(String(part["pack"].GetString()), "levels_02");
    EXPECT_EQ((int)part["from"], 14);
    ASSERT_EQ(part["items"].GetElementsCount(), 10);
    EXPECT_EQ((int)part["items"][0]["n"], 14);
    EXPECT_EQ((int)part["items"][9]["n"], 23);

    EXPECT_EQ(PackFiles("levels_01").Count(), 11);
    EXPECT_TRUE(PackFiles("levels_01").Contains("Data/Config/Levels.json.parts/levels_01.json"));
    EXPECT_TRUE(PackFiles("levels_01").Contains("Data/Cards/c4.bin"));
    EXPECT_FALSE(PackFiles("levels_01").Contains("Data/Cards/c3.bin"));
    EXPECT_TRUE(PackFiles("levels_02").Contains("Data/Cards/c23.bin"));

    auto index = PacksIndex();
    auto first = Pack(index, "levels_01");
    ASSERT_TRUE(first);
    EXPECT_EQ(String((*first)["title"].GetString()), "Levels 4-13");
    EXPECT_EQ(String((*first)["split"].GetString()), "Config/Levels.json");
    ASSERT_EQ((*first)["deps"].GetElementsCount(), 2);
    EXPECT_EQ(String((*first)["deps"][0].GetString()), "props_a");
    EXPECT_EQ(String((*first)["deps"][1].GetString()), "props_c");
    auto second = Pack(index, "levels_02");
    ASSERT_TRUE(second);
    ASSERT_EQ((*second)["deps"].GetElementsCount(), 2);
    EXPECT_EQ(String((*second)["deps"][1].GetString()), "props_b");

    auto tree = BuiltTree();
    auto layout = AssetsPacksLayout::Make(*tree, PacksConfig::LoadFrom((mRoot/"ProjectSettings.json").generic_string()),
                                          (mRoot/"Assets/").generic_string());
    EXPECT_EQ(layout.GetEffectivePack(*tree, "Cards/c5.bin"), "levels_01");
    EXPECT_EQ(layout.GetEffectivePack(*tree, "Cards/c2.bin"), "");
    EXPECT_EQ(layout.GetEffectivePack(*tree, "Config/Levels.json"), "");
    EXPECT_TRUE(layout.warnings.IsEmpty());
}

TEST_F(AssetsPacksSplitFixture, ShortTailJoinsTheLastPartAndOwnMarkBeatsTheSplit)
{
    Levels(16);
    Bake();
    Mark("Cards/c9.bin", "build");
    Settings("{ \"splits\": [ " + LevelsRule(2, 10) + " ] }");
    Bake();

    auto main = Built("Config/Levels.json");
    auto& parts = main["packParts"]["levels"]["parts"];
    ASSERT_EQ(parts.GetElementsCount(), 1);
    EXPECT_EQ((int)parts[0]["from"], 3);
    EXPECT_EQ((int)parts[0]["count"], 14);
    EXPECT_FALSE(PackFiles("levels_01").Contains("Data/Cards/c9.bin"));
    EXPECT_TRUE(PackFiles("levels_01").Contains("Data/Cards/c16.bin"));
}

TEST_F(AssetsPacksSplitFixture, ItemNumberNamesTheAssetsOfItemsWithoutAField)
{
    Levels(6);
    for (int i = 1; i <= 6; i++)
        Write("Bonus/b0" + std::to_string(i) + ".bin", "bonus");

    Settings("{ \"splits\": [ { \"asset\": \"Config/Levels.json\", \"array\": \"levels\", \"keep\": 2, \"size\": 4,"
             " \"pack\": \"bonus\", \"assets\": [\"Bonus/b{#2}.bin\"] } ] }");
    Bake();

    auto files = PackFiles("bonus_01");
    EXPECT_EQ(files.Count(), 5);
    for (auto file : { "Data/Bonus/b03.bin", "Data/Bonus/b06.bin", "Data/Config/Levels.json.parts/bonus_01.json" })
        EXPECT_TRUE(files.Contains(file)) << file;

    EXPECT_FALSE(files.Contains("Data/Bonus/b02.bin"));
}

TEST_F(AssetsPacksSplitFixture, SplitRemovedRestoresTheBuiltFile)
{
    Levels(14);
    Settings("{ \"splits\": [ " + LevelsRule(2, 6) + " ] }");
    Bake();
    ASSERT_TRUE(fs::exists(mRoot/"Built/Data/Config/Levels.json.parts/levels_02.json"));

    Settings("{ \"splits\": [ " + LevelsRule(2, 12) + " ] }");
    Bake();
    EXPECT_TRUE(fs::exists(mRoot/"Built/Data/Config/Levels.json.parts/levels_01.json"));
    EXPECT_FALSE(fs::exists(mRoot/"Built/Data/Config/Levels.json.parts/levels_02.json"));

    Settings("{}");
    Bake();
    EXPECT_FALSE(fs::exists(mRoot/"Built/Data/Config/Levels.json.parts"));
    auto main = Built("Config/Levels.json");
    EXPECT_FALSE(main.FindMember("packParts"));
    EXPECT_EQ((int)main["levels"][13]["n"], 14);
    EXPECT_EQ(PacksIndex()["packs"].GetMembersCount(), 0);
}

TEST_F(AssetsPacksSplitFixture, DataFilesAreBuiltWithoutSpaces)
{
    Write("Data/info.json", "{\n    \"name\": \"Деревня\",\n    \"list\": [ 1, 2.5, true ]\n}\n");
    Write("Data/raw.bin", "{\n  \"keep\": \"as it is\"\n}\n");
    Bake();

    String built = o2FileSystem.ReadFile((mRoot/"Built/Data/Data/info.json").generic_string());
    EXPECT_EQ(built.Find("\n"), -1) << built;
    EXPECT_EQ(built.Find("  "), -1) << built;
    DataDocument doc;
    ASSERT_TRUE(doc.LoadFromData(built));
    EXPECT_EQ(String(doc["name"].GetString()), "Деревня");
    EXPECT_EQ(doc["list"].GetElementsCount(), 3);
    EXPECT_EQ(o2FileSystem.ReadFile((mRoot/"Built/Data/Data/raw.bin").generic_string()), "{\n  \"keep\": \"as it is\"\n}\n");
}

TEST(AssetsPacks, ReferenceToAnAssetOfAPackNotHereStaysEmptyUntilItComes)
{
    UID tempId;
    tempId.Randomize();
    std::string tag = "o2test_pending_" + std::string((String)tempId);

    Ref<AssetMeta> meta;
    {
        auto asset = mmake<DataAsset>();
        meta = asset->GetMeta()->CloneAsRef<AssetMeta>();
    }
    o2Assets.ForgetCachedAssets({ meta->ID() });
    auto info = mmake<AssetInfo>(meta);
    info->path = String(tag.c_str()) + ".json";
    auto& tree = const_cast<AssetsTree&>(o2Assets.GetAssetsTree());
    tree.AddAsset(info);
    UID id = meta->ID();
    String path = info->path;
    ASSERT_FALSE(o2Assets.IsAssetCached(id));

    fs::path temp = fs::temp_directory_path()/(tag + "_index.json");
    std::ofstream(temp) << "{ \"format\": 1, \"packs\": { \"later\": { \"files\": [ \"Data/" << path.Data() << "\" ] } } }";
    fs::path data = fs::temp_directory_path()/(tag + "_data.json");
    std::ofstream(data) << "{ \"value\": 1 }";

    String indexPath = AssetsPacks::GetPacksIndexPath(::GetBuiltAssetsTreePath());
    String builtFile = o2Assets.GetBuiltAssetsPath() + path;
    String indexTarget(temp.generic_string().c_str()), dataTarget(data.generic_string().c_str());
    FileSystem::SetReadRedirects("pendingTest", { { indexPath, indexTarget }, { builtFile, String() } });
    o2Assets.OnContentChanged();

    EXPECT_TRUE(o2Assets.IsAssetPending(id));
    EXPECT_TRUE(o2Assets.IsAssetPending(path));

    AssetRef<Asset> ref(id);
    EXPECT_FALSE(ref.IsValid());
    EXPECT_FALSE(o2Assets.IsAssetCached(id));

    DataDocument saved;
    saved.Set(ref);
    EXPECT_EQ(String(saved["id"].GetString()), id.ToString());

    AssetRef<Asset> loaded;
    saved.Get(loaded);
    EXPECT_FALSE(loaded.IsValid());

    FileSystem::SetReadRedirects("pendingTest", { { indexPath, indexTarget }, { builtFile, dataTarget } });
    EXPECT_FALSE(ref.IsValid()) << "a reference tries again only after the content changes";
    o2Assets.OnContentChanged();

    EXPECT_FALSE(o2Assets.IsAssetPending(id));
    EXPECT_TRUE(ref.IsValid());
    EXPECT_TRUE(loaded.IsValid());
    EXPECT_EQ(ref.Get(), loaded.Get());

    FileSystem::ClearReadRedirects("pendingTest");
    o2Assets.OnContentChanged();
    ref = AssetRef<Asset>();
    loaded = AssetRef<Asset>();
    o2Assets.ForgetCachedAssets({ id });
    tree.RemoveAsset(info);
    fs::remove(temp);
    fs::remove(data);
}
