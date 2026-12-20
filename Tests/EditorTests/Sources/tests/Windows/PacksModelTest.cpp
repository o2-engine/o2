#include <gtest/gtest.h>

#include "o2/Assets/AssetsPacks.h"
#include "o2Editor/Windows/PacksWindow/PacksModel.h"

#include "support/PacksTestAssets.h"

using namespace o2;
using namespace Editor;
using namespace Editor::Tests;

namespace
{
    class PacksModelFixture: public PacksFixture
    {
    protected:
        Ref<AssetsTree> mTree;
        PacksModel      mModel;

        // Levels (levels): a.bin, Part02 (levels_02): b.bin, c.bin (build); Kept (build): d.bin; root.bin
        void SetUp() override
        {
            PacksFixture::SetUp();

            Folder("Levels", "levels");
            File("Levels/a.bin", "aa");
            Folder("Levels/Part02", "levels_02");
            File("Levels/Part02/b.bin", "bbbb");
            File("Levels/Part02/c.bin", "c", "build");
            Folder("Levels/Kept", "build");
            File("Levels/Kept/d.bin", "ddd");
            File("root.bin", "rrrrr");

            BuiltFile("Levels/a.bin", "built a");
            BuiltFile("Levels/Part02/b.bin", "built b");
            BuiltFile("Levels/Part02/c.bin", "c");
            BuiltFile("root.bin", "root");
            WriteText(BuiltRoot() + "Packs.json",
                      "{ \"format\": 1, \"packs\": { \"levels\": { \"files\": [\"Data/Levels/a.bin\"] },"
                      " \"levels_02\": { \"files\": [\"Data/Levels/Part02/b.bin\"] } } }");

            Refresh();
        }

        void Refresh()
        {
            mTree = ReadTree();
            mModel.Refresh(*mTree, BuiltRoot() + "Data/", BuiltRoot() + "Packs.json");
        }

        void Apply(const Ref<SetAssetsPackAction>& action)
        {
            ASSERT_TRUE(action);
            action->tree = mTree;
            action->Redo();
        }

        Vector<String> RowPaths(const Vector<PacksModel::Row>& rows)
        {
            return rows.Convert<String>([](const PacksModel::Row& x) { return x.path; });
        }
    };
}

TEST_F(PacksModelFixture, ListsTheBuildAndThePacksWithCountsAndSizes)
{
    auto& packs = mModel.GetPacks();
    ASSERT_EQ(packs.Count(), 3);
    EXPECT_EQ(packs[0].name, "");
    EXPECT_EQ(packs[1].name, "levels");
    EXPECT_EQ(packs[2].name, "levels_02");
    EXPECT_EQ(mModel.GetPackNames(), Vector<String>({ "levels", "levels_02" }));

    auto build = mModel.FindPack("");
    EXPECT_EQ(build->assets, 3);
    EXPECT_EQ(build->marks, 2);
    EXPECT_EQ(build->sourceSize, 1u + 3u + 5u);
    EXPECT_EQ(build->builtFiles, 2);
    EXPECT_EQ(build->builtSize, 1u + 4u);

    auto levels = mModel.FindPack("levels");
    EXPECT_EQ(levels->assets, 1);
    EXPECT_EQ(levels->marks, 1);
    EXPECT_EQ(levels->sourceSize, 2u);
    EXPECT_EQ(levels->builtFiles, 1);
    EXPECT_EQ(levels->builtSize, 7u);

    auto part = mModel.FindPack("levels_02");
    EXPECT_EQ(part->assets, 1);
    EXPECT_EQ(part->sourceSize, 4u);
    EXPECT_EQ(part->builtSize, 7u);
}

TEST_F(PacksModelFixture, RowsOfAPackAreItsTreeWithTheExceptions)
{
    auto rows = mModel.GetRows("levels");
    EXPECT_EQ(RowPaths(rows), Vector<String>({ "Levels", "Levels/Kept", "Levels/Part02", "Levels/a.bin" }));

    EXPECT_EQ(rows[0].kind, PacksModel::RowKind::Marked);
    EXPECT_EQ(rows[0].depth, 0);
    EXPECT_TRUE(rows[0].folder);

    EXPECT_EQ(rows[1].kind, PacksModel::RowKind::Exception);
    EXPECT_EQ(rows[1].pack, "");
    EXPECT_EQ(rows[1].depth, 1);

    EXPECT_EQ(rows[2].kind, PacksModel::RowKind::Exception);
    EXPECT_EQ(rows[2].pack, "levels_02");

    EXPECT_EQ(rows[3].kind, PacksModel::RowKind::Inherited);
    EXPECT_EQ(rows[3].depth, 1);
    EXPECT_EQ(rows[3].sourceSize, 2u);

    auto partRows = mModel.GetRows("levels_02");
    EXPECT_EQ(RowPaths(partRows), Vector<String>({ "Levels/Part02", "Levels/Part02/b.bin", "Levels/Part02/c.bin" }));
    EXPECT_EQ(partRows[0].depth, 0);
    EXPECT_EQ(partRows[1].kind, PacksModel::RowKind::Inherited);
    EXPECT_EQ(partRows[2].kind, PacksModel::RowKind::Exception);
}

TEST_F(PacksModelFixture, RowsOfTheBuildShowThePacksInsideAsExceptions)
{
    auto rows = mModel.GetRows("");
    EXPECT_EQ(RowPaths(rows), Vector<String>({ "Levels", "Levels/Kept", "Levels/Kept/d.bin", "Levels/Part02/c.bin", "root.bin" }));

    EXPECT_EQ(rows[0].kind, PacksModel::RowKind::Exception);
    EXPECT_EQ(rows[0].pack, "levels");
    EXPECT_EQ(rows[1].kind, PacksModel::RowKind::Marked);
    EXPECT_EQ(rows[1].depth, 0);
    EXPECT_EQ(rows[2].kind, PacksModel::RowKind::Inherited);
    EXPECT_EQ(rows[2].depth, 1);
    EXPECT_EQ(rows[3].kind, PacksModel::RowKind::Marked);
    EXPECT_EQ(rows[4].kind, PacksModel::RowKind::Inherited);
}

TEST_F(PacksModelFixture, FilterListsTheMatchingRowsFlat)
{
    auto rows = mModel.GetRows("levels", "A.B");
    ASSERT_EQ(RowPaths(rows), Vector<String>({ "Levels/a.bin" }));
    EXPECT_EQ(rows[0].depth, 0);
}

TEST_F(PacksModelFixture, AssignMovesAssetsAndTheirCounts)
{
    Apply(PacksModel::MakeAssign(*mTree, { "root.bin" }, "levels_02"));
    EXPECT_FALSE(PacksModel::MakeAssign(*mTree, { "root.bin" }, "levels_02"));

    mModel.Refresh(*mTree, BuiltRoot() + "Data/", BuiltRoot() + "Packs.json");
    EXPECT_EQ(mModel.FindPack("levels_02")->assets, 2);
    EXPECT_EQ(mModel.FindPack("levels_02")->marks, 2);
    EXPECT_EQ(mModel.FindPack("")->assets, 2);
}

TEST_F(PacksModelFixture, RenameRewritesEveryMarkOfThePack)
{
    Apply(PacksModel::MakeAssign(*mTree, { "root.bin" }, "levels"));

    auto rename = PacksModel::MakeRename(*mTree, "levels", "chapter1");
    ASSERT_TRUE(rename);
    EXPECT_EQ(rename->changes.Count(), 2);
    Apply(rename);

    EXPECT_EQ(MetaFilePack("Levels"), "chapter1");
    EXPECT_EQ(MetaFilePack("root.bin"), "chapter1");
    EXPECT_EQ(MetaFilePack("Levels/Part02"), "levels_02");

    Refresh();
    EXPECT_EQ(mModel.GetPackNames(), Vector<String>({ "chapter1", "levels_02" }));
    EXPECT_EQ(mModel.FindPack("chapter1")->assets, 2);

    rename->Undo();
    Refresh();
    EXPECT_EQ(mModel.GetPackNames(), Vector<String>({ "levels", "levels_02" }));
    EXPECT_FALSE(PacksModel::MakeRename(*mTree, "nothing", "x"));
    EXPECT_FALSE(PacksModel::MakeRename(*mTree, "build", "x"));
}

TEST_F(PacksModelFixture, RemovePutsTheMarksBackToInherit)
{
    auto remove = PacksModel::MakeRemove(*mTree, "levels");
    ASSERT_TRUE(remove);
    Apply(remove);

    EXPECT_EQ(MetaFilePack("Levels"), "<none>");
    Refresh();
    EXPECT_EQ(mModel.GetPackNames(), Vector<String>({ "levels_02" }));
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*mTree, "Levels/a.bin"), "");
    EXPECT_EQ(mModel.FindPack("")->assets, 4);

    remove->Undo();
    Refresh();
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*mTree, "Levels/a.bin"), "levels");
}

TEST_F(PacksModelFixture, EmptyPacksAreListedUntilMarked)
{
    mModel.AddEmptyPack("bonus");
    mModel.Refresh(*mTree, BuiltRoot() + "Data/", BuiltRoot() + "Packs.json");
    ASSERT_TRUE(mModel.FindPack("bonus"));
    EXPECT_EQ(mModel.FindPack("bonus")->assets, 0);
    EXPECT_EQ(mModel.GetEmptyPacks(), Vector<String>({ "bonus" }));

    mModel.RenameEmptyPack("bonus", "extra");
    mModel.Refresh(*mTree, BuiltRoot() + "Data/", BuiltRoot() + "Packs.json");
    EXPECT_FALSE(mModel.FindPack("bonus"));
    EXPECT_TRUE(mModel.FindPack("extra"));

    Apply(PacksModel::MakeAssign(*mTree, { "root.bin" }, "extra"));
    mModel.Refresh(*mTree, BuiltRoot() + "Data/", BuiltRoot() + "Packs.json");
    EXPECT_TRUE(mModel.GetEmptyPacks().IsEmpty());
    EXPECT_EQ(mModel.FindPack("extra")->assets, 1);

    mModel.AddEmptyPack("later");
    mModel.RemoveEmptyPack("later");
    EXPECT_TRUE(mModel.GetEmptyPacks().IsEmpty());
}

TEST(PacksModel, CheckPackName)
{
    EXPECT_FALSE(PacksModel::CheckPackName("Levels", {}).IsEmpty());
    EXPECT_FALSE(PacksModel::CheckPackName("build", {}).IsEmpty());
    EXPECT_FALSE(PacksModel::CheckPackName("a", { "a" }).IsEmpty());
    EXPECT_TRUE(PacksModel::CheckPackName("levels_03", { "a" }).IsEmpty());
}

TEST_F(PacksModelFixture, ChoicesShowWhatAnAssetInherits)
{
    auto packs = PacksModel::CollectPackNames(*mTree);
    EXPECT_EQ(packs, Vector<String>({ "levels", "levels_02" }));

    auto choices = PacksModel::GetChoices(*mTree, { "Levels/Part02/b.bin" }, packs);
    ASSERT_EQ(choices.items.Count(), 5);
    EXPECT_EQ(choices.items[0].caption, "Inherit (levels_02)");
    EXPECT_EQ(choices.items[1].mark, "build");
    EXPECT_EQ(choices.items[2].mark, "levels");
    EXPECT_EQ(choices.items[3].mark, "levels_02");
    EXPECT_EQ(choices.items[4].kind, PacksModel::ChoiceKind::NewPack);
    EXPECT_EQ(choices.selected, 0);

    auto kept = PacksModel::GetChoices(*mTree, { "Levels/Part02/c.bin" }, packs);
    EXPECT_EQ(kept.items[kept.selected].mark, "build");

    auto root = PacksModel::GetChoices(*mTree, { "root.bin" }, packs);
    EXPECT_EQ(root.items[0].caption, "Inherit (Build)");

    auto folder = PacksModel::GetChoices(*mTree, { "Levels/Part02" }, packs);
    EXPECT_EQ(folder.items[0].caption, "Inherit (levels)");
    EXPECT_EQ(folder.items[folder.selected].mark, "levels_02");
}

TEST_F(PacksModelFixture, ChoicesOfAssetsWithDifferentMarks)
{
    auto choices = PacksModel::GetChoices(*mTree, { "Levels/Part02", "root.bin" }, PacksModel::CollectPackNames(*mTree));
    EXPECT_EQ(choices.items[0].kind, PacksModel::ChoiceKind::Different);
    EXPECT_EQ(choices.selected, 0);
    EXPECT_EQ(choices.items[1].caption, "Inherit");
}

namespace
{
    // The fixture's packs with settings and a split: Config/Items.json has 6 items, 2 stay, the rest go into parts of 2
    // (items_01, items_02) taking Cards/<card>.bin along; items_02 needs levels by the rule
    class PacksSettingsFixture: public PacksModelFixture
    {
    protected:
        PacksConfig mConfig;

        void SetUp() override
        {
            PacksModelFixture::SetUp();

            Folder("Config");
            File("Config/Items.json", "{\"items\":[{\"card\":\"c1\"},{\"card\":\"c2\"},{\"card\":\"c3\"},"
                 "{\"card\":\"c4\"},{\"card\":\"c5\"},{\"card\":\"c6\"}]}");
            Folder("Cards");
            for (int i = 1; i <= 6; i++)
                File("Cards/c" + (String)i + ".bin", std::string(i*10, 'x'));

            PackSettings levels;
            levels.name = "levels";
            levels.title = "Levels";
            levels.deps = { "levels_02" };
            mConfig.packs.Add(levels);

            PackSettings part;
            part.name = "levels_02";
            part.delivery = PackDelivery::Background;
            mConfig.packs.Add(part);

            PackSplit split;
            split.asset = "Config/Items.json";
            split.array = "items";
            split.keep = 2;
            split.size = 2;
            split.pack = "items";
            split.assets = { "Cards/{card}.bin" };
            split.title = "Items {from}-{to}";
            PackSplitDeps deps;
            deps.from = 5;
            deps.packs = { "levels" };
            split.deps.Add(deps);
            mConfig.splits.Add(split);

            RefreshWithConfig();
        }

        void RefreshWithConfig()
        {
            mTree = ReadTree();
            mModel.Refresh(*mTree, BuiltRoot() + "Data/", BuiltRoot() + "Packs.json", mConfig);
        }

        String SettingsPath() { return SandboxPath("ProjectSettings.json"); }

        void Apply(const Ref<SetPacksSettingsAction>& action)
        {
            ASSERT_TRUE(action);
            action->settingsPath = SettingsPath();
            action->Redo();
            mConfig = action->after;
            RefreshWithConfig();
        }
    };

    Vector<String> Names(const Vector<PacksModel::Pack>& packs)
    {
        return packs.Convert<String>([](const PacksModel::Pack& x) { return x.name; });
    }
}

TEST_F(PacksSettingsFixture, SplitPartsComeAfterThePacksWithTheirItemsAndClaims)
{
    EXPECT_EQ(Names(mModel.GetPacks()), Vector<String>({ "", "levels", "levels_02", "items_01", "items_02" }));
    EXPECT_EQ(mModel.GetPackNames(false), Vector<String>({ "levels", "levels_02" }));

    auto part = mModel.FindPack("items_02");
    ASSERT_TRUE(part);
    EXPECT_EQ(part->split, "Config/Items.json");
    EXPECT_EQ(part->splitArray, "items");
    EXPECT_EQ(part->from, 5);
    EXPECT_EQ(part->to, 6);
    EXPECT_EQ(part->claims, 2);
    EXPECT_EQ(part->title, "Items 5-6");
    EXPECT_EQ(part->assets, 2);
    EXPECT_EQ(part->sourceSize, 50u + 60u);

    EXPECT_EQ(mModel.FindPack("")->assets, 3 + 1 + 2);
}

TEST_F(PacksSettingsFixture, DepsNeededByTitlesAndDeliveryComeFromTheSettingsAndTheRules)
{
    auto levels = mModel.FindPack("levels");
    EXPECT_EQ(levels->title, "Levels");
    EXPECT_EQ(levels->deps, Vector<String>({ "levels_02" }));
    EXPECT_EQ(levels->ownDeps, Vector<String>({ "levels_02" }));
    EXPECT_EQ(levels->neededBy, Vector<String>({ "items_02" }));

    auto part = mModel.FindPack("items_02");
    EXPECT_EQ(part->deps, Vector<String>({ "levels" }));
    EXPECT_TRUE(part->ownDeps.IsEmpty());

    EXPECT_TRUE(mModel.FindPack("levels_02")->background);
    EXPECT_FALSE(levels->background);
    EXPECT_EQ(mModel.GetAllDeps("items_02"), Vector<String>({ "levels", "levels_02" }));
}

TEST_F(PacksSettingsFixture, CheckDepRefusesLoopsAndTheBuild)
{
    EXPECT_TRUE(mModel.CheckDep("items_01", "levels").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("levels_02", "levels").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("levels_02", "items_02").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("levels", "levels").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("levels", "levels_02").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("levels", "build").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("", "levels").IsEmpty());
    EXPECT_FALSE(mModel.CheckDep("levels", "nothing").IsEmpty());
}

TEST_F(PacksSettingsFixture, ClaimedAssetsAreRowsOfTheirPart)
{
    auto rows = mModel.GetRows("items_01");
    ASSERT_EQ(RowPaths(rows), Vector<String>({ "Cards/c3.bin", "Cards/c4.bin" }));
    EXPECT_EQ(rows[0].kind, PacksModel::RowKind::Claimed);
    EXPECT_EQ(rows[0].depth, 0);

    auto build = mModel.GetRows("");
    int c3 = build.IndexOf([](const PacksModel::Row& x) { return x.path == "Cards/c3.bin"; });
    ASSERT_GE(c3, 0);
    EXPECT_EQ(build[c3].kind, PacksModel::RowKind::Exception);
    EXPECT_EQ(build[c3].pack, "items_01");
}

TEST_F(PacksSettingsFixture, RowsAsAListOrSortedBySize)
{
    auto list = mModel.GetRows("", String(), PacksModel::RowsView::List, PacksModel::RowsSort::Name);
    EXPECT_EQ(RowPaths(list), Vector<String>({ "Cards/c1.bin", "Cards/c2.bin", "Config/Items.json",
                                               "Levels/Kept/d.bin", "Levels/Part02/c.bin", "root.bin" }));

    auto bySize = mModel.GetRows("", String(), PacksModel::RowsView::List, PacksModel::RowsSort::Size);
    EXPECT_EQ(bySize[0].path, "Config/Items.json");
    EXPECT_EQ(bySize.Last().path, "Levels/Part02/c.bin");

    auto tree = mModel.GetRows("", String(), PacksModel::RowsView::Tree, PacksModel::RowsSort::Size);
    EXPECT_EQ(tree[0].path, "Config");
    EXPECT_EQ(tree[0].sourceSize, tree[1].sourceSize);
    EXPECT_EQ(tree[1].path, "Config/Items.json");
    EXPECT_EQ(tree[1].depth, 1);
}

TEST_F(PacksSettingsFixture, SettingsActionsWriteTheFileAndUndo)
{
    WriteText(SettingsPath(), "{ \"physics\": { \"scale\": 2 } }");

    auto title = PacksModel::MakeSetTitle(mConfig, "items_01", "First items");
    Apply(title);
    EXPECT_EQ(mModel.FindPack("items_01")->title, "First items");
    EXPECT_EQ(PacksConfig::LoadFrom(SettingsPath()), mConfig);

    DataDocument file;
    ASSERT_TRUE(file.LoadFromFile(SettingsPath()));
    EXPECT_EQ((float)file["physics"]["scale"], 2.0f);

    EXPECT_FALSE(PacksModel::MakeSetTitle(mConfig, "items_01", "First items"));

    Apply(PacksModel::MakeAddDep(mConfig, "items_01", "levels"));
    EXPECT_EQ(mModel.FindPack("items_01")->deps, Vector<String>({ "levels" }));
    EXPECT_EQ(mModel.FindPack("items_01")->ownDeps, Vector<String>({ "levels" }));

    Apply(PacksModel::MakeSetBackground(mConfig, "items_01", true));
    EXPECT_TRUE(mModel.FindPack("items_01")->background);

    Apply(PacksModel::MakeRemoveDep(mConfig, "levels", "levels_02"));
    EXPECT_TRUE(mModel.FindPack("levels")->deps.IsEmpty());
    EXPECT_FALSE(PacksModel::MakeRemoveDep(mConfig, "items_02", "levels"));

    Apply(PacksModel::MakeSetBackground(mConfig, "levels_02", false));
    EXPECT_FALSE(mConfig.Find("levels_02"));

    auto title2 = PacksModel::MakeSetTitle(mConfig, "items_02", "Late items");
    Apply(title2);
    title2->Undo();
    EXPECT_EQ(PacksConfig::LoadFrom(SettingsPath()), title2->before);
    EXPECT_FALSE(title2->before.Find("items_02"));
}

TEST_F(PacksSettingsFixture, RenameAndRemoveCarryTheSettingsAndTheDeps)
{
    auto rename = DynamicCast<SetPacksSettingsAction>(PacksModel::MakeRenamePack(*mTree, mConfig, "levels", "chapter1"));
    ASSERT_TRUE(rename);
    ASSERT_TRUE(rename->marks);
    rename->marks->tree = mTree;
    Apply(rename);

    EXPECT_EQ(MetaFilePack("Levels"), "chapter1");
    EXPECT_TRUE(mConfig.Find("chapter1"));
    EXPECT_EQ(mConfig.splits[0].deps[0].packs, Vector<String>({ "chapter1" }));
    EXPECT_EQ(mModel.FindPack("items_02")->deps, Vector<String>({ "chapter1" }));

    rename->Undo();
    EXPECT_EQ(MetaFilePack("Levels"), "levels");
    EXPECT_EQ(PacksConfig::LoadFrom(SettingsPath()), rename->before);

    mConfig = rename->before;
    RefreshWithConfig();
    auto remove = DynamicCast<SetPacksSettingsAction>(PacksModel::MakeRemovePack(*mTree, mConfig, "levels_02"));
    ASSERT_TRUE(remove);
    remove->marks->tree = mTree;
    Apply(remove);

    EXPECT_EQ(MetaFilePack("Levels/Part02"), "<none>");
    EXPECT_FALSE(mConfig.Find("levels_02"));
    EXPECT_TRUE(mConfig.Find("levels")->deps.IsEmpty());
    EXPECT_FALSE(mModel.FindPack("levels_02"));
}

TEST(SetPacksSettingsAction, SerializesBothSides)
{
    PacksConfig before;
    PacksConfig after;
    after.FindOrAdd("music").delivery = PackDelivery::Background;

    SetPacksSettingsAction action(before, after, "Download music in the background");
    DataDocument data;
    data.Set(action);

    SetPacksSettingsAction copy;
    data.Get(copy);
    EXPECT_EQ(copy.after, after);
    EXPECT_EQ(copy.before, before);
    EXPECT_EQ(copy.GetName(), "Download music in the background");
}
